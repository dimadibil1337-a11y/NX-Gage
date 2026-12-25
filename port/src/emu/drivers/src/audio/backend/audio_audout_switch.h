// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <drivers/audio/audio.h>
#include <common/log.h>
#include <SDL.h>
#include <switch.h>
#undef INVALID_HANDLE
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <malloc.h>
#include <memory>
#include <mutex>
#include <vector>

namespace eka2l1::drivers {
// One real Horizon AudioOut session mixes guest PCM streams, independent of
// SDL's audren device. SDL AudioStream is used only as a pure PCM converter.
static constexpr std::size_t nx_audio_frames = 1024;
static constexpr std::size_t nx_audio_samples = nx_audio_frames * 2;
static constexpr std::size_t nx_audio_bytes = nx_audio_samples * sizeof(std::int16_t);
static_assert(nx_audio_bytes == 0x1000);
struct nx_audio_voice {
    std::recursive_mutex lock;
    audio_driver *driver;
    data_callback pull;
    std::function<void()> on_drained;
    SDL_AudioStream *convert = nullptr;
    std::vector<std::int16_t> input;
    std::array<std::int16_t,nx_audio_samples> converted{};
    const std::uint32_t rate;
    const std::uint8_t channels;
    std::size_t input_frames;
    std::atomic<bool> playing{false}, paused{false};
    bool draining = false, first_audio = true;
    std::atomic<float> volume{1.f};
    std::atomic<std::uint64_t> position{0};
    nx_audio_voice(audio_driver *d, std::uint32_t r, std::uint8_t c, data_callback cb)
        :driver(d),pull(std::move(cb)),rate(r),channels(c),
         input_frames(std::max<std::size_t>(64,(nx_audio_frames*std::uint64_t(r)+47999)/48000)) {
        if (rate >= 4000 && rate <= 192000 && (channels==1 || channels==2)) {
            input.resize(input_frames*channels);
            convert=SDL_NewAudioStream(AUDIO_S16SYS,channels,rate,AUDIO_S16SYS,2,48000);
        }
    }
    ~nx_audio_voice(){if(convert) SDL_FreeAudioStream(convert);}
    bool valid()const{return convert!=nullptr;}
    void stop(){std::lock_guard g(lock);playing=false;paused=false;draining=false;if(convert)SDL_AudioStreamClear(convert);}
    void render(std::array<std::int32_t,nx_audio_samples> &mix) {
        std::lock_guard g(lock);
        if (!convert || !playing || paused || driver->suspending()) return;
        for(unsigned tries=0; tries<16 && !draining && SDL_AudioStreamAvailable(convert)<int(nx_audio_bytes); ++tries) {
            const auto got=std::min(input_frames,pull(input.data(),input_frames));
            if(got && SDL_AudioStreamPut(convert,input.data(),int(got*channels*sizeof(std::int16_t)))<0) {
                LOG_ERROR(DRIVER_AUD,"NX PCM convert put failed: {}",SDL_GetError()); playing=false;return;
            }
            position.fetch_add(got,std::memory_order_relaxed);
            if(got<input_frames){draining=true;SDL_AudioStreamFlush(convert);}
        }
        const int got=SDL_AudioStreamGet(convert,converted.data(),int(nx_audio_bytes));
        if(got<0){LOG_ERROR(DRIVER_AUD,"NX PCM convert get failed: {}",SDL_GetError());playing=false;return;}
        const float scale=volume.load()*driver->master_volume()/100.f;
        const auto count=std::size_t(got)/sizeof(std::int16_t);
        for(std::size_t i=0;i<count;++i) mix[i]+=std::int32_t(converted[i]*scale);
        if(first_audio && std::any_of(converted.begin(),converted.begin()+count,[](auto x){return x!=0;})){
            first_audio=false; LOG_INFO(DRIVER_AUD,"NX AudioOut received nonzero PCM at {} Hz, {} ch",rate,channels);
        }
        if(draining && !count){playing=false;draining=false;if(on_drained)on_drained();}
    }
};
class nx_audio_mixer {
    std::mutex list_lock_;
    std::vector<std::weak_ptr<nx_audio_voice>> voices_;
    std::array<AudioOutBuffer,2> buffers_{};
    std::array<bool,2> queued_{false,false};
    std::atomic<bool> running_{false},ready_{false};
    bool service_=false,thread_created_=false,thread_started_=false;
    Thread thread_{};
    static void entry(void *p){static_cast<nx_audio_mixer*>(p)->run();}
    void fill(AudioOutBuffer &b) {
        std::array<std::int32_t,nx_audio_samples> mix{};
        std::vector<std::shared_ptr<nx_audio_voice>> active;
        {std::lock_guard g(list_lock_);
            for(auto it=voices_.begin();it!=voices_.end();) {
                if(auto v=it->lock()){active.push_back(std::move(v));++it;}
                else it=voices_.erase(it);
            }
        }
        for(auto &v:active)v->render(mix);
        auto *samples=static_cast<std::int16_t*>(b.buffer);
        for(std::size_t i=0;i<mix.size();++i)samples[i]=static_cast<std::int16_t>(std::clamp(mix[i],-32768,32767));
        armDCacheFlush(b.buffer,nx_audio_bytes);
    }
    bool submit(std::size_t i) {
        fill(buffers_[i]); const Result r=audoutAppendAudioOutBuffer(&buffers_[i]);
        if(R_FAILED(r)){LOG_ERROR(DRIVER_AUD,"NX AudioOut append failed: 0x{:x}",r);return false;}
        queued_[i]=true;return true;
    }
    void run(){
        try{
            for(std::size_t i=0;i<buffers_.size();++i) if(!submit(i)){ready_=false;return;}
            LOG_INFO(DRIVER_AUD,"NX AudioOut native double buffer running: 48000 Hz stereo");
            unsigned missed=0;
            while(running_){
                AudioOutBuffer *released=nullptr;u32 count=0;
                const Result r=audoutWaitPlayFinish(&released,&count,50'000'000ULL);
                if(!running_)break;
                if(R_SUCCEEDED(r)&&count){
                    missed=0;
                    for(std::size_t i=0;i<buffers_.size();++i){
                        if(released==&buffers_[i]) queued_[i]=false;
                        else if(queued_[i]){bool contains=true;if(R_SUCCEEDED(audoutContainsAudioOutBuffer(&buffers_[i],&contains))&&!contains)queued_[i]=false;}
                    }
                    for(std::size_t i=0;i<buffers_.size();++i)if(!queued_[i]&&!submit(i)){ready_=false;return;}
                }else if(++missed>=40){
                    LOG_ERROR(DRIVER_AUD,"NX AudioOut released-buffer wait failed repeatedly: 0x{:x}",r);ready_=false;break;
                }
            }
        }catch(const std::exception &e){LOG_ERROR(DRIVER_AUD,"NX AudioOut worker: {}",e.what());ready_=false;}
        catch(...){LOG_ERROR(DRIVER_AUD,"NX AudioOut unknown worker error");ready_=false;}
    }
public:
    nx_audio_mixer(){
        Result r=audoutInitialize();
        if(R_FAILED(r)){LOG_ERROR(DRIVER_AUD,"NX AudioOut initialize failed: 0x{:x}",r);return;}
        service_=true;
        if(audoutGetSampleRate()!=48000 || audoutGetChannelCount()!=2 || audoutGetPcmFormat()!=PcmFormat_Int16){
            LOG_ERROR(DRIVER_AUD,"NX AudioOut native format unsupported: {} Hz {} ch",audoutGetSampleRate(),audoutGetChannelCount());return;
        }
        for(auto &b:buffers_){
            b.buffer=memalign(0x1000,nx_audio_bytes);if(!b.buffer)return;
            b.buffer_size=nx_audio_bytes;b.data_size=nx_audio_bytes;b.data_offset=0;
            std::memset(b.buffer,0,nx_audio_bytes);
        }
        r=audoutStartAudioOut();if(R_FAILED(r)){LOG_ERROR(DRIVER_AUD,"NX AudioOut start failed: 0x{:x}",r);return;}
        r=threadCreate(&thread_,entry,this,nullptr,0x80000,0x2c,-2);
        if(R_FAILED(r)){LOG_ERROR(DRIVER_AUD,"NX AudioOut worker allocation failed: 0x{:x}",r);return;}
        thread_created_=true;running_=true;ready_=true;
        r=threadStart(&thread_);if(R_FAILED(r)){running_=false;ready_=false;LOG_ERROR(DRIVER_AUD,"NX AudioOut worker start failed: 0x{:x}",r);return;}
        thread_started_=true;
        LOG_INFO(DRIVER_AUD,"NX AudioOut initialized successfully");
    }
    ~nx_audio_mixer(){
        ready_=false;running_=false;
        if(thread_started_)threadWaitForExit(&thread_);
        if(thread_created_)threadClose(&thread_);
        if(service_){audoutStopAudioOut();bool flushed=false;audoutFlushAudioOutBuffers(&flushed);audoutExit();}
        for(auto &b:buffers_)std::free(b.buffer);
    }
    bool valid()const{return ready_;}
    void add(const std::shared_ptr<nx_audio_voice>&v){std::lock_guard g(list_lock_);voices_.push_back(v);}
};
class nx_native_audio_output final:public audio_output_stream {
    std::shared_ptr<nx_audio_voice> voice_;
    nx_audio_mixer &mixer_;
public:
    nx_native_audio_output(audio_driver*d,nx_audio_mixer&m,std::uint32_t r,std::uint8_t c,data_callback cb)
        :audio_output_stream(d,r,c),voice_(std::make_shared<nx_audio_voice>(d,r,c,std::move(cb))),mixer_(m){
        if(valid()){mixer_.add(voice_);LOG_INFO(DRIVER_AUD,"NX AudioOut PCM stream created: {} Hz, {} ch",r,c);}
    }
    ~nx_native_audio_output()override{voice_->stop();}
    bool valid()const{return mixer_.valid()&&voice_->valid();}
    bool start()override{
        std::lock_guard g(voice_->lock);if(!valid())return false;
        if(!voice_->paused){voice_->position=0;voice_->draining=false;SDL_AudioStreamClear(voice_->convert);}
        voice_->on_drained=drained_callback_;voice_->paused=false;voice_->playing=true;return true;
    }
    bool stop()override{voice_->stop();return true;}
    void pause()override{std::lock_guard g(voice_->lock);voice_->paused=true;}
    bool is_playing()override{return voice_->playing;}
    bool is_pausing()override{return voice_->paused;}
    bool set_volume(float v)override{voice_->volume=std::clamp(v,0.f,1.f);return true;}
    float get_volume()const override{return voice_->volume;}
    bool current_frame_position(std::uint64_t*p)override{if(!p)return false;*p=voice_->position;return true;}
};
}

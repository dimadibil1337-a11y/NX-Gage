// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <drivers/audio/audio.h>
#include <common/log.h>
#include <SDL.h>
#include "audio_audout_switch.h"
#include <algorithm>
#include <cstring>
namespace eka2l1::drivers {
class switch_audio_output final : public audio_output_stream {
    SDL_AudioDeviceID dev_{}; data_callback cb_; std::atomic<bool> playing_{false}, paused_{false}, drained_{false};
    std::atomic<float> vol_{1.f}; std::atomic<uint64_t> frames_{0};
    static void callback(void *user, Uint8 *data, int bytes) {
        auto &s=*static_cast<switch_audio_output*>(user); std::memset(data,0,bytes);
        if(!s.playing_||s.paused_||s.driver_->suspending())return;
        if(s.drained_.exchange(false)){s.playing_=false;if(s.drained_callback_)s.drained_callback_();return;}
        auto requested=static_cast<size_t>(bytes)/(sizeof(int16_t)*s.channels);
        auto *samples=reinterpret_cast<int16_t*>(data);size_t got=std::min(requested,s.cb_(samples,requested));
        float scale=s.vol_.load()*s.driver_->master_volume()/100.f;
        for(size_t i=0;i<got*s.channels;++i)samples[i]=static_cast<int16_t>(std::clamp(samples[i]*scale,-32768.f,32767.f));
        std::fill(samples+got*s.channels,samples+requested*s.channels,0);s.frames_+=got;
        if(got<requested)s.drained_=true;
    }
public:
    switch_audio_output(audio_driver *d,uint32_t rate,uint8_t ch,data_callback cb):audio_output_stream(d,rate,ch),cb_(std::move(cb)) {
        SDL_AudioSpec want{};want.freq=rate;want.format=AUDIO_S16SYS;want.channels=ch;want.samples=512;want.callback=callback;want.userdata=this;
        dev_=SDL_OpenAudioDevice(nullptr,0,&want,nullptr,0);
        if (!dev_) LOG_ERROR(DRIVER_AUD,"NX SDL audio open failed: {} Hz, {} channel(s): {}",rate,ch,SDL_GetError());
        else LOG_INFO(DRIVER_AUD,"NX SDL audio device opened: {} Hz, {} channel(s)",rate,ch);
    }
    ~switch_audio_output(){if(dev_)SDL_CloseAudioDevice(dev_);}
    bool valid()const{return dev_!=0;}
    bool start()override{if(!dev_)return false;SDL_LockAudioDevice(dev_);if(!paused_)frames_=0;paused_=false;drained_=false;playing_=true;SDL_UnlockAudioDevice(dev_);SDL_PauseAudioDevice(dev_,0);return true;}
    bool stop()override{if(!dev_)return false;SDL_PauseAudioDevice(dev_,1);playing_=false;paused_=false;drained_=false;return true;}
    void pause()override{paused_=true;}
    bool is_playing()override{return playing_;}
    bool is_pausing()override{return paused_;}
    bool set_volume(float v)override{vol_=std::clamp(v,0.f,1.f);return true;}
    float get_volume()const override{return vol_;}
    bool current_frame_position(uint64_t *pos)override{if(!pos)return false;*pos=frames_;return true;}
};
class switch_audio_driver final: public audio_driver {
    bool initialized_=false;
    std::unique_ptr<nx_audio_mixer> native_;
public:
    switch_audio_driver(uint32_t vol,player_type midi):audio_driver(vol,midi){
        native_=std::make_unique<nx_audio_mixer>();
        if(native_->valid()) return;
        native_.reset();
        SDL_SetMainReady();
        initialized_=SDL_InitSubSystem(SDL_INIT_AUDIO)==0;
        if(!initialized_) LOG_ERROR(DRIVER_AUD,"NX SDL fallback audio init failed: {}",SDL_GetError());
        else LOG_INFO(DRIVER_AUD,"NX SDL fallback audio backend: {}",SDL_GetCurrentAudioDriver()?SDL_GetCurrentAudioDriver():"unknown");
    }
    ~switch_audio_driver(){native_.reset();if(initialized_)SDL_QuitSubSystem(SDL_INIT_AUDIO);}
    std::unique_ptr<audio_output_stream> new_output_stream(uint32_t r,uint8_t c,data_callback cb)override{
        if(!c||!r)return {};
        if(native_&&native_->valid()){
            auto stream=std::make_unique<nx_native_audio_output>(this,*native_,r,c,cb);
            if(stream->valid()) return stream;
        }
        if(!initialized_){
            SDL_SetMainReady();initialized_=SDL_InitSubSystem(SDL_INIT_AUDIO)==0;
        }
        if(!initialized_)return {};
        auto stream=std::make_unique<switch_audio_output>(this,r,c,std::move(cb));if(!stream->valid())return {};return stream;
    }
    std::unique_ptr<audio_input_stream> new_input_stream(uint32_t,uint8_t,data_callback)override{return {};}
    uint32_t native_sample_rate()override{return 48000;}
};
}

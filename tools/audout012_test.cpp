#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <functional>
#include <iostream>
#include <memory>
#include <mutex>
#include <vector>
#define LOG_INFO(...)
#define LOG_ERROR(...)
extern "C" {
struct SDL_AudioStream;
SDL_AudioStream* SDL_NewAudioStream(uint16_t,uint8_t,int,uint16_t,uint8_t,int);
int SDL_AudioStreamPut(SDL_AudioStream*,const void*,int);
int SDL_AudioStreamGet(SDL_AudioStream*,void*,int);
int SDL_AudioStreamAvailable(SDL_AudioStream*);
int SDL_AudioStreamFlush(SDL_AudioStream*);
void SDL_AudioStreamClear(SDL_AudioStream*);
void SDL_FreeAudioStream(SDL_AudioStream*);
}
#define AUDIO_S16SYS 0x8010
struct audio_driver {bool suspending(){return false;} unsigned master_volume(){return 100;}};
using data_callback=std::function<std::size_t(std::int16_t*,std::size_t)>;
static constexpr std::size_t nx_audio_frames = 1024;
static constexpr std::size_t nx_audio_samples = nx_audio_frames * 2;
static constexpr std::size_t nx_audio_bytes = nx_audio_samples * sizeof(std::int16_t);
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
int main(){
audio_driver d;
for (auto r:{8000,11025,22050,44100,48000}) for(unsigned c:{1,2}) {
 nx_audio_voice v(&d,r,c,[c](int16_t *out,size_t n){std::fill_n(out,n*c,1000);return n;});assert(v.valid());
 v.playing=true;std::array<int32_t,nx_audio_samples> mix{};
 for(int block=0;block<5;++block){mix.fill(0);v.render(mix);}
 size_t good=0;for(auto x:mix)if(x>=950&&x<=1050)++good;assert(good>nx_audio_samples*9/10);
 v.paused=true;mix.fill(0);v.render(mix);assert(std::all_of(mix.begin(),mix.end(),[](auto x){return x==0;}));
 v.stop();assert(!v.playing);
}
nx_audio_voice a(&d,22050,1,[](int16_t*p,size_t n){std::fill_n(p,n,1000);return n;});
nx_audio_voice b(&d,44100,2,[](int16_t*p,size_t n){std::fill_n(p,n*2,2000);return n;});
a.playing=true;b.playing=true;std::array<int32_t,nx_audio_samples> mix{};
for(int i=0;i<5;++i){mix.fill(0);a.render(mix);b.render(mix);}
size_t ok=0;for(auto x:mix)if(x>=2850&&x<=3150)++ok;assert(ok>nx_audio_samples*9/10);
std::cout<<"10 PCM rate/channel cases + stereo mix + pause/stop passed\n";
}

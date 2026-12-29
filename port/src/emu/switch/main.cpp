// SPDX-License-Identifier: GPL-3.0-or-later
#include <switch.h>
#undef INVALID_HANDLE
#include <common/log.h>
#include <common/path.h>
#include <common/cvt.h>
#include <config/config.h>
#include <config/app_settings.h>
#include <system/epoc.h>
#include <system/devices.h>
#include <system/software.h>
#include <common/algorithm.h>
#include <system/installation/archive.h>
#include <system/installation/rpkg.h>
#include <kernel/kernel.h>
#include <package/manager.h>
#include <services/applist/applist.h>
#include <utils/apacmd.h>
#include <services/window/window.h>
#include <services/window/screen.h>
#include <drivers/audio/audio.h>
#include <drivers/graphics/graphics.h>
#include <drivers/itc.h>
#include <drivers/input/common.h>
#include <vfs/vfs.h>
#include <optional>
#include <atomic>
#include <cstdio>
#include <cerrno>
#include <cstring>
#include <exception>
#include <sys/stat.h>
#include <filesystem>
#include <thread>
#include <pthread.h>
#include <functional>
#include <stdexcept>
#include "nx_builtin_patches.h"
#include "nx_aero_ui.h"
#include <future>
#include <unistd.h>
#include <algorithm>
#include <vector>
using namespace eka2l1;
void eka_nx_pump_dialogs();
namespace fs=std::filesystem;
// libnx defaults pthread stacks to 128 KiB. Mesa and guest loader recursion
// can exceed that on real games; allocate these two worker stacks explicitly.
class nx_worker {
    pthread_t thread_{};
    std::function<void()> function_;
    bool started_ = false;
    static void *entry(void *arg) {
        static_cast<nx_worker*>(arg)->function_();
        return nullptr;
    }
public:
    explicit nx_worker(std::function<void()> fn) : function_(std::move(fn)) {
        pthread_attr_t attr;
        if (pthread_attr_init(&attr)) throw std::runtime_error("NX thread attrs failed");
        const int stack_result = pthread_attr_setstacksize(&attr, 2 * 1024 * 1024);
        const int result = stack_result ? stack_result : pthread_create(&thread_, &attr, entry, this);
        pthread_attr_destroy(&attr);
        if (result) throw std::runtime_error("NX worker creation failed");
        started_ = true;
    }
    void join() { if (started_) { pthread_join(thread_, nullptr); started_ = false; } }
    nx_worker(const nx_worker&) = delete;
    ~nx_worker() { if (started_) std::terminate(); }
};
static PadState pad;
static bool console_active=false;
static nx_aero::Settings aero;
static constexpr const char *aero_path="sdmc:/switch/EKA2L1/aero.cfg";
extern "C" void nx_hd_configure(int mode, unsigned appid);
static constexpr const char *root="sdmc:/switch/EKA2L1";
static void boot(const char *msg) {
    FILE *f=fopen("sdmc:/switch/EKA2L1/boot.log","a");
    if(!f) f=fopen("sdmc:/eka2l1-boot.log","a");
    if(f){fprintf(f,"%s\n",msg);fflush(f);fclose(f);}
}
static bool mkdir_ok(const char *p){
    struct stat st{};
    if(stat(p,&st)==0)return S_ISDIR(st.st_mode);
    if(mkdir(p,0777)==0)return true;
    return stat(p,&st)==0 && S_ISDIR(st.st_mode);
}
static void wait_exit(const char *msg){
    boot(msg);
    if(!console_active){consoleInit(nullptr);console_active=true;}
    printf("\n%s\nPress + or B to exit.\n",msg);consoleUpdate(nullptr);
    while(appletMainLoop()){padUpdate(&pad);if(padGetButtonsDown(&pad)&(HidNpadButton_B|HidNpadButton_Plus))break;consoleUpdate(nullptr);svcSleepThread(16000000);}
}
static void info(const char *msg) {puts(msg);consoleUpdate(nullptr);}
static int text_choose(const char *title,const std::vector<std::string>& labels) {
    if(labels.empty())return -1;size_t i=0;bool redraw=true;
    while(appletMainLoop()) {
        if(redraw){consoleClear();printf("NX Gage\n%s\n\n",title);size_t start=i>=13?i-13:0;for(size_t n=start;n<labels.size()&&n<start+15;++n)printf("%s %s\n",i==n?">":" ",labels[n].c_str());puts("\nA Select  B Back   + Exit");redraw=false;}
        padUpdate(&pad);auto down=padGetButtonsDown(&pad);
        if(down&(HidNpadButton_B|HidNpadButton_Plus))return -1;
        if(down&HidNpadButton_Up){i=(i+labels.size()-1)%labels.size();redraw=true;}
        if(down&HidNpadButton_Down){i=(i+1)%labels.size();redraw=true;}
        if(down&HidNpadButton_A)return static_cast<int>(i);
        consoleUpdate(nullptr);
    }return -1;
}
// A graphical menu uses libnx framebuffer only until the guest's EGL context
// is created. For progress/errors, return to the proven console path.
static int choose(const char *title,const std::vector<std::string>& labels) {
    if(labels.empty()) return -1;
    if(console_active){consoleExit(nullptr);console_active=false;}
    Framebuffer fb{};
    if(R_FAILED(framebufferCreate(&fb,nwindowGetDefault(),nx_aero::W,nx_aero::H,PIXEL_FORMAT_RGBA_8888,2))) {
        consoleInit(nullptr);console_active=true;return text_choose(title,labels);
    }
    if(R_FAILED(framebufferMakeLinear(&fb))){
        framebufferClose(&fb);consoleInit(nullptr);console_active=true;return text_choose(title,labels);
    }
    std::vector<nx_aero::C> bg(nx_aero::W*nx_aero::H);
    nx_aero::Canvas canvas_bg{bg.data(),nx_aero::W};
    nx_aero::background(canvas_bg,aero.theme);
    std::string heading=title;auto newline=heading.find('\n');if(newline!=std::string::npos)heading.resize(newline);
    size_t selected=0,setting_sel=0;bool setting_screen=false,dirty=true;
    int steps=6,result=-1;padUpdate(&pad);
    while(appletMainLoop()){
        const auto entries=setting_screen?nx_aero::rows(aero):labels;
        size_t& pos=setting_screen?setting_sel:selected;
        if(dirty||steps<6){
           u32 stride=0;auto *pixels=(nx_aero::C*)framebufferBegin(&fb,&stride);
           if(pixels){nx_aero::Canvas c{pixels,int(stride/sizeof(nx_aero::C))};nx_aero::render(c,bg.data(),setting_screen?"Settings":heading,entries,pos,std::min(1.f,(steps+1)/6.f),aero,setting_screen);}
           framebufferEnd(&fb);dirty=false;if(steps<6)++steps;
        }
        padUpdate(&pad);auto down=padGetButtonsDown(&pad);
        if(down&HidNpadButton_Y){aero.theme=(aero.theme+1)%4;nx_aero::background(canvas_bg,aero.theme);aero.save(aero_path);dirty=true;}
        if(!setting_screen&&(down&HidNpadButton_X)){setting_screen=true;setting_sel=0;dirty=true;steps=0;continue;}
        if(setting_screen){
          if(down&(HidNpadButton_B|HidNpadButton_Plus)){
            aero.save(aero_path);setting_screen=false;dirty=true;steps=0;continue;
          }
          if(down&(HidNpadButton_A|HidNpadButton_Right|HidNpadButton_Left)){
            const int old_theme=aero.theme;nx_aero::change(aero,pos,(down&HidNpadButton_Left)?-1:1);
            if(old_theme!=aero.theme)nx_aero::background(canvas_bg,aero.theme);
            aero.save(aero_path);dirty=true;
          }
        }else{
          if(down&(HidNpadButton_B|HidNpadButton_Plus))break;
          if(down&HidNpadButton_A){result=int(selected);break;}
        }
        if(down&(HidNpadButton_Up|HidNpadButton_StickLUp)){pos=(pos+entries.size()-1)%entries.size();dirty=true;steps=0;}
        if(down&(HidNpadButton_Down|HidNpadButton_StickLDown)){pos=(pos+1)%entries.size();dirty=true;steps=0;}
        svcSleepThread(16000000);
    }
    framebufferClose(&fb);consoleInit(nullptr);console_active=true;
    return result;
}
static void present(drivers::graphics_driver *gfx,epoc::screen *scr,int &fence){
    if(!scr||!scr->screen_texture)return;
    gfx->wait_for(&fence);drivers::graphics_command_builder b;
    const vec2 output(1280,720);rect vp;vp.size=output;b.set_swapchain_size(output);b.backup_state();b.bind_bitmap(0);
    b.set_feature(drivers::graphics_feature::cull,false);b.set_feature(drivers::graphics_feature::depth_test,false);b.set_feature(drivers::graphics_feature::blend,false);b.set_feature(drivers::graphics_feature::clipping,false);b.set_feature(drivers::graphics_feature::stencil_test,false);b.set_viewport(vp);b.clear({0,0,0,1,0,0},drivers::draw_buffer_bit_color_buffer);
    auto mode=scr->current_mode();if(mode.size.x<=0||mode.size.y<=0)return;
    rect src,dest;src.size=mode.size;src.size*=scr->display_scale_factor;
    float scale=std::min(1280.f/mode.size.x,720.f/mode.size.y);
    if(aero.aspect==2&&scale>=1.f)scale=std::floor(scale);
    dest.size=aero.aspect==1?output:vec2(static_cast<int>(mode.size.x*scale),static_cast<int>(mode.size.y*scale));dest.top=vec2((1280-dest.size.x)/2,(720-dest.size.y)/2);scr->absolute_pos=dest.top;
    auto filter=(aero.filter==1||aero.filter==2)?drivers::filter_option::nearest:drivers::filter_option::linear;
    b.set_texture_filter(scr->screen_texture,true,filter);b.set_texture_filter(scr->screen_texture,false,filter);
    b.draw_bitmap(scr->screen_texture,0,dest,src,vec2(0,0),0.f,aero.filter>=2?drivers::bitmap_draw_flag_use_upscale_shader:0);b.load_backup_state();fence=-100;b.present(&fence);auto list=b.retrieve_command_list();gfx->submit_command_list(list);
}
static int run_emulator() {
    boot("\nNX Gage 0.0.16 startup: main entered");
    consoleInit(nullptr);console_active=true;padConfigureInput(1,HidNpadStyleSet_NpadStandard);padInitializeDefault(&pad);
    boot("startup: console initialized");
    info("NX Gage starting...");
    if(!mkdir_ok("sdmc:/switch")||!mkdir_ok(root)||chdir(root)!=0){wait_exit("Cannot open data directory");return 1;}
    boot("startup: working directory set");
    for(auto p:{"data","data/roms","data/drives","data/drives/z","games","cache"})if(!mkdir_ok(p)){wait_exit(p);return 1;}
    boot("startup: directories prepared");
    aero.load(aero_path);mkdir_ok("textures");mkdir_ok("homebrew");
    log::setup_log(nullptr);boot("startup: logger ready");
    if(R_SUCCEEDED(romfsInit())){set_runtime_resource_root(host_path("romfs:/"));boot("startup: resource ROMFS mounted");}else{wait_exit("Failed to mount NRO resources");return 1;}
    config::state conf;conf.deserialize();conf.storage=host_path("sdmc:/switch/EKA2L1/data");conf.cpu_load_save=false;
    boot("startup: config loaded");
    {device_manager devices(&conf);boot("startup: devices scanned");
    // Earlier NX builds imported files without calling save_devices(). Recover
    // valid resident ROMs from the actual extracted Z directories, never erase
    // user files, and avoid re-importing the same dump on every launch.
    if(!devices.total()){
        std::error_code ec;
        for(const auto &entry:fs::directory_iterator("data/drives/z",ec)){
            if(!entry.is_directory(ec)||ec){ec.clear();continue;}
            const auto folder=entry.path().filename().string();
            if(folder=="temp"||folder=="."||folder=="..")continue;
            const host_path extracted("sdmc:/switch/EKA2L1/data/drives/z/"+folder);
            std::string manufacturer,firmcode,model;
            if(!loader::determine_rpkg_product_info(extracted,manufacturer,firmcode,model)||firmcode.empty())continue;
            const auto lower=common::lowercase_string(firmcode);
            if(lower!=common::lowercase_string(folder))continue;
            const auto resident=fs::path("data/roms")/lower/"SYM.ROM";
            const auto bytes=fs::file_size(resident,ec);
            if(ec||bytes==0){ec.clear();continue;}
            const auto ver=loader::determine_rpkg_symbian_version(extracted);
            const auto uid=loader::determine_rpkg_machine_uid(extracted);
            if(devices.add_new_device(firmcode,model,manufacturer,ver,uid,true)==add_device_none)
                boot(("startup: recovered device "+firmcode).c_str());
        }
        if(devices.total())devices.save_devices();
    }
    if(!devices.total()){
        int sel=choose("Install your own N-Gage firmware",{"Import firmware.zip","Import firmware.rom + optional firmware.rpkg"});
        if(sel<0)return 0;
        auto progress=[](size_t done,size_t total){if(total)printf("\rImport %zu%%",done*100/total);consoleUpdate(nullptr);};
        const host_path roms("sdmc:/switch/EKA2L1/data/roms"),z("sdmc:/switch/EKA2L1/data/drives/z");
        boot("startup: import requested");
        auto result=sel==0?loader::install_archive(&devices,host_path("firmware.zip"),roms,z,true,progress,nullptr,[](const std::vector<std::string>&){return 0;}):loader::install_rom_with_optional_rpkg(&devices,host_path("firmware.rom"),fs::exists("firmware.rpkg")?host_path("firmware.rpkg"):host_path{},roms,z,true,progress,nullptr);
        printf("\nImport result: %d\n",int(result));consoleUpdate(nullptr);
        if(result!=device_installation_none||!devices.total()){wait_exit("Firmware import failed");return 1;}
        devices.save_devices();boot("startup: imported device registry saved");
    }
    if(devices.total()){
        // Reload from disk before launching. The system constructor creates its
        // own device_manager, so no reset/restart of the application is needed.
        device_manager persisted(&conf);
        if(!persisted.total()){wait_exit("Device registry could not be saved");return 1;}
        boot("startup: persisted device registry verified");
    }}
    config::app_settings settings(&conf);boot("startup: app settings loaded");
    auto audio=drivers::make_audio_driver(drivers::audio_driver_backend::cubeb,conf.audio_master_volume,drivers::player_type_tsf);boot("startup: audio initialized");
    if(audio){audio->set_bank_path(drivers::MIDI_BANK_TYPE_HSB,runtime_resource_path(conf.hsb_bank_path));audio->set_bank_path(drivers::MIDI_BANK_TYPE_SF2,runtime_resource_path(conf.sf2_bank_path));}
    system_create_components comp;comp.conf_=&conf;comp.settings_=&settings;comp.audio_=audio.get();comp.graphics_=nullptr;comp.cache_root_=host_path("sdmc:/switch/EKA2L1/cache");
    auto sys=std::make_unique<eka2l1::system>(comp);boot("startup: system constructed");sys->startup();boot("startup: ARM core started");auto *dev=sys->get_device_manager();
    std::vector<std::string> devices;for(auto &d:dev->get_devices())devices.emplace_back(d.model+" ("+d.firmware_code+")");int selected=choose("Select device",devices);
    if(selected<0){sys.reset();audio.reset();consoleExit(nullptr);console_active=false;return 0;}
    boot("startup: loading selected device ROM");
    if(!sys->set_device(static_cast<uint8_t>(selected))){wait_exit("ROM load failed. See EKA2L1.log and boot.log.");sys.reset();audio.reset();consoleExit(nullptr);console_active=false;return 0;}
    boot("startup: selected device ROM loaded");conf.device=selected;sys->mount_device_drives();sys->mount(drive_z,drive_media::rom,host_path("sdmc:/switch/EKA2L1/data/drives/z"),io_attrib_internal|io_attrib_write_protected);
    std::vector<std::string> cards{"Installed apps / Homebrew"};for(auto &e:fs::directory_iterator("games"))if(e.is_directory()||e.path().extension()==".zip"||e.path().extension()==".7z")cards.push_back(e.path().string());
    std::sort(cards.begin()+1,cards.end());
    int card=choose("Game card",cards);if(card<0){sys.reset();audio.reset();consoleExit(nullptr);console_active=false;return 0;}
    std::optional<apa_app_registry> chosen_game;
    std::string chosen_name;
    if(card>0){
        const fs::path selected_path(cards[card]);
        const host_path full_path(std::string(root)+"/"+selected_path.generic_string());
        chosen_name=selected_path.filename().string();
        boot(("startup: mounting game card "+chosen_name).c_str());
        auto *io=sys->get_io_system();io->unmount(drive_e);
        bool mounted=false;
        if(fs::is_directory(selected_path)){
            fs::path card_root=selected_path;
            // Accept one enclosing folder in a user-supplied card dump.
            if(!fs::is_directory(card_root/"system"/"apps")){
                for(const auto &child:fs::directory_iterator(card_root))if(child.is_directory()&&fs::is_directory(child.path()/"system"/"apps")){card_root=child.path();break;}
            }
            mounted=io->mount_physical_path(drive_e,drive_media::physical,io_attrib_removeable|io_attrib_write_protected,
                host_path(std::string(root)+"/"+card_root.generic_string()));
        }else{
            const auto code=sys->mount_game_zip(drive_e,drive_media::physical,full_path,io_attrib_write_protected,
                [](size_t done,size_t total){if(total)printf("\rMounting card %zu%%",done*100/total);consoleUpdate(nullptr);});
            boot(("startup: card mount result "+std::to_string(int(code))).c_str());mounted=code==zip_mount_error_none;
        }
        if(mounted){apa_app_registry reg;if(sys->get_ngage_game_info_mounted(reg)){
            const guest_path executable(reg.mandatory_info.app_path.to_std_string(nullptr));
            boot(("startup: card executable "+executable.utf8()).c_str());
            if(io->exist(executable))chosen_game=std::move(reg);
        }}
        // If a valid card cannot be mounted directly, use the normal upstream
        // installer (which can arrange alternate builds and bundled libraries).
        if(!chosen_game){
            sys->mount_device_drive(drive_e);
            auto result=sys->install_ngage_game_card(full_path,[&](std::string name){if(!name.empty())chosen_name=name;printf("Game: %s\n",chosen_name.c_str());consoleUpdate(nullptr);});
            boot(("startup: card install result "+std::to_string(int(result))).c_str());
            if(result==ngage_game_card_install_success){apa_app_registry reg;
                if(sys->get_ngage_game_info_mounted(reg)&&io->exist(guest_path(reg.mandatory_info.app_path.to_std_string(nullptr))))chosen_game=std::move(reg);
            }
        }
        if(!chosen_game){wait_exit("Game card could not be mounted or registered. See boot.log.");sys.reset();audio.reset();consoleExit(nullptr);console_active=false;return 0;}
        auto caption=common::ucs2_to_utf8(chosen_game->mandatory_info.long_caption.to_std_string(nullptr));
        if(!caption.empty())chosen_name=caption;
        boot(("startup: selected game "+chosen_name).c_str());
    }
    const std::string patch_cache=std::string(root)+"/cache/nx-patches-010";
    std::size_t patch_count=0;
    if(!mkdir_ok(patch_cache.c_str()) || !nx_patches::install(patch_cache,patch_count)){
        wait_exit("Cannot prepare embedded emulator compatibility patches");sys.reset();audio.reset();consoleExit(nullptr);console_active=false;return 0;
    }
    boot(("startup: verified compatibility patches "+std::to_string(patch_count)).c_str());
    boot("startup: before user parties");sys->initialize_user_parties();boot("startup: user parties initialized");sys->get_packages()->load_registries();sys->get_packages()->migrate_legacy_registries();boot("startup: registries loaded");
    auto *kern=sys->get_kernel_system();auto *apps=reinterpret_cast<applist_server*>(kern->get_by_name<service::server>(get_app_list_server_name_by_epocver(kern->get_epoc_version())));auto *ws=reinterpret_cast<window_server*>(kern->get_by_name<service::server>(get_winserv_name_by_epocver(kern->get_epoc_version())));
    if(!apps||!ws){wait_exit("Device did not boot its app/window server");sys.reset();audio.reset();consoleExit(nullptr);console_active=false;return 0;}
    apa_app_registry *launch_reg=nullptr;
    if(chosen_game){
        if(choose("Launch N-Gage game | + OK | + and - Exit\nA=5 B=7 X=1 Y=3 L=4 R=6 ZL=2 ZR=8 L3=9 R3=0\nRight stick UP=Edit DOWN=Clear",{chosen_name})>=0)launch_reg=&*chosen_game;
    }else{
        std::vector<std::string> sis_paths;
        for(auto dir:{"homebrew","games"})for(const auto &e:fs::directory_iterator(dir)){
            const auto ext=common::lowercase_string(e.path().extension().string());
            if(e.is_regular_file()&&ext==".sis")sis_paths.push_back(e.path().string());
        }
        if(!sis_paths.empty()){
            std::vector<std::string> action{"Browse installed applications"};
            for(auto &path:sis_paths)action.push_back("Install "+path);
            const int a=choose("Homebrew & SIS packages",action);
            if(a>0){
                const auto &path=sis_paths[a-1];
                printf("Installing %s...\n",path.c_str());consoleUpdate(nullptr);
                const int code=sys->install_package(host_path(std::string(root)+"/"+path),drive_c);
                boot(("startup: SIS install result "+std::to_string(code)).c_str());
                if(code!=0){wait_exit("SIS installation failed. See boot.log.");sys.reset();audio.reset();consoleExit(nullptr);console_active=false;return 0;}
            }else if(a<0){sys.reset();audio.reset();consoleExit(nullptr);console_active=false;return 0;}
        }
        auto &regs=apps->get_registerations();apps->rescan_registries(sys->get_io_system());std::vector<std::string> titles;std::vector<size_t> indices;
        for(size_t i=0;i<regs.size();++i)if(!regs[i].caps.is_hidden){
            auto title=common::ucs2_to_utf8(regs[i].mandatory_info.long_caption.to_std_string(nullptr));
            if(title.empty())title=guest_path(regs[i].mandatory_info.app_path.to_std_string(nullptr)).filename().utf8();
            if(title.empty())continue;titles.push_back(title);indices.push_back(i);
        }
        int a=choose("Launch application",titles);if(a>=0)launch_reg=&regs[indices[a]];
    }
    if(!launch_reg){sys.reset();audio.reset();consoleExit(nullptr);console_active=false;return 0;}
    boot(("startup: selected app path "+guest_path(launch_reg->mandatory_info.app_path.to_std_string(nullptr)).utf8()).c_str());
    // Only graphical options override the existing compatibility profile.
    if(auto *setting=settings.get_setting(launch_reg->mandatory_info.uid)){
        setting->filter_shader_name=aero.filter>=2?nx_aero::shader_names[aero.filter]:"Default";
        if(aero.scale>0){setting->screen_upscale_method=0;setting->screen_upscale=float(nx_aero::Settings::factors[aero.scale]);}
    }
    nx_hd_configure(aero.hd,launch_reg->mandatory_info.uid);
    consoleExit(nullptr);console_active=false;boot("startup: console released; creating EGL graphics");
    drivers::graphics_driver_ptr gfx;
    std::promise<bool> graphics_ready;auto ready=graphics_ready.get_future();
    nx_worker render([&]{try {gfx=drivers::create_graphics_driver(drivers::graphic_api::opengl,drivers::window_system_info(drivers::window_system_type::fbDev,nullptr,nwindowGetDefault(),nullptr));boot("startup: gfx constructor completed");graphics_ready.set_value(bool(gfx));if(gfx)gfx->run();}catch(const std::exception &e){boot(e.what());try{graphics_ready.set_value(false);}catch(...){} }catch(...){boot("startup: unknown graphics error");try{graphics_ready.set_value(false);}catch(...){} }});
    if(!ready.get()){render.join();sys.reset();audio.reset();wait_exit("Graphics initialization failed. See boot.log and EKA2L1.log.");consoleExit(nullptr);return 0;}
    boot("startup: graphics thread ready");sys->set_graphics_driver(gfx.get());
    if(aero.filter>=2)gfx->set_upscale_shader(nx_aero::shader_names[aero.filter]);
    int fence=0;auto *screen=ws->get_screen(0);if(screen){boot("startup: configuring guest screen");screen->set_screen_mode(ws,gfx.get(),screen->crr_mode);
        if(aero.scale>0)screen->set_native_scale_factor(gfx.get(),float(nx_aero::Settings::factors[aero.scale]),float(nx_aero::Settings::factors[aero.scale]));
        boot(("startup: requested internal render scale "+std::to_string(nx_aero::Settings::factors[aero.scale])+"x").c_str());
        boot("startup: screen mode queued");gfx->wait_for_draws();boot("startup: guest screen configured; GPU cleared");screen->add_screen_redraw_callback(nullptr,[&](void*,epoc::screen *s,bool){present(gfx.get(),s,fence);});}
    std::atomic<bool> running{true};epoc::apa::command_line cmd;kernel::uid thread_id{};kern->lock();bool launched=apps->launch_app(*launch_reg,cmd,&thread_id,[&](kernel::process*){running=false;});kern->unlock();
    boot(launched?"startup: guest application launched":"startup: guest launch rejected");
    if(launched){
       // Native pad state is sampled on the frontend; guest key events are
       // delivered on the emulator worker, not concurrently with guest code.
       std::mutex input_lock;std::vector<std::pair<int,bool>> pending_input;
       nx_worker guest([&]{while(running){
           std::vector<std::pair<int,bool>> batch;{std::lock_guard lock(input_lock);batch.swap(pending_input);}
           for(auto [scan,pressed]:batch){drivers::input_event e{};e.type_=drivers::input_event_type::key_raw;e.key_.code_=scan;e.key_.state_=pressed?drivers::key_state::pressed:drivers::key_state::released;ws->queue_input_from_driver(e);}
           sys->loop();
       }});
       constexpr struct{u64 button;int scan;} keys[]={
           {HidNpadButton_Up|HidNpadButton_StickLUp,epoc::std_key_up_arrow},
           {HidNpadButton_Down|HidNpadButton_StickLDown,epoc::std_key_down_arrow},
           {HidNpadButton_Left|HidNpadButton_StickLLeft,epoc::std_key_left_arrow},
           {HidNpadButton_Right|HidNpadButton_StickLRight,epoc::std_key_right_arrow},
           {HidNpadButton_A,'5'},{HidNpadButton_B,'7'},{HidNpadButton_X,'1'},{HidNpadButton_Y,'3'},
           {HidNpadButton_L,'4'},{HidNpadButton_R,'6'},{HidNpadButton_ZL,'2'},{HidNpadButton_ZR,'8'},
           {HidNpadButton_StickL,'9'},{HidNpadButton_StickR,'0'},{HidNpadButton_Plus,epoc::std_key_enter},
           {HidNpadButton_StickRLeft,epoc::std_key_device_0},{HidNpadButton_StickRRight|HidNpadButton_Minus,epoc::std_key_device_1},
           {HidNpadButton_StickRUp,epoc::std_key_left_shift},{HidNpadButton_StickRDown,epoc::std_key_backspace}
       };
       u64 previous=0;
       boot("startup: controls: keypad A5 B7 X1 Y3 L4 R6 ZL2 ZR8 L3=9 R3=0; right stick up=Edit down=Clear; + select, +/minus exit");
       while(running&&appletMainLoop()){
           eka_nx_pump_dialogs();padUpdate(&pad);const u64 held=padGetButtons(&pad);
           const u64 exit_combo=HidNpadButton_Plus|HidNpadButton_Minus;
           if((held&exit_combo)==exit_combo){boot("startup: exit combo pressed");break;}
           if(held!=previous){
               std::lock_guard lock(input_lock);
               for(auto key:keys){const bool was=(previous&key.button)!=0,now=(held&key.button)!=0;if(was!=now)pending_input.emplace_back(key.scan,now);}
               previous=held;
           }
           svcSleepThread(8000000);
       }
       running=false;kern->stop_cores_idling();guest.join();}

    if(!launched){boot("startup: app launch returned false");}
    sys.reset();gfx->abort();render.join();gfx.reset();audio.reset();romfsExit();return 0;
}

int main(){
    try {return run_emulator();}
    catch(const std::exception &e){wait_exit(e.what());return 1;}
    catch(...){wait_exit("Unhandled startup exception");return 1;}
}

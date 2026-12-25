// SPDX-License-Identifier: GPL-3.0-or-later
#include <switch.h>
#include <common/applauncher.h>
#include <common/cvt.h>
#include <drivers/ui/input_dialog.h>
#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <deque>
#include <vector>
namespace {
struct request{std::atomic<bool> cancelled{false};std::function<void()> run;};
std::mutex dialog_mutex;std::deque<std::shared_ptr<request>> queue;std::weak_ptr<request> active_input;
void push(const std::shared_ptr<request>& r){std::scoped_lock l(dialog_mutex);queue.push_back(r);}
bool keyboard(std::string initial,std::string guide,std::string ok,int max,std::string &output){
    SwkbdConfig k{};if(R_FAILED(swkbdCreate(&k,0)))return false;
    swkbdConfigMakePresetDefault(&k);swkbdConfigSetStringLenMax(&k,std::clamp(max,1,500));swkbdConfigSetInitialText(&k,initial.c_str());swkbdConfigSetGuideText(&k,guide.c_str());swkbdConfigSetOkButtonText(&k,ok.c_str());
    std::vector<char> input(2048);Result r=swkbdShow(&k,input.data(),input.size());swkbdClose(&k);if(R_FAILED(r))return false;output=input.data();return true;
}
}
void eka_nx_pump_dialogs(){std::shared_ptr<request> r;{std::scoped_lock l(dialog_mutex);if(queue.empty())return;r=queue.front();queue.pop_front();}if(!r->cancelled)r->run();}
namespace eka2l1::common {
bool launch_browser(const std::string &){return false;} // no hidden redirects from guests
}
namespace eka2l1::drivers::ui {
bool open_input_view(const std::u16string &initial,int max,input_dialog_complete_callback cb){
    auto req=std::make_shared<request>();std::weak_ptr<request> weak=req;
    req->run=[weak,initial,max,cb=std::move(cb)]{auto r=weak.lock();if(!r||r->cancelled)return;std::string entered;bool ok=keyboard(common::ucs2_to_utf8(initial),"Symbian input","OK",max,entered);if(!r->cancelled&&cb)cb(ok?common::utf8_to_ucs2(entered):initial);};
    {std::scoped_lock l(dialog_mutex);if(auto prev=active_input.lock())prev->cancelled=true;active_input=req;queue.push_back(req);}return true;
}
void close_input_view(){std::scoped_lock l(dialog_mutex);if(auto r=active_input.lock())r->cancelled=true;active_input.reset();}
dialog_cancel_callback show_yes_no_dialog(const std::u16string &text,const std::u16string &yes,const std::u16string &no,yes_no_dialog_complete_callback cb){
    auto req=std::make_shared<request>();std::weak_ptr<request> weak=req;
    req->run=[weak,text,yes,no,cb=std::move(cb)]{auto r=weak.lock();if(!r||r->cancelled)return;std::string ignored,guide=common::ucs2_to_utf8(text)+" (Cancel: "+common::ucs2_to_utf8(no)+")";bool ok=keyboard("",guide,common::ucs2_to_utf8(yes),1,ignored);if(!r->cancelled&&cb)cb(ok?0:1);};push(req);return [weak]{if(auto r=weak.lock())r->cancelled=true;};
}
}

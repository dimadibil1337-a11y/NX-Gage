#include <algorithm>
#include <filesystem>
#include <cassert>
#include <cstring>
#define EKA2L1_PLATFORM(x) 1
using GLenum=unsigned;using GLuint=unsigned;
enum : GLenum {GL_RGB=1,GL_RGBA=2,GL_TEXTURE_2D=3,GL_UNPACK_ALIGNMENT=4,GL_UNPACK_ROW_LENGTH=5,GL_UNSIGNED_BYTE=6,GL_MAX_TEXTURE_SIZE=7,GL_NO_ERROR=0};
int last_w,last_h,calls;unsigned last_pixel;
void glPixelStorei(GLenum,int){}
void glGetIntegerv(GLenum,int*p){*p=4096;}
void glTexImage2D(GLenum,int,GLenum,int w,int h,int,GLenum,GLenum,const void*p){last_w=w;last_h=h;last_pixel=p?static_cast<const unsigned char*>(p)[0]:0;calls++;}
GLenum glGetError(){return GL_NO_ERROR;}
#include "../upstream/src/emu/drivers/src/graphics/backend/ogl/nx_hd_packs.h"
int main(){namespace fs=std::filesystem;
 fs::create_directories("ui013/hdtest/dump");nx_hd::folder="ui013/hdtest";nx_hd::mode=2;
 std::vector<uint8_t> a(16*16*4,35),b(32*32*4,120);
 auto key=nx_hd::id_for(16,16,4,a.data(),a.size());auto path=nx_hd::folder+"/"+key;
 fs::remove(path);nx_hd::replace_bound(1,16,16,GL_RGBA,GL_RGBA,a.data(),a.size(),0,4);
 assert(fs::exists(nx_hd::folder+"/dump/"+key)&&calls==0);
 nx_hd::missing.clear();assert(stbi_write_png(path.c_str(),32,32,4,b.data(),32*4));
 nx_hd::replace_bound(1,16,16,GL_RGBA,GL_RGBA,a.data(),a.size(),0,4);
 assert(last_w==32&&last_h==32&&last_pixel==120&&nx_hd::originals.count(1));
 nx_hd::restore_bound(1);assert(last_w==16&&last_h==16&&last_pixel==35&&!nx_hd::originals.count(1)&&nx_hd::bytes_saved==0);
 assert(stbi_write_png(path.c_str(),31,32,4,b.data(),32*4));int before=calls;
 nx_hd::replace_bound(1,16,16,GL_RGBA,GL_RGBA,a.data(),a.size(),0,4);assert(before==calls);
 nx_hd::mode=0;nx_hd::replace_bound(1,16,16,GL_RGBA,GL_RGBA,a.data(),a.size(),0,4);assert(before==calls);
 puts("HD replacement, dump, restore original on dynamic update, malformed size, disabled mode PASS");
}

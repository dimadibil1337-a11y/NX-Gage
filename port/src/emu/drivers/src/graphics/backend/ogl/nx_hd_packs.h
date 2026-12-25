#pragma once
#if EKA2L1_PLATFORM(SWITCH)
#include <cstdint>
#include <cstdio>
#include <vector>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <sys/stat.h>
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "../../../../../../external/stb/stb_image.h"
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../../../../../../external/stb/stb_image_write.h"
// Opt-in, full static RGB/RGBA texture uploads only. Never intercept screen
// buffers (those are allocated with nullptr then updated) or mip subuploads.
namespace nx_hd {
struct Original {int w,h; GLenum internal,format;std::vector<uint8_t> bytes;};
inline std::unordered_map<GLuint,Original> originals;
inline std::unordered_set<std::string> seen,missing;
inline int mode=0;
inline std::string folder;
inline size_t bytes_saved=0;
inline void erase(GLuint id){auto it=originals.find(id);if(it!=originals.end()){bytes_saved-=it->second.bytes.size();originals.erase(it);}}
inline void restore_bound(GLuint id) {
 auto it=originals.find(id);if(it==originals.end())return;
 auto &o=it->second;glPixelStorei(GL_UNPACK_ROW_LENGTH,0);glPixelStorei(GL_UNPACK_ALIGNMENT,1);
 glTexImage2D(GL_TEXTURE_2D,0,o.internal,o.w,o.h,0,o.format,GL_UNSIGNED_BYTE,o.bytes.data());erase(id);
}
inline std::string id_for(int w,int h,int channels,const uint8_t*data,size_t n){
 uint64_t hash=14695981039346656037ull;
 auto add=[&](uint8_t v){hash^=v;hash*=1099511628211ull;};
 for(unsigned k:{unsigned(w),unsigned(h),unsigned(channels)})for(int i=0;i<4;i++)add(k>>(8*i));
 for(size_t i=0;i<n;i++)add(data[i]);char b[80];snprintf(b,sizeof(b),"%dx%d_%016llx.png",w,h,(unsigned long long)hash);return b;
}
inline void replace_bound(GLuint id,int w,int h,GLenum internal,GLenum format,const void *data,size_t length,int pitch,int align){
 if(!mode||!data||w<8||h<8||w>1024||h>1024|| (format!=GL_RGB&&format!=GL_RGBA) || (pitch!=0&&pitch!=w))return;
 int channels=format==GL_RGB?3:4;size_t len=size_t(w)*h*channels;
 if(align<=0||(w*channels)%align||length<len||len>4*1024*1024)return;
 const auto *pixels=static_cast<const uint8_t*>(data);const auto key=id_for(w,h,channels,pixels,len);
 if(mode==2&&seen.size()<512&&seen.insert(key).second){
   const auto dump=folder+"/dump/"+key;struct stat st{};if(stat(dump.c_str(),&st)!=0)stbi_write_png(dump.c_str(),w,h,channels,pixels,w*channels);
 }
 if(missing.count(key)||bytes_saved+len>16*1024*1024)return;
 const auto path=folder+"/"+key;
 struct stat st{};if(stat(path.c_str(),&st)!=0||st.st_size<=0||st.st_size>16*1024*1024){if(missing.size()<8192)missing.insert(key);return;}
 int rw=0,rh=0,rc=0,max_size=0;glGetIntegerv(GL_MAX_TEXTURE_SIZE,&max_size);
 if(!stbi_info(path.c_str(),&rw,&rh,&rc)||rw<w||rh<h||rw>2048||rh>2048||rw>max_size||rh>max_size||rw%w||rh%h||rw/w!=rh/h)return;
 unsigned char *hd=stbi_load(path.c_str(),&rw,&rh,&rc,channels);if(!hd)return;
 try {
   erase(id);Original o{w,h,internal,format,std::vector<uint8_t>(pixels,pixels+len)};
   originals.emplace(id,std::move(o));bytes_saved+=len;
   glPixelStorei(GL_UNPACK_ROW_LENGTH,0);glPixelStorei(GL_UNPACK_ALIGNMENT,1);
   glTexImage2D(GL_TEXTURE_2D,0,internal,rw,rh,0,format,GL_UNSIGNED_BYTE,hd);
   if(glGetError()!=GL_NO_ERROR){restore_bound(id);}
   else {FILE *log=fopen("sdmc:/switch/EKA2L1/boot.log","a");if(log){fprintf(log,"NX HD texture: %s -> %dx%d\n",key.c_str(),rw,rh);fclose(log);}}
 }catch(...){restore_bound(id);}
 stbi_image_free(hd);
}
}
extern "C" void nx_hd_configure(int mode,unsigned appid){
 nx_hd::mode=std::clamp(mode,0,2);char path[100];
 snprintf(path,sizeof(path),"sdmc:/switch/EKA2L1/textures/%08x",appid);nx_hd::folder=path;
 if(nx_hd::mode){mkdir(path,0777);mkdir((nx_hd::folder+"/dump").c_str(),0777);FILE*f=fopen("sdmc:/switch/EKA2L1/boot.log","a");if(f){fprintf(f,"HD texture directory: %s\n",path);fclose(f);}}
}
#endif

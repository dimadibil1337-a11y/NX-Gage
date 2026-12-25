#pragma once
// Original lightweight launcher, no dependency on the active guest GPU context.
#include "nx_aero_font.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include <string>
namespace nx_aero {
constexpr int W=1280,H=720;
struct Settings {
 int theme=0,filter=0,scale=0,aspect=0,hd=0;
 static constexpr int factors[5]={1,2,3,5,10};
 void load(const char* path) {
  FILE*f=fopen(path,"r"); if(!f)return;
  int t=0,fi=0,s=0,a=0,h=0;
  if(fscanf(f,"%d %d %d %d %d",&t,&fi,&s,&a,&h)==5){
   theme=std::clamp(t,0,3); filter=std::clamp(fi,0,4);scale=std::clamp(s,0,4);aspect=std::clamp(a,0,2);hd=std::clamp(h,0,2);
  }fclose(f);
 }
 bool save(const char* path) const {std::string tmp=std::string(path)+".tmp";FILE*f=fopen(tmp.c_str(),"w");if(!f)return false;bool ok=fprintf(f,"%d %d %d %d %d\n",theme,filter,scale,aspect,hd)>0;ok=(fclose(f)==0)&&ok;if(!ok)return false;if(rename(tmp.c_str(),path)==0)return true;std::string backup=std::string(path)+".bak";
   remove(backup.c_str());if(rename(path,backup.c_str())!=0)return false;
   if(rename(tmp.c_str(),path)!=0){rename(backup.c_str(),path);return false;}remove(backup.c_str());return true;}
};
static constexpr const char* theme_names[]={"Aero Meadow","Aquarium","Sunset Glass","Aurora Night"};
static constexpr const char* filter_names[]={"Smooth bilinear","Pixel perfect","Edge smoothing (2xBR)","Crisp sharpness","LCD scanlines"};
static constexpr const char* shader_names[]={"","","2xBR","nx-sharpen","nx-lcd"};
static constexpr const char* aspect_names[]={"Original aspect","Fill screen","Integer scale"};
static constexpr const char* hd_names[]={"Off","Replace textures","Dump + replace"};
using C=uint32_t;
constexpr C rgb(int r,int g,int b){return 0xff000000u|(b<<16)|(g<<8)|r;}
inline C blend(C p,C q,int a){unsigned inv=255-a; return rgb(((p&255)*inv+(q&255)*a+127)/255,(((p>>8)&255)*inv+((q>>8)&255)*a+127)/255,(((p>>16)&255)*inv+((q>>16)&255)*a+127)/255);}
struct Theme {C top,bottom,accent,deep,land,land2,ink;};
static constexpr Theme themes[]={
 {rgb(49,159,236),rgb(225,251,255),rgb(75,178,61),rgb(5,77,125),rgb(104,199,62),rgb(33,137,77),rgb(17,58,79)},
 {rgb(13,116,169),rgb(146,239,231),rgb(2,194,183),rgb(0,49,103),rgb(7,146,153),rgb(12,82,123),rgb(9,53,81)},
 {rgb(150,113,216),rgb(255,230,174),rgb(233,117,127),rgb(106,45,139),rgb(204,109,153),rgb(116,65,161),rgb(66,39,89)},
 {rgb(12,33,84),rgb(78,187,190),rgb(72,217,182),rgb(6,23,69),rgb(21,83,135),rgb(19,43,99),rgb(16,54,76)}
};
struct Canvas {
 C *p; int pitch;
 void px(int x,int y,C v,int a=255){if(x>=0&&x<W&&y>=0&&y<H&&a>0){auto&d=p[y*pitch+x];d=a==255?v:blend(d,v,a);}}
 void rect(int x,int y,int w,int h,C c,int a=255){for(int j=std::max(0,y);j<std::min(y+h,H);++j)for(int i=std::max(0,x);i<std::min(x+w,W);++i)px(i,j,c,a);}
 void rounded(int x,int y,int w,int h,int r,C top,C bottom,int alpha=255){if(w<=0||h<=0)return; r=std::clamp(r,0,std::min(w,h)/2);
  for(int j=std::max(y,0);j<std::min(y+h,H);++j){
   int yy=j-y, dy=std::max({r-yy,yy-(h-1-r),0});
   int inset=dy?std::max(0,r-int(std::sqrt(float(r*r-dy*dy)))):0;
   C c=blend(top,bottom,yy*255/std::max(1,h-1));
   for(int i=std::max(0,x+inset);i<std::min(W,x+w-inset);i++)px(i,j,c,alpha);
  }}
 void circle(int x,int y,int r,C color,int alpha=255){for(int j=std::max(y-r,0);j<std::min(y+r+1,H);j++){int dy=j-y,dx=int(std::sqrt(float(r*r-dy*dy)));for(int i=std::max(x-dx,0);i<std::min(x+dx+1,W);i++)px(i,j,color,alpha);}}
 int text(int x,int y,const std::string&s,const Font&f,C col,int limit=10000){int start=x;
  for(unsigned char z:s){if(z<32||z>126)z='?';int n=z-32;int a=f.advance[n];if(x+a-start>limit)break;auto* bits=f.pixels+n*f.w*f.h;
   for(int j=0;j<f.h;j++)for(int i=0;i<f.w;i++)if(bits[j*f.w+i])px(x+i,y+j,col,bits[j*f.w+i]);x+=a;}
  return x;
 }
 void bubble(int cx,int cy,int r){for(int y=std::max(0,cy-r);y<std::min(H,cy+r+1);y++)for(int x=std::max(0,cx-r);x<std::min(W,cx+r+1);x++){
  float dx=(x-cx)/float(r),dy=(y-cy)/float(r),d=dx*dx+dy*dy;if(d>1)continue;
  const int a=std::clamp(int(8+75*std::pow(d,6)+78*std::exp(-((dx+.37f)*(dx+.37f)+(dy+.49f)*(dy+.49f))*25)),0,160);
  px(x,y,rgb(245,255,255),a);
 }}
};
inline void background(Canvas&c,int theme){
 auto t=themes[theme];for(int y=0;y<H;y++){C row=blend(t.top,t.bottom,y*255/H);for(int x=0;x<W;x++){float dx=(x-950)/800.f,dy=(y-125)/520.f;int light=std::max(0,int(63*(1-dx*dx-dy*dy)));c.p[y*c.pitch+x]=blend(row,rgb(255,255,255),light);}}
 // The sweeping landscape behind translucent glass, themed instead of tinted.
 for(int x=0;x<W;x++){int y0=int(484+65*std::sin(x*.004f+theme)), y1=int(600+54*std::sin(x*.0051f+1.6f));
  for(int y=std::max(0,y0);y<H;y++)c.p[y*c.pitch+x]=blend(t.land,t.land2,(y-y0)*220/std::max(1,H-y0));
  for(int y=std::max(y1,0);y<H;y++)c.p[y*c.pitch+x]=blend(t.land2,t.deep,(y-y1)*150/std::max(1,H-y1));}
 // Clear glossy soap bubbles and reflected highlights.
 c.bubble(1110,92,155);c.bubble(1058,458,198);c.bubble(63,582,133);c.bubble(930,595,67);c.bubble(1225,268,45);c.bubble(255,115,37);
}
inline void glass(Canvas& c,int x,int y,int w,int h,int radius,C accent,bool active=false){
 c.rounded(x+4,y+7,w,h,radius,rgb(4,28,66),rgb(4,28,66),45);
 c.rounded(x,y,w,h,radius,rgb(255,255,255),rgb(220,245,250),active?245:184);
 c.rounded(x+2,y+2,w-4,h-4,radius-2,active?blend(accent,rgb(255,255,255),198):rgb(253,255,255),active?blend(accent,rgb(255,255,255),139):rgb(209,235,243),active?235:175);
 c.rounded(x+5,y+5,w-10,std::max(6,h/3),std::min(radius-4,h/7),rgb(255,255,255),rgb(255,255,255),65);
}
inline std::string friendly(std::string s){
 if(s.rfind("games/",0)==0||s.rfind("games\\",0)==0)s=s.substr(6);
 for(auto ext:{".zip",".7z",".sis",".SIS",".ZIP",".7Z"})if(s.size()>strlen(ext)&&s.compare(s.size()-strlen(ext),strlen(ext),ext)==0){s.resize(s.size()-strlen(ext));break;}
 return s;
}
inline void game_icon(Canvas&c,int x,int y,C a,C deep,int size){
 c.rounded(x,y,size,size,size/4,blend(a,rgb(255,255,255),104),deep);
 c.rounded(x+4,y+4,size-8,size/2,size/8,rgb(255,255,255),a,105);
 const int bx=x+size/7,by=y+size*5/16,bw=size*5/7,bh=size*5/12;
 c.rounded(bx,by,bw,bh,bh/2,rgb(252,255,255),rgb(142,207,218));
 int k=size/11, cx=bx+bw/4,cy=by+bh/2;
 c.rounded(cx-k*2,cy-k/2,k*4,k,k/3,deep,deep);c.rounded(cx-k/2,cy-k*2,k,k*4,k/3,deep,deep);
 c.circle(bx+bw*3/4,cy-k,k/2+1,a);c.circle(bx+bw*3/4+k,cy+k/2,k/2+1,deep);
}
inline void render(Canvas&c,const C*bg,const std::string&title,const std::vector<std::string>&items,size_t selected,float anim,const Settings&s,bool settings=false){
 const auto t=themes[s.theme]; for(int y=0;y<H;y++)std::memcpy(c.p+y*c.pitch,bg+y*W,W*sizeof(C));
 // Header glass with app mark and visible mode.
 glass(c,28,22,1224,92,28,t.accent);game_icon(c,44,35,t.accent,t.deep,65);
 c.text(125,31,"NX Gage",hero,t.ink);c.text(129,82,"N-GAGE  /  AERO EDITION",small,t.deep);
 c.rounded(942,45,288,46,22,t.accent,t.deep,230);c.text(962,57,theme_names[s.theme],normal,rgb(255,255,255),255);
 glass(c,29,133,758,506,30,t.accent);
 c.text(56,150,title,medium,t.ink,705);
 size_t start=selected<5?0:selected-4;if(items.size()>6&&start>items.size()-6)start=items.size()-6;
 if(settings)start=0;
 const int row_h=settings?75:65, top=settings?208:213;
 for(size_t n=start;n<items.size()&&n<start+6;n++){
  int yy=top+(n-start)*row_h;
  if(n==selected){int shift=int((1.f-anim)*9);glass(c,53+shift,yy,709-shift, row_h-7,18,t.accent,true);}
  else c.rounded(53,yy,709,row_h-7,16,rgb(255,255,255),rgb(221,241,247),110);
  if(!settings){game_icon(c,64,yy+7,t.accent,t.deep,43);c.text(121,yy+14,friendly(items[n]),normal,t.ink,617);}
  else{c.text(75,yy+16,items[n],normal,t.ink,650);}
 }
 if(!settings&&items.size()>6){c.rounded(760,213,5,379,2,t.deep,t.deep,65);int h=std::max(24,int(379*6/items.size()));int y=213+int((379-h)*double(start)/double(items.size()-6));c.rounded(760,y,5,h,2,t.accent,t.deep);}
 glass(c,808,133,444,506,30,t.accent);
 game_icon(c,931,169,t.accent,t.deep,192);
 c.text(840,380,settings?"Graphics & personalization":"CURRENT SELECTION",small,t.deep);
 std::string caption=items.empty()?"No entries":friendly(items[selected]); if(caption.size()>26)caption=caption.substr(0,23)+"...";
 c.text(840,414,caption,medium,t.ink,382);
 c.rounded(840,470,380,65,16,t.deep,t.deep,190);
 c.text(858,481,std::string("Render ")+std::to_string(Settings::factors[s.scale])+"x  /  "+(s.hd?"HD pack ON":"HD pack OFF"),normal,rgb(255,255,255),345);
 c.text(844,553,filter_names[s.filter],small,t.deep,365);
 c.text(844,587,aspect_names[s.aspect],small,t.deep,365);
 c.rounded(29,658,1223,44,18,t.deep,t.deep,235);
 c.text(49,669,settings?"LEFT / RIGHT  Change     A  Change     B  Save & return     Y  Theme":"A  Select     B  Back     X  Settings     Y  Theme     +  Exit",small,rgb(255,255,255),1170);
}
inline std::vector<std::string> rows(const Settings&s){
 return {std::string("Theme: ")+theme_names[s.theme],std::string("Filter: ")+filter_names[s.filter],"Render scale: "+std::to_string(Settings::factors[s.scale])+"x",std::string("Screen: ")+aspect_names[s.aspect],std::string("Texture packs: ")+hd_names[s.hd]};
}
inline void change(Settings&s,size_t row,int dir){auto wrap=[&](int&v,int count){v=(v+dir+count)%count;};switch(row){case 0:wrap(s.theme,4);break;case 1:wrap(s.filter,5);break;case 2:wrap(s.scale,5);break;case 3:wrap(s.aspect,3);break;case 4:wrap(s.hd,3);break;}}
}

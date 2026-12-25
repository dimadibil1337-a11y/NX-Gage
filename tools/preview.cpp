#include "../upstream/src/emu/switch/nx_aero_ui.h"
#include <cassert>
int main(){using namespace nx_aero;Settings s;std::vector<C> bg(W*H),screen(W*H);Canvas b{bg.data(),W},c{screen.data(),W};
for(int theme=0;theme<4;theme++){s.theme=theme;background(b,theme);render(c,bg.data(),"Game library",{"Installed apps / Homebrew","games/SonicN (USA Europe).zip","games/Shadowkey.zip","games/Asphalt Urban GT 2.zip","games/Snakes 3D.zip","games/System Rush.zip"},2,1,s);
char name[60];sprintf(name,"ui013/theme%d.ppm",theme);FILE*f=fopen(name,"wb");fprintf(f,"P6\n%d %d\n255\n",W,H);for(C p:screen){fputc(p&255,f);fputc((p>>8)&255,f);fputc((p>>16)&255,f);}fclose(f);}
s.theme=0;s.scale=4;s.filter=2;s.hd=2;s.aspect=2;assert(s.save("ui013/settings.cfg"));Settings r;r.load("ui013/settings.cfg");assert(r.scale==4&&r.hd==2&&r.filter==2&&r.aspect==2);change(r,2,1);assert(r.scale==0);change(r,2,-1);assert(r.scale==4);
background(b,0);render(c,bg.data(),"Settings",rows(s),2,1,s,true);FILE*f=fopen("ui013/settings.ppm","wb");fprintf(f,"P6\n%d %d\n255\n",W,H);for(C p:screen){fputc(p&255,f);fputc((p>>8)&255,f);fputc((p>>16)&255,f);}fclose(f);
puts("theme rendering and settings roundtrip passed");}

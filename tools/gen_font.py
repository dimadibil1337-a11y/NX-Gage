from PIL import Image,ImageFont,ImageDraw
from pathlib import Path
out=Path('upstream/src/emu/switch/nx_aero_font.h')
f=out.open('w')
f.write('#pragma once\n#include <cstdint>\nnamespace nx_aero {\nstruct Font {int w,h;const unsigned char* pixels;const unsigned char* advance;};\n')
for name,size,bold in [('small',20,False),('normal',26,False),('medium',31,True),('hero',46,True)]:
 font=ImageFont.truetype('/usr/share/fonts/truetype/noto/NotoSansDisplay-'+('Bold' if bold else 'Regular')+'.ttf',size)
 w=size+5; h=size+10
 atlas=Image.new('L',(w,h*95))
 d=ImageDraw.Draw(atlas)
 adv=[]
 for i,c in enumerate(map(chr,range(32,127))):
  d.text((0,i*h+size),c,font=font,fill=255,anchor='ls')
  adv.append(max(1,round(font.getlength(c))))
 a=atlas.tobytes();f.write('static const unsigned char '+name+'_bits[]={'+','.join(map(str,a))+'};\n')
 f.write('static const unsigned char '+name+'_adv[]={'+','.join(map(str,adv))+'};\n')
 f.write('static const Font '+name+'={'+str(w)+','+str(h)+','+name+'_bits,'+name+'_adv};\n')
f.write('}\n')

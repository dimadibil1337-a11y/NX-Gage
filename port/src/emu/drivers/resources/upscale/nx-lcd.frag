precision highp float;
uniform sampler2D u_tex;
uniform vec2 u_texelDelta;
in vec2 r_texcoord;
out vec4 o_color;
void main(){
 vec4 c=texture(u_tex,r_texcoord);
 float scan=0.82+0.18*smoothstep(0.03,0.30,fract(r_texcoord.y/u_texelDelta.y));
 o_color=vec4(c.rgb*scan,c.a);
}
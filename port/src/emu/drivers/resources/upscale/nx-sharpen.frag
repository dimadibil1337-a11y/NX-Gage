precision highp float;
uniform sampler2D u_tex;
uniform vec2 u_texelDelta;
in vec2 r_texcoord;
out vec4 o_color;
void main(){
 vec4 c=texture(u_tex,r_texcoord);
 vec3 blur=(texture(u_tex,r_texcoord+vec2(u_texelDelta.x,0)).rgb+texture(u_tex,r_texcoord-vec2(u_texelDelta.x,0)).rgb+texture(u_tex,r_texcoord+vec2(0,u_texelDelta.y)).rgb+texture(u_tex,r_texcoord-vec2(0,u_texelDelta.y)).rgb)*0.25;
 o_color=vec4(clamp(c.rgb+(c.rgb-blur)*0.6,0.0,1.0),c.a);
}
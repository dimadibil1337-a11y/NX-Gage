// SPDX-License-Identifier: GPL-3.0-or-later
// Generated from drivers/resources/gles; required built-in shaders for the Switch.
#pragma once
#include <string_view>
namespace eka2l1::drivers {
inline std::string_view nx_builtin_shader(std::string_view path) {
    constexpr std::string_view prefix = "romfs:/resources/";
    if (!path.starts_with(prefix)) return {};
    path.remove_prefix(prefix.size());
    while (!path.empty() && path.front() == '/') path.remove_prefix(1);
    if (path == "brush.frag") return R"NXGLSL(#version 300 es

precision mediump float;

uniform vec4 u_color;
out vec4 o_color;

void main() {
    o_color = (u_color / 255.0);
})NXGLSL";
    if (path == "brush.vert") return R"NXGLSL(#version 300 es

precision mediump float;

layout (location = 0) in vec2 in_position;

uniform mat4 u_proj;
uniform mat4 u_model;

void main() {
    gl_Position = u_proj * u_model * vec4(in_position, 0.0, 1.0);
    gl_Position.y = -gl_Position.y;
})NXGLSL";
    if (path == "pen.frag") return R"NXGLSL(#version 300 es

// Based on: https://stackoverflow.com/questions/6017176/gllinestipple-deprecated-in-opengl-3-1
// Thanks rabbid76!

precision highp float;

flat in vec2 out_lineStartingPoint;
in vec2 out_lineCurrentProcessingPoint;

uniform vec4 u_color;
uniform uint u_pattern;
uniform vec2 u_viewport;

out vec4 o_color;

void main() {
    vec2 dirvec = (out_lineCurrentProcessingPoint - out_lineStartingPoint) * u_viewport;
    float dist = length(dirvec);

    uint bit_in_pattern = uint(round(dist)) & 15U;
    uint bit_mask = 1U << bit_in_pattern;

    if ((u_pattern & bit_mask) == 0U)
        discard;

    o_color = u_color / 255.0;
})NXGLSL";
    if (path == "pen.vert") return R"NXGLSL(#version 300 es

// Based on: https://stackoverflow.com/questions/6017176/gllinestipple-deprecated-in-opengl-3-1
// Thanks rabbid76!

precision highp float;

layout (location = 0) in vec2 in_position;

uniform mat4 u_proj;
uniform mat4 u_model;
uniform float u_pointSize;

flat out vec2 out_lineStartingPoint;
out vec2 out_lineCurrentProcessingPoint;

void main() {
    gl_Position = u_proj * u_model * vec4(in_position, 0.0, 1.0);
    gl_Position.y = -gl_Position.y;
    gl_PointSize = u_pointSize;

    // Flat will keep the original value non-interpolated, and the other one will be interpolated
    // and will give out current position of fragment processing.
    out_lineStartingPoint = gl_Position.xy / gl_Position.w;
    out_lineCurrentProcessingPoint = out_lineStartingPoint;
})NXGLSL";
    if (path == "sprite_mask.frag") return R"NXGLSL(#version 300 es

precision highp float;

uniform sampler2D u_tex;
uniform sampler2D u_mask;
uniform float u_invert;
uniform float u_flat;
uniform vec4 u_color;

in vec2 r_texcoord;
out vec4 o_color;

void main() {
    vec4 maskValue = texture(u_mask, r_texcoord);
    maskValue = mix(maskValue, vec4(1.0) - maskValue, vec4(u_invert));

    vec4 colorOriginal = texture(u_tex, r_texcoord) * (u_color / 255.0);
    colorOriginal.a = mix(maskValue.r, 1.0 - step(maskValue.r, 0.0), step(1.0, u_flat));

    o_color = colorOriginal;
})NXGLSL";
    if (path == "sprite_norm.frag") return R"NXGLSL(#version 300 es

precision highp float;

uniform sampler2D u_tex;
uniform vec4 u_color;

in vec2 r_texcoord;
out vec4 o_color;

void main() {
    o_color = texture(u_tex, r_texcoord) * (u_color / 255.0);
})NXGLSL";
    if (path == "sprite_norm.vert") return R"NXGLSL(#version 300 es

precision highp float;

layout (location = 0) in vec2 in_position;
layout (location = 1) in vec2 in_texcoord;

out vec2 r_texcoord;
out vec4 r_color;

uniform mat4 u_proj;
uniform mat4 u_model;
uniform vec4 u_color;

void main() {
    gl_Position = u_proj * u_model * vec4(in_position, 0.0, 1.0);
    gl_Position.y = -gl_Position.y;
    r_texcoord = in_texcoord;
    r_color = u_color;
})NXGLSL";
    if (path == "sprite_upscaled.frag") return R"NXGLSL(#version 300 es

precision highp float;

uniform sampler2D u_tex;
uniform vec4 u_color;

in vec2 r_texcoord;
out vec4 o_color;

void main() {
    o_color = texture(u_tex, r_texcoord) * (u_color / 255.0);
})NXGLSL";
    if (path == "upscale/2xBR.frag") return R"NXGLSL(/*
   Hyllian's 2xBR Shader
   
   Copyright (C) 2011 Hyllian/Jararaca - sergiogdb@gmail.com
   This program is free software; you can redistribute it and/or
   modify it under the terms of the GNU General Public License
   as published by the Free Software Foundation; either version 2
   of the License, or (at your option) any later version.
   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.
   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software
   Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
*/
// filter="nearest" output_width="200%" output_height="200%"

#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif

uniform vec2 u_texelDelta;
uniform sampler2D u_tex;

in vec2 r_texcoord;
out vec4 o_color;

const vec3 dtt = vec3(65536.0, 255.0, 1.0);

float reduce(vec3 color) {
	return dot(color, dtt);
}

void main() {
	vec2 v_texcoord0[3];
	v_texcoord0[0] = r_texcoord;
	v_texcoord0[1] = vec2(0.0, -u_texelDelta.y);
	v_texcoord0[2] = vec2(-u_texelDelta.x, 0.0);

	vec2 fp = fract(v_texcoord0[0] / u_texelDelta);

	vec2 g1 = v_texcoord0[1] * (step(0.5, fp.x) + step(0.5, fp.y) - 1.0) +
			v_texcoord0[2] * (step(0.5, fp.x) - step(0.5, fp.y));
	vec2 g2 = v_texcoord0[1] * (step(0.5, fp.y) - step(0.5, fp.x)) +
			v_texcoord0[2] * (step(0.5, fp.x) + step(0.5, fp.y) - 1.0);

	vec3 B = texture(u_tex, v_texcoord0[0] + g1     ).xyz;
	vec3 C = texture(u_tex, v_texcoord0[0] + g1 - g2).xyz;
	vec3 D = texture(u_tex, v_texcoord0[0]      + g2).xyz;
	vec3 E = texture(u_tex, v_texcoord0[0]          ).xyz;
	vec3 F = texture(u_tex, v_texcoord0[0]      - g2).xyz;
	vec3 G = texture(u_tex, v_texcoord0[0] - g1 + g2).xyz;
	vec3 H = texture(u_tex, v_texcoord0[0] - g1     ).xyz;
	vec3 I = texture(u_tex, v_texcoord0[0] - g1 - g2).xyz;

	float b = reduce(B);
	float c = reduce(C);
	float d = reduce(D);
	float e = reduce(E);
	float f = reduce(F);
	float g = reduce(G);
	float h = reduce(H);
	float i = reduce(I);
	
	o_color = vec4(E,1.0);	

	if (h==f && h!=e && ( e==g && (h==i || e==d) || e==c && (h==i || e==b) ))
	{
		o_color.rgb = mix(E, F, 0.5);
	}
})NXGLSL";
    if (path == "upscale/nx-sharpen.frag") return R"NXGLSL(precision highp float;
uniform sampler2D u_tex;
uniform vec2 u_texelDelta;
in vec2 r_texcoord;
out vec4 o_color;
void main(){
 vec4 c=texture(u_tex,r_texcoord);
 vec3 blur=(texture(u_tex,r_texcoord+vec2(u_texelDelta.x,0)).rgb+texture(u_tex,r_texcoord-vec2(u_texelDelta.x,0)).rgb+texture(u_tex,r_texcoord+vec2(0,u_texelDelta.y)).rgb+texture(u_tex,r_texcoord-vec2(0,u_texelDelta.y)).rgb)*0.25;
 o_color=vec4(clamp(c.rgb+(c.rgb-blur)*0.6,0.0,1.0),c.a);
})NXGLSL";
    if (path == "upscale/nx-lcd.frag") return R"NXGLSL(precision highp float;
uniform sampler2D u_tex;
uniform vec2 u_texelDelta;
in vec2 r_texcoord;
out vec4 o_color;
void main(){
 vec4 c=texture(u_tex,r_texcoord);
 float scan=0.82+0.18*smoothstep(0.03,0.30,fract(r_texcoord.y/u_texelDelta.y));
 o_color=vec4(c.rgb*scan,c.a);
})NXGLSL";
    return {};
}
}

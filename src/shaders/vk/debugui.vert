#version 450
layout(location=0) in vec2 pos;
layout(location=1) in vec2 uv;
layout(location=2) in vec4 color;
layout(set=0,binding=0,std140) uniform Params { mat4 projection; } p;
layout(location=0) out vec2 texcoord;
layout(location=1) out vec4 tint;
void main() { gl_Position = p.projection * vec4(pos, 0.0, 1.0); texcoord=uv; tint=color; }

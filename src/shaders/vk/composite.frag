#version 450
layout(set=0,binding=1) uniform sampler2D uTex0;
layout(location=0) in vec2 vUV;
layout(location=0) out vec4 oColor;
void main() { oColor=texture(uTex0,vUV); }

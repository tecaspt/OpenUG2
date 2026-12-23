#version 450
layout(set=0,binding=0,std140) uniform BlurParams { vec4 uDir; float uAlpha; } p;
layout(set=0,binding=1) uniform sampler2D uTex0;
layout(location=0) in vec2 vUV;
layout(location=0) out vec4 oColor;
void main(){if(p.uAlpha<0.0){vec2 s=p.uDir.z*(2.0*vUV-1.0)-p.uDir.xy;oColor=0.25*(texture(uTex0,vUV)+texture(uTex0,vUV+s)+texture(uTex0,vUV+2.0*s)+texture(uTex0,vUV+3.0*s));}else oColor=vec4(texture(uTex0,vUV).rgb,p.uAlpha);}

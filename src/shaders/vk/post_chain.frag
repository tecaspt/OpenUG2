#version 450
layout(set=0,binding=0,std140) uniform PostParams { vec4 uTint; vec4 uDelta; float uMode; float uGain; int uOther; int uHistoryValid; } p;
layout(set=0,binding=1) uniform sampler2D uTex0;
layout(set=0,binding=2) uniform sampler2D uOther;
layout(location=0) in vec2 vUV;
layout(location=0) out vec4 oColor;
void main(){vec4 c=texture(uTex0,vUV);vec4 o=c;if(p.uMode<0.5){float l=dot(c.rgb,vec3(0.3,0.59,0.11));vec4 a=texture(uOther,vec2(l,c.r));vec4 b=texture(uOther,vec2(c.g,c.b));o=vec4(mix(vec3(a.r,b.g,b.b),c.rgb,a.a),a.a*(a.r+1.0-a.a));}else if(p.uMode<1.5)o=vec4(c.rgb+0.4*clamp(1.0-max(c.r,c.g)+c.b,0.0,1.0)*p.uTint.rgb,c.a);else if(p.uMode<2.5)o=vec4(p.uTint.a*c.a+(1.0-p.uTint.a)*vec3(c.r,c.g,texture(uOther,vec2(c.g,c.b)).b),p.uTint.a+(1.0-p.uTint.a)*(1.0-p.uTint.a));else if(p.uMode<4.5){vec2 d=p.uDelta.xy;o=(texture(uTex0,vUV+d)+texture(uTex0,vUV-d))/3.0+(texture(uTex0,vUV+3.0*d)+texture(uTex0,vUV-3.0*d))/6.0;}else if(p.uMode<5.5){vec3 x=clamp(4.0*(c.rgb-vec3(p.uDelta.x)),0.0,1.0);x*=dot(x,vec3(150.0/255.0));o=vec4(x*x,0.0);}else if(p.uMode<6.5)o=max(c-(176.0/255.0)*texture(uOther,vUV),0.0);else if(p.uMode<7.5)o=p.uHistoryValid!=0?c*vec4(120.0,90.0,170.0,255.0)/255.0:vec4(0.0);else if(p.uMode<8.5)o=p.uDelta.x*c+texture(uOther,vUV);else if(p.uMode<9.5)o=c+texture(uOther,vUV);oColor=o;}

#version 450
layout(set=0,binding=0,std140) uniform TintParams { vec4 uTint; float uGain; } p;
layout(set=0,binding=1) uniform sampler2D uTex0;
layout(location=0) in vec2 vUV;
layout(location=0) out vec4 oColor;
vec4 curve(vec4 x){vec4 s=(1.0-x/0.4)*(1.0/p.uGain-2.0);vec4 hi=step(0.4,x);return mix(x,x-s,hi)/mix(1.0+s,1.0-s,hi);}vec4 lookup(vec4 x){vec4 t=clamp(32.0*x-0.5,0.0,31.0);vec4 lo=floor(t);return mix(floor(255.0*curve(lo/31.0)),floor(255.0*curve(min(lo+1.0,31.0)/31.0)),t-lo)/255.0;}vec4 quant(vec4 x){return floor(clamp(x,0.0,1.0)*255.0+0.5)/255.0;}void main(){vec3 c=texture(uTex0,vUV).rgb;vec4 g=lookup(vec4(c,dot(c,vec3(0.3,0.59,0.11))));float a=g.a*(g.r+1.0-g.a); c=quant(vec4(mix(g.rgb,c,g.a),a)).rgb;a=quant(vec4(a)).r; c=quant(vec4(c+p.uTint.rgb*(0.4*clamp(1.0-max(c.r,c.g)+c.b,0.0,1.0)),a)).rgb;float t=clamp(256.0*c.b-0.5,0.0,255.0); float lo=floor(t);float x=lo/255.0; float y=min(lo+1.0,255.0)/255.0;float z0=floor(255.0*x/(1.0+(1.0-x)*(1.0/0.45-2.0)));float z1=floor(255.0*y/(1.0+(1.0-y)*(1.0/0.45-2.0)));float z=mix(z0,z1,t-lo)/255.0;oColor=vec4((1.0-p.uTint.a)*vec3(c.r,c.g,z)+p.uTint.a*a,1.0);}

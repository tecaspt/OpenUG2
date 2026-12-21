#version 450
layout(set=0,binding=1) uniform sampler2D uTex0;
layout(location=0) in vec2 vUV;
layout(location=0) out vec4 oColor;
void main() {
    vec2 p=vUV;
    float inset=(1.0-p.y)*0.025;
    float dx=min(p.x-inset,1.0-inset-p.x)*265.0;
    if(dx<0.0) discard;
    vec2 edge=vec2(dx,min(p.y,1.0-p.y)*45.0);
    float d=min(edge.x,edge.y);
    if(d<1.0) oColor=vec4(0.025,0.025,0.03,1.0);
    else if(d<3.0) oColor=vec4(vec3(p.y>0.5?0.38:0.12),1.0);
    else oColor=texture(uTex0,vec2(1.0-p.x,p.y));
}

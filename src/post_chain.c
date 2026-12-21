#include "post_chain.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>

typedef struct PostParams {
    float tint[4], delta[4];
    float mode, gain;
    int other, history_valid;
} PostParams;
static const RhiParamField fields[] = {
    {"uTint", RHI_PARAM_VEC4, offsetof(PostParams,tint), 1},
    {"uDelta", RHI_PARAM_VEC4, offsetof(PostParams,delta), 1},
    {"uMode", RHI_PARAM_FLOAT, offsetof(PostParams,mode), 1},
    {"uGain", RHI_PARAM_FLOAT, offsetof(PostParams,gain), 1},
    {"uOther", RHI_PARAM_INT, offsetof(PostParams,other), 1},
    {"uHistoryValid", RHI_PARAM_INT, offsetof(PostParams,history_valid), 1}
};
static const RhiParamLayout layout = {fields, 6, sizeof(PostParams), "post chain"};
static const RhiParamLayout *const blocks[] = {&layout};

static const char fragment[] =
    "uniform sampler2D uTex0; uniform sampler2D uOther; uniform vec4 uTint,uDelta;"
    "uniform float uMode,uGain; uniform int uHistoryValid; varying vec2 vUV;"
    "void main(){vec4 c=texture2D(uTex0,vUV);vec4 o=c;"
    "if(uMode<0.5){float l=dot(c.rgb,vec3(0.3,0.59,0.11));"
    "vec4 a=texture2D(uOther,vec2(l,c.r));vec4 b=texture2D(uOther,vec2(c.g,c.b));"
    "o=vec4(mix(vec3(a.r,b.g,b.b),c.rgb,a.a),a.a*(a.r+1.0-a.a));}"
    "else if(uMode<1.5)o=vec4(c.rgb+0.4*clamp(1.0-max(c.r,c.g)+c.b,0.0,1.0)*uTint.rgb,c.a);"
    "else if(uMode<2.5)o=vec4(uTint.a*c.a+(1.0-uTint.a)*vec3(c.r,c.g,texture2D(uOther,vec2(c.g,c.b)).b),uTint.a+(1.0-uTint.a)*(1.0-uTint.a));"
    "else if(uMode<3.5){vec2 d=uDelta.xy; o=(texture2D(uTex0,vUV+vec2(-d.x,-d.y))+"
    "texture2D(uTex0,vUV+vec2(d.x,-d.y))+texture2D(uTex0,vUV+vec2(-d.x,d.y))+"
    "texture2D(uTex0,vUV+d))*0.25;}"
    "else if(uMode<4.5){vec2 d=uDelta.xy;o=(texture2D(uTex0,vUV+d)+texture2D(uTex0,vUV-d))/3.0+"
    "(texture2D(uTex0,vUV+3.0*d)+texture2D(uTex0,vUV-3.0*d))/6.0;}"
    "else if(uMode<5.5){vec3 x=clamp(4.0*(c.rgb-vec3(185.0/510.0)),0.0,1.0);"
    "x*=dot(x,vec3(150.0/255.0));o=vec4(x*x,0.0);}"
    "else if(uMode<6.5)o=max(c-(176.0/255.0)*texture2D(uOther,vUV),0.0);"
    "else if(uMode<7.5)o=uHistoryValid!=0?c*vec4(120.0,90.0,170.0,255.0)/255.0:vec4(0.0);"
    "else if(uMode<8.5)o=(22.0/255.0)*c+texture2D(uOther,vUV);"
    "else if(uMode<9.5)o=c+texture2D(uOther,vUV);"
    "gl_FragColor=o;}";

static void free_textures(PostChain *p) {
    for (int i=0;i<2;i++) { if(p->full[i].id) rhi_texture_destroy(p->full[i]); if(p->history[i].id) rhi_texture_destroy(p->history[i]); p->full[i].id=p->history[i].id=0; }
    for (int i=0;i<3;i++) { if(p->half[i].id) rhi_texture_destroy(p->half[i]); p->half[i].id=0; }
    if(p->gain_map.id)rhi_texture_destroy(p->gain_map);
    if(p->ramp.id)rhi_texture_destroy(p->ramp);
    p->gain_map.id=p->ramp.id=0;
    p->width=p->height=p->history_valid=p->history_index=0;
}
static int create_tex(RhiTexture *t, int w, int h, RhiSampler sampler) {
    RhiTextureDesc d={RHI_TEXTURE_2D,RHI_FORMAT_RGBA8,w,h,RHI_TEXTURE_SAMPLED|RHI_TEXTURE_COLOR_TARGET};
    *t=rhi_texture_create(&d);
    return t->id && rhi_texture_upload(*t,0,0,NULL,0)==RHI_OK && rhi_texture_set_sampler(*t,sampler)==RHI_OK;
}
/* Captured byte values; the two-dimensional map is separable. */
static const unsigned char gain_bytes[32]={0, 2, 6, 10, 14, 19, 24, 31, 39, 48, 59, 74, 92, 119, 142, 161, 175, 187, 197, 206, 213, 219, 225, 230, 234, 238, 241, 244, 247, 250, 252, 255};
static const unsigned char ramp_bytes[256]={0, 0, 1, 2, 3, 4, 4, 5, 6, 7, 8, 9, 9, 10, 11, 12, 13, 14, 14, 15, 16, 17, 18, 19, 19, 20, 21, 22, 23, 24, 25, 25, 26, 27, 28, 29, 30, 31, 31, 32, 33, 34, 35, 36, 37, 38, 38, 39, 40, 41, 42, 43, 44, 45, 45, 46, 47, 48, 49, 50, 51, 52, 53, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 74, 75, 76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 125, 126, 127, 128, 129, 130, 131, 132, 133, 134, 135, 136, 137, 138, 139, 140, 141, 142, 143, 144, 145, 146, 147, 148, 149, 150, 151, 153, 154, 155, 156, 157, 158, 159, 160, 161, 162, 163, 164, 165, 166, 167, 168, 170, 171, 172, 173, 174, 175, 176, 177, 178, 179, 180, 182, 183, 184, 185, 186, 187, 188, 189, 190, 191, 193, 194, 195, 196, 197, 198, 199, 200, 202, 203, 204, 205, 206, 207, 208, 210, 211, 212, 213, 214, 215, 216, 218, 219, 220, 221, 222, 223, 225, 226, 227, 228, 229, 230, 232, 233, 234, 235, 236, 238, 239, 240, 241, 242, 244, 245, 246, 247, 248, 250, 251, 252, 253, 255};
static int create_lookups(PostChain *p, RhiSampler sampler) {
    unsigned char gain[32*32*4], ramp[256*4];
    RhiTextureDesc d={RHI_TEXTURE_2D,RHI_FORMAT_RGBA8,32,32,RHI_TEXTURE_SAMPLED};
    for(int y=0;y<32;y++)for(int x=0;x<32;x++) {
        unsigned char *v=gain+4*(y*32+x);
        v[0]=gain_bytes[y];v[1]=gain_bytes[x];v[2]=gain_bytes[y];v[3]=gain_bytes[x];
    }
    for(int i=0;i<256;i++) { ramp[4*i]=ramp[4*i+1]=ramp[4*i+3]=(unsigned char)i; ramp[4*i+2]=ramp_bytes[i]; }
    p->gain_map=rhi_texture_create(&d);
    if(!p->gain_map.id || rhi_texture_upload(p->gain_map,0,0,gain,sizeof gain)!=RHI_OK ||
       rhi_texture_set_sampler(p->gain_map,sampler)!=RHI_OK)return 0;
    d.width=1;d.height=256;p->ramp=rhi_texture_create(&d);
    return p->ramp.id && rhi_texture_upload(p->ramp,0,0,ramp,sizeof ramp)==RHI_OK &&
           rhi_texture_set_sampler(p->ramp,sampler)==RHI_OK;
}
int post_chain_prepare(PostChain *p, int w, int h, RhiBackend backend) {
    static const char *const names[]={"aPosition","aUV"};
    static const char vs_gl[]="#version 120\nattribute vec2 aPosition;attribute vec2 aUV;varying vec2 vUV;void main(){vUV=aUV;gl_Position=vec4(aPosition,0.0,1.0);}";
    static const char vs_es[]="attribute vec2 aPosition;attribute vec2 aUV;varying mediump vec2 vUV;void main(){vUV=aUV;gl_Position=vec4(aPosition,0.0,1.0);}";
    char fs[4096];
    if (!p || w<2 || h<2) return 0;
    if(!p->shader.id) {
        RhiShaderDesc sd={0}; RhiPipelineDesc pd;
        snprintf(fs,sizeof fs,"%s%s",backend==RHI_BACKEND_GLES2?"precision mediump float;":"#version 120\n",fragment);
        sd.vertex_source=backend==RHI_BACKEND_GLES2?vs_es:vs_gl; sd.fragment_source=fs;
        sd.attribute_names=names;sd.attribute_count=2;sd.label="world post chain";sd.param_blocks=blocks;sd.param_block_count=1;
        p->shader=rhi_shader_create(&sd); if(!p->shader.id)return 0;
        rhi_pipeline_desc_init(&pd);pd.shader=p->shader;pd.vertex.attrib_count=2;
        pd.vertex.attribs[0].location=0;pd.vertex.attribs[0].format=RHI_VERTEX_FLOAT2;
        pd.vertex.attribs[1].location=1;pd.vertex.attribs[1].offset=2*sizeof(float);pd.vertex.attribs[1].format=RHI_VERTEX_FLOAT2;
        pd.vertex.stride[0]=4*sizeof(float);pd.depth_test=pd.depth_write=pd.blend=pd.stencil_test=0;
        pd.cull=RHI_CULL_NONE;pd.color_write=15;p->pipeline=rhi_pipeline_create(&pd);
        if(!p->pipeline.id)return 0;
    }
    if (!p->pipeline.id) return 0;
    if(p->width==w && p->height==h && p->full[0].id)return 1;
    free_textures(p);
    RhiSampler s=rhi_sampler_create(&(RhiSamplerDesc){RHI_FILTER_LINEAR,RHI_FILTER_LINEAR,RHI_MIP_NONE,RHI_WRAP_CLAMP,RHI_WRAP_CLAMP,1.f});
    if(!s.id) return 0;
    if(!create_lookups(p,s))goto failed;
    for(int i=0;i<2;i++) if(!create_tex(&p->full[i],w,h,s) || !create_tex(&p->history[i],w,h,s))goto failed;
    for(int i=0;i<3;i++) if(!create_tex(&p->half[i],w/2,h/2,s))goto failed;
    p->width=w;p->height=h;return 1;
failed:
    free_textures(p);return 0;
}
static int pass(PostChain *p,RhiTexture dst,RhiTexture src,RhiTexture other,float mode,float dx,float dy,RhiBuffer vertices) {
    RhiPassDesc d={.color={dst,0}}; PostParams *q=rhi_shader_params(p->shader,0);
    if(!q || rhi_cmd_begin_pass(&d)!=RHI_OK)return 0;
    q->mode=mode;q->delta[0]=dx;q->delta[1]=dy;q->other=1;q->history_valid=p->history_valid;
    rhi_cmd_bind_pipeline(p->pipeline);rhi_cmd_bind_vertex_buffer(0,vertices,0);
    rhi_cmd_bind_texture(0,src);rhi_cmd_bind_texture(1,other);rhi_cmd_draw(3,0);
    rhi_cmd_end_pass();return 1;
}
int post_chain_draw(PostChain *p,RhiTexture source,RhiBuffer vertices,int dw,int dh,const float tint[4],float gain) {
    RhiStateSnapshot state; PostParams *q; int n;
    if(!p || !p->full[0].id || !source.id || !vertices.id)return 0;
    q=rhi_shader_params(p->shader,0);if(!q)return 0;
    memcpy(q->tint,tint,4*sizeof(float));q->gain=gain;q->other=1;
    rhi_cmd_save_state(&state);
#define PASS(d,s,o,m,x,y) do { if(!pass(p,d,s,o,m,x,y,vertices))goto fail; } while(0)
    /* Initial four-tap reduction and two separable blur pairs. */
    PASS(p->half[0],source,source,3,0.5f/p->width,0.5f/p->height);
    for(int i=0;i<2;i++) { PASS(p->half[1],p->half[0],source,4,1.f/(p->width/2),0); PASS(p->half[0],p->half[1],source,4,0,1.f/(p->height/2)); }
    /* Gain map, saturation/tint and ramp are separate RGBA8 writes. */
    PASS(p->full[0],source,p->gain_map,0,0,0);
    PASS(p->full[1],p->full[0],source,1,0,0);
    PASS(p->full[0],p->full[1],p->ramp,2,0,0);
    /* Overbright, two blur pairs, then reverse-subtract the reduced scene. */
    PASS(p->half[2],p->full[0],source,10,0,0);
    PASS(p->half[0],p->half[2],source,5,0,0);
    for(int i=0;i<2;i++) { PASS(p->half[1],p->half[0],source,4,1.f/(p->width/2),0); PASS(p->half[0],p->half[1],source,4,0,1.f/(p->height/2)); }
    PASS(p->half[1],p->half[0],p->half[2],6,0,0);
    /* The separately submitted retail flare primitives are not yet present
     * in this history texture; retain and decay the bloom contribution. */
    n=1-p->history_index;
    PASS(p->history[n],p->history[p->history_index],source,7,0,0);
    PASS(p->history[p->history_index],p->half[1],p->history[n],8,0,0);
    n=p->history_index;p->history_valid=1;
    PASS(p->full[1],p->full[0],p->history[n],9,0,0);
    rhi_cmd_restore_state(&state);rhi_cmd_set_viewport(0,0,dw,dh);
    q->mode=10;q->other=1;rhi_cmd_bind_pipeline(p->pipeline);rhi_cmd_bind_vertex_buffer(0,vertices,0);
    rhi_cmd_bind_texture(0,p->full[1]);rhi_cmd_bind_texture(1,p->history[n]);rhi_cmd_draw(3,0);
    rhi_cmd_restore_state(&state);
#undef PASS
    return 1;
fail:
    rhi_cmd_restore_state(&state);return 0;
}
void post_chain_destroy(PostChain *p) { if(!p)return;free_textures(p);if(p->shader.id)rhi_shader_destroy(p->shader);memset(p,0,sizeof(*p)); }

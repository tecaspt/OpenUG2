#include "post_chain.h"
#ifdef N2_GLES
#include "rhi_gl.h"
#endif
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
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
    "uniform float uMode,uGain; uniform int uHistoryValid; varying UVP vec2 vUV;"
    "void main(){vec4 c=texture2D(uTex0,vUV);vec4 o=c;"
    "if(uMode<0.5){float l=dot(c.rgb,vec3(0.3,0.59,0.11));"
    "vec4 a=texture2D(uOther,vec2(l,c.r));vec4 b=texture2D(uOther,vec2(c.g,c.b));"
    "o=vec4(mix(vec3(a.r,b.g,b.b),c.rgb,a.a),a.a*(a.r+1.0-a.a));}"
    "else if(uMode<1.5)o=vec4(c.rgb+0.4*clamp(1.0-max(c.r,c.g)+c.b,0.0,1.0)*uTint.rgb,c.a);"
    "else if(uMode<2.5)o=vec4(uTint.a*c.a+(1.0-uTint.a)*vec3(c.r,c.g,texture2D(uOther,vec2(c.g,c.b)).b),uTint.a+(1.0-uTint.a)*(1.0-uTint.a));"
    "else if(uMode<4.5){vec2 d=uDelta.xy;o=(texture2D(uTex0,vUV+d)+texture2D(uTex0,vUV-d))/3.0+"
    "(texture2D(uTex0,vUV+3.0*d)+texture2D(uTex0,vUV-3.0*d))/6.0;}"
    "else if(uMode<5.5){vec3 x=clamp(4.0*(c.rgb-vec3(uDelta.x)),0.0,1.0);"
    "x*=dot(x,vec3(150.0/255.0));o=vec4(x*x,0.0);}"
    "else if(uMode<6.5)o=max(c-(176.0/255.0)*texture2D(uOther,vUV),0.0);"
    "else if(uMode<7.5)o=uHistoryValid!=0?c*vec4(120.0,90.0,170.0,255.0)/255.0:vec4(0.0);"
    "else if(uMode<8.5)o=uDelta.x*c+texture2D(uOther,vUV);"
    "else if(uMode<9.5)o=c+texture2D(uOther,vUV);"
    "gl_FragColor=o;}";

/* ------------------------------------------------------------------------- */
/* Merged chain                                                              */
/* ------------------------------------------------------------------------- */
typedef struct MergedParams {
    float tint[4], pix[2], step[2], offset, gain_h, pad[2], decay[3], pad2, add[3];
    int gain_unit, ramp_unit, history_unit, scene_unit, streaks_unit;
} MergedParams;
static const RhiParamField merged_fields[] = {
    {"uTint", RHI_PARAM_VEC4, offsetof(MergedParams,tint), 1},
    {"uPix", RHI_PARAM_VEC2, offsetof(MergedParams,pix), 1},
    {"uStep", RHI_PARAM_VEC2, offsetof(MergedParams,step), 1},
    {"uOffset", RHI_PARAM_FLOAT, offsetof(MergedParams,offset), 1},
    {"uGainH", RHI_PARAM_FLOAT, offsetof(MergedParams,gain_h), 1},
    {"uDecay", RHI_PARAM_VEC3, offsetof(MergedParams,decay), 1},
    {"uGain", RHI_PARAM_INT, offsetof(MergedParams,gain_unit), 1},
    {"uRamp", RHI_PARAM_INT, offsetof(MergedParams,ramp_unit), 1},
    {"uHistory", RHI_PARAM_INT, offsetof(MergedParams,history_unit), 1},
    {"uScene", RHI_PARAM_INT, offsetof(MergedParams,scene_unit), 1},
    {"uStreaks", RHI_PARAM_INT, offsetof(MergedParams,streaks_unit), 1},
    {"uAdd", RHI_PARAM_VEC3, offsetof(MergedParams,add), 1}
};
static const RhiParamLayout merged_layout = {merged_fields, 12, sizeof(MergedParams), "merged post chain"};
static const RhiParamLayout *const merged_blocks[] = {&merged_layout};

/* Gain map, saturation/tint and ramp, each stage rounded as its RGBA8 target did. */
#define GRADE_GLSL \
    "uniform UVP sampler2D uGain,uRamp; uniform UVP vec4 uTint;" \
    "UVP vec3 q8(UVP vec3 x){return floor(clamp(x,0.0,1.0)*255.0+0.5)/255.0;}" \
    "UVP vec3 grade(UVP vec3 c){" \
    "UVP vec4 a=texture2D(uGain,vec2(dot(c,vec3(0.3,0.59,0.11)),c.r));" \
    "UVP vec2 b=texture2D(uGain,c.gb).gb;" \
    "c=q8(mix(vec3(a.r,b),c,a.a));" \
    "UVP float k=floor(a.a*(a.r+1.0-a.a)*255.0+0.5)/255.0;" \
    "c=q8(c+0.4*clamp(1.0-max(c.r,c.g)+c.b,0.0,1.0)*uTint.rgb);" \
    "return q8(uTint.a*k+(1.0-uTint.a)*vec3(c.rg,texture2D(uRamp,c.gb).b));}"
#define HEAD_GLSL "uniform UVP sampler2D uTex0; varying UVP vec2 vUV;"
/* Vertical or horizontal half of the blur: (1,4,8,10,8,4,1)/36, two texels apart. */
#define KERNEL_GLSL(T) \
    T "(vUV)*(10.0/36.0)+(" T "(vUV+d)+" T "(vUV-d))*(8.0/36.0)+(" T "(vUV+2.0*d)+" T "(vUV-2.0*d))*(4.0/36.0)" \
    "+(" T "(vUV+3.0*d)+" T "(vUV-3.0*d))*(1.0/36.0)"

static const char *const merged_source[POST_PROGRAMS] = {
    /* half: mean of the four graded scene texels; uPix is half a scene texel */
    HEAD_GLSL GRADE_GLSL
    "uniform UVP vec2 uPix;"
    "void main(){UVP vec2 e=vec2(uPix.x,-uPix.y);"
    "gl_FragColor=vec4(0.25*(grade(texture2D(uTex0,vUV+uPix).rgb)+grade(texture2D(uTex0,vUV-uPix).rgb)"
    "+grade(texture2D(uTex0,vUV+e).rgb)+grade(texture2D(uTex0,vUV-e).rgb)),1.0);}",
    /* half: over-bright and the horizontal blur */
    HEAD_GLSL
    "uniform UVP vec2 uStep; uniform UVP float uOffset;"
    "UVP vec3 lit(UVP vec2 p){UVP vec3 x=clamp(4.0*(texture2D(uTex0,p).rgb-uOffset),0.0,1.0);"
    "x*=dot(x,vec3(150.0/255.0));return min(x*x,1.0);}"
    "void main(){UVP vec2 d=2.0*uStep; gl_FragColor=vec4(" KERNEL_GLSL("lit") ",1.0);}",
    /* half: vertical blur minus the reduced scene, added to the decayed history */
    HEAD_GLSL
    "uniform UVP sampler2D uScene,uHistory,uStreaks; uniform UVP vec2 uStep; uniform float uGainH; uniform vec3 uDecay,uAdd;\n"
    "#define T(p) texture2D(uTex0,p).rgb\n"
    "void main(){UVP vec2 d=2.0*uStep; vec3 b=" KERNEL_GLSL("T") ";"
    "b=max(b-(176.0/255.0)*texture2D(uScene,vUV).rgb,0.0);"
    "UVP vec3 h=floor(texture2D(uHistory,vUV).rgb*uDecay*255.0+0.5)/255.0;"
    /* Light streaks: the flare layer, a 2x2 mean here (black without it). uAdd
     * keeps the settled value the same at any frame rate. */
    "h+=uAdd*texture2D(uStreaks,vUV).rgb;"
    "gl_FragColor=vec4(h+uGainH*uAdd*b,1.0);}",
    /* scene size: grade + history, and the same with grade off */
    HEAD_GLSL GRADE_GLSL
    "uniform UVP sampler2D uHistory;"
    "void main(){gl_FragColor=vec4(grade(texture2D(uTex0,vUV).rgb)+texture2D(uHistory,vUV).rgb,1.0);}",
    HEAD_GLSL
    "uniform UVP sampler2D uHistory;"
    "void main(){gl_FragColor=vec4(texture2D(uTex0,vUV).rgb+texture2D(uHistory,vUV).rgb,1.0);}",
    /* grade alone: glow off, or the cheaper half pass */
    HEAD_GLSL GRADE_GLSL
    "void main(){gl_FragColor=vec4(grade(texture2D(uTex0,vUV).rgb),1.0);}",
    HEAD_GLSL
    "void main(){gl_FragColor=vec4(texture2D(uTex0,vUV).rgb,1.0);}"
};

static void free_textures(PostChain *p) {
    for (int i=0;i<2;i++) { if(p->full[i].id) rhi_texture_destroy(p->full[i]); if(p->history[i].id) rhi_texture_destroy(p->history[i]); p->full[i].id=p->history[i].id=0; }
    for (int i=0;i<3;i++) { if(p->half[i].id) rhi_texture_destroy(p->half[i]); p->half[i].id=0; }
    if(p->gain_map.id)rhi_texture_destroy(p->gain_map);
    if(p->ramp.id)rhi_texture_destroy(p->ramp);
    p->gain_map.id=p->ramp.id=0;
    if(p->no_streaks.id)rhi_texture_destroy(p->no_streaks);
    p->no_streaks.id=0;
    p->width=p->height=p->history_valid=p->history_index=0;
}
static int create_tex(RhiTexture *t, int w, int h, RhiSampler sampler) {
    RhiTextureDesc d={RHI_TEXTURE_2D,RHI_FORMAT_RGBA8,w,h,RHI_TEXTURE_SAMPLED|RHI_TEXTURE_COLOR_TARGET};
    *t=rhi_texture_create(&d);
    return t->id && rhi_texture_upload(*t,0,0,NULL,0)==RHI_OK && rhi_texture_set_sampler(*t,sampler)==RHI_OK;
}
static const unsigned char ramp_bytes[256]={0, 0, 1, 2, 3, 4, 4, 5, 6, 7, 8, 9, 9, 10, 11, 12, 13, 14, 14, 15, 16, 17, 18, 19, 19, 20, 21, 22, 23, 24, 25, 25, 26, 27, 28, 29, 30, 31, 31, 32, 33, 34, 35, 36, 37, 38, 38, 39, 40, 41, 42, 43, 44, 45, 45, 46, 47, 48, 49, 50, 51, 52, 53, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 74, 75, 76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 125, 126, 127, 128, 129, 130, 131, 132, 133, 134, 135, 136, 137, 138, 139, 140, 141, 142, 143, 144, 145, 146, 147, 148, 149, 150, 151, 153, 154, 155, 156, 157, 158, 159, 160, 161, 162, 163, 164, 165, 166, 167, 168, 170, 171, 172, 173, 174, 175, 176, 177, 178, 179, 180, 182, 183, 184, 185, 186, 187, 188, 189, 190, 191, 193, 194, 195, 196, 197, 198, 199, 200, 202, 203, 204, 205, 206, 207, 208, 210, 211, 212, 213, 214, 215, 216, 218, 219, 220, 221, 222, 223, 225, 226, 227, 228, 229, 230, 232, 233, 234, 235, 236, 238, 239, 240, 241, 242, 244, 245, 246, 247, 248, 250, 251, 252, 253, 255};
/* The separable 32x32 gain map: a bias curve around 0.4, byte truncated. */
static int upload_gain(PostChain *p, float gain) {
    unsigned char line[32], map[32*32*4];
    for(int i=0;i<32;i++) {
        float x=i/31.0f, s=(1.0f-x/0.4f)*(1.0f/gain-2.0f);
        float y=x<=0?0:x>=1?1:x<0.4f?x/(1.0f+s):(x-s)/(1.0f-s);
        line[i]=(unsigned char)(255.0f*fminf(fmaxf(y,0.0f),1.0f));
    }
    for(int y=0;y<32;y++)for(int x=0;x<32;x++) {
        unsigned char *v=map+4*(y*32+x);
        v[0]=line[y];v[1]=line[x];v[2]=line[y];v[3]=line[x];
    }
    if(rhi_texture_upload(p->gain_map,0,0,map,sizeof map)!=RHI_OK)return 0;
    p->gain_built=gain;return 1;
}
static int create_lookups(PostChain *p, RhiSampler sampler) {
    unsigned char ramp[256*4];
    RhiTextureDesc d={RHI_TEXTURE_2D,RHI_FORMAT_RGBA8,32,32,RHI_TEXTURE_SAMPLED};
    for(int i=0;i<256;i++) { ramp[4*i]=ramp[4*i+1]=ramp[4*i+3]=(unsigned char)i; ramp[4*i+2]=ramp_bytes[i]; }
    p->gain_map=rhi_texture_create(&d);
    if(!p->gain_map.id || !upload_gain(p,0.2552f) ||
       rhi_texture_set_sampler(p->gain_map,sampler)!=RHI_OK)return 0;
    d.width=1;d.height=256;p->ramp=rhi_texture_create(&d);
    return p->ramp.id && rhi_texture_upload(p->ramp,0,0,ramp,sizeof ramp)==RHI_OK &&
           rhi_texture_set_sampler(p->ramp,sampler)==RHI_OK;
}
static const char vs_gl[]="#version 120\nattribute vec2 aPosition;attribute vec2 aUV;varying vec2 vUV;void main(){vUV=aUV;gl_Position=vec4(aPosition,0.0,1.0);}";
static const char vs_es[]="attribute vec2 aPosition;attribute vec2 aUV;varying highp vec2 vUV;void main(){vUV=aUV;gl_Position=vec4(aPosition,0.0,1.0);}";

static int create_program(RhiShader *shader, RhiPipeline *pipeline, const char *body,
                          const RhiParamLayout *const *params, const char *label, RhiBackend backend) {
    static const char *const names[]={"aPosition","aUV"};
    char fs[4096];
    if(!shader->id) {
        RhiShaderDesc sd={0};
        int n=snprintf(fs,sizeof fs,"%s%s",backend==RHI_BACKEND_GLES2?
                 "precision mediump float;\n#ifdef GL_FRAGMENT_PRECISION_HIGH\n#define UVP highp\n"
                 "#else\n#define UVP mediump\n#endif\n":"#version 120\n#define UVP\n",body);
        if(n<0 || n>=(int)sizeof fs)return 0;
        sd.vertex_source=backend==RHI_BACKEND_GLES2?vs_es:vs_gl; sd.fragment_source=fs;
        sd.attribute_names=names;sd.attribute_count=2;sd.label=label;sd.param_blocks=params;sd.param_block_count=1;
        *shader=rhi_shader_create(&sd); if(!shader->id)return 0;
    }
    if(!pipeline->id) {
        RhiPipelineDesc pd;
        rhi_pipeline_desc_init(&pd);pd.shader=*shader;pd.vertex.attrib_count=2;
        pd.vertex.attribs[0].location=0;pd.vertex.attribs[0].format=RHI_VERTEX_FLOAT2;
        pd.vertex.attribs[1].location=1;pd.vertex.attribs[1].offset=2*sizeof(float);pd.vertex.attribs[1].format=RHI_VERTEX_FLOAT2;
        pd.vertex.stride[0]=4*sizeof(float);pd.depth_test=pd.depth_write=pd.blend=pd.stencil_test=0;
        pd.cull=RHI_CULL_NONE;pd.color_write=15;*pipeline=rhi_pipeline_create(&pd);
    }
    return pipeline->id!=0;
}
int post_chain_prepare(PostChain *p, int w, int h, RhiBackend backend) {
    if (!p || w<2 || h<2) return 0;
    if(!p->shader.id && !p->merged_shader[0].id) {
        const char *old=getenv("OPENUG2_OLD_POST_CHAIN");
        p->old_chain=backend==RHI_BACKEND_VULKAN || (old && *old && strcmp(old,"0"));
    }
    if(p->old_chain) {
        if(!create_program(&p->shader,&p->pipeline,fragment,blocks,"world post chain",backend))return 0;
    } else for(int i=0;i<POST_PROGRAMS;i++)
        if(!create_program(&p->merged_shader[i],&p->merged_pipeline[i],merged_source[i],
                           merged_blocks,"merged post chain",backend))return 0;
    if(p->width==w && p->height==h && p->full[0].id)return 1;
    free_textures(p);
    RhiSampler s=rhi_sampler_create(&(RhiSamplerDesc){RHI_FILTER_LINEAR,RHI_FILTER_LINEAR,RHI_MIP_NONE,RHI_WRAP_CLAMP,RHI_WRAP_CLAMP,1.f});
    if(!s.id) return 0;
    if(!create_lookups(p,s))goto failed;
    if(p->old_chain) {
        for(int i=0;i<2;i++) if(!create_tex(&p->full[i],w,h,s) || !create_tex(&p->history[i],w,h,s))goto failed;
        for(int i=0;i<3;i++) if(!create_tex(&p->half[i],w/2,h/2,s))goto failed;
    } else {
        static const unsigned char black[4]={0,0,0,0};
        if(!create_tex(&p->full[0],w,h,s) || !create_tex(&p->no_streaks,1,1,s) ||
           rhi_texture_upload(p->no_streaks,0,0,black,sizeof black)!=RHI_OK)goto failed;
        for(int i=0;i<2;i++) if(!create_tex(&p->half[i],w/2,h/2,s) || !create_tex(&p->history[i],w/2,h/2,s))goto failed;
    }
    p->width=w;p->height=h;return 1;
failed:
    free_textures(p);return 0;
}
static int pass(PostChain *p,RhiTexture dst,RhiTexture src,RhiTexture other,float mode,float dx,float dy,RhiBuffer vertices) {
    RhiPassDesc d={.color={dst,0},.color_load=RHI_LOAD_DISCARD}; PostParams *q=rhi_shader_params(p->shader,0);
    if(!q || rhi_cmd_begin_pass(&d)!=RHI_OK)return 0;
    q->mode=mode;q->delta[0]=dx;q->delta[1]=dy;q->other=1;q->history_valid=p->history_valid;
    rhi_cmd_bind_pipeline(p->pipeline);rhi_cmd_bind_vertex_buffer(0,vertices,0);
    rhi_cmd_bind_texture(0,src);rhi_cmd_bind_texture(1,other);rhi_cmd_draw(3,0);
    rhi_cmd_end_pass();return 1;
}
/* One merged program into dst, or into the current target when dst is {0}. */
static int draw_merged(PostChain *p,int program,RhiTexture dst,const RhiTexture *tex,int count,
                       const MergedParams *values,RhiBuffer vertices) {
    MergedParams *q=rhi_shader_params(p->merged_shader[program],0);
    if(!q)return 0;
    if(dst.id) {
        RhiPassDesc d={.color={dst,0},.color_load=RHI_LOAD_DISCARD};
        if(rhi_cmd_begin_pass(&d)!=RHI_OK)return 0;
    }
    *q=*values;
    q->gain_unit=1;q->ramp_unit=2;q->scene_unit=1;q->streaks_unit=3;
    q->history_unit=program==POST_HIST?2:program==POST_GRADE_GLOW?3:1;
    rhi_cmd_bind_pipeline(p->merged_pipeline[program]);rhi_cmd_bind_vertex_buffer(0,vertices,0);
    for(int i=0;i<count;i++)rhi_cmd_bind_texture((uint32_t)i,tex[i]);
    rhi_cmd_draw(3,0);
    if(dst.id)rhi_cmd_end_pass();
    return 1;
}
static int merged_draw(PostChain *p,RhiTexture source,RhiBuffer vertices,int dw,int dh,const PostInputs *in) {
    RhiStateSnapshot state; MergedParams m={0};
    const RhiTexture none={0};
    memcpy(m.tint,in->tint,sizeof m.tint);
    m.pix[0]=0.5f/p->width;m.pix[1]=0.5f/p->height;
    m.offset=in->bright_offset;m.gain_h=in->bright_gain;
    rhi_cmd_save_state(&state);
    if(in->glow) {
        const RhiTexture graded[3]={source,p->gain_map,p->ramp};
        int reduce=!in->grade?POST_COPY:in->half_mean?POST_GRADE:POST_HALF;
        if(!draw_merged(p,reduce,p->half[0],graded,in->grade?3:1,&m,vertices))goto fail;
        m.step[0]=1.f/(p->width/2);m.step[1]=0;
        if(!draw_merged(p,POST_BRIGHT,p->half[1],&p->half[0],1,&m,vertices))goto fail;
        int n=1-p->history_index;
        const RhiTexture inputs[4]={p->half[1],p->half[0],p->history[p->history_index],
                                    in->streaks.id?in->streaks:p->no_streaks};
        m.step[0]=0;m.step[1]=1.f/(p->height/2);
        /* History *= (120,90,170)/255 per 60 Hz frame (retail: per frame). */
        float frames=in->frames<0?0.f:in->frames>0?in->frames:1.f;
        for(int i=0;i<3;i++) {
            static const float kept[3]={120.f/255.f,90.f/255.f,170.f/255.f};
            float d=powf(kept[i],frames);
            m.decay[i]=p->history_valid?d:0.f;
            m.add[i]=p->history_valid?(1.f-d)/(1.f-kept[i]):1.f;
        }
        if(!draw_merged(p,POST_HIST,p->history[n],inputs,4,&m,vertices))goto fail;
        p->history_index=n;p->history_valid=1;
    } else p->history_valid=0;
    {
        int program=in->glow?(in->grade?POST_GRADE_GLOW:POST_PLAIN_GLOW):(in->grade?POST_GRADE:POST_COPY);
        RhiTexture inputs[4]={source,p->gain_map,p->ramp,none};
        int count=program==POST_GRADE_GLOW?4:program==POST_GRADE?3:1;
        if(program==POST_GRADE_GLOW)inputs[3]=p->history[p->history_index];
        if(program==POST_PLAIN_GLOW) { inputs[1]=p->history[p->history_index];count=2; }
        /* Grade and glow are clamped at scene size; upscaling them afterwards
         * would differ at bright edges. */
        int direct=program==POST_COPY || (dw==p->width && dh==p->height);
        if(!direct && !draw_merged(p,program,p->full[0],inputs,count,&m,vertices))goto fail;
        rhi_gpu_mark(RHI_GPU_GLOW);
        rhi_cmd_restore_state(&state);rhi_cmd_set_viewport(in->view_x,in->view_y,dw,dh);
        if(!(direct?draw_merged(p,program,none,inputs,count,&m,vertices)
                   :draw_merged(p,POST_COPY,none,&p->full[0],1,&m,vertices)))goto fail;
    }
    rhi_cmd_restore_state(&state);
    return 1;
fail:
    rhi_cmd_restore_state(&state);return 0;
}
int post_chain_draw(PostChain *p,RhiTexture source,RhiBuffer vertices,int dw,int dh,const PostInputs *in) {
    RhiStateSnapshot state; PostParams *q; int n;
    RhiTexture out;
    if(!p || !in || !p->full[0].id || !source.id || !vertices.id)return 0;
    if(in->grade && in->gain!=p->gain_built && !upload_gain(p,in->gain))return 0;
    if(!p->old_chain)return merged_draw(p,source,vertices,dw,dh,in);
    q=rhi_shader_params(p->shader,0);if(!q)return 0;
    memcpy(q->tint,in->tint,4*sizeof(float));q->gain=in->gain;q->other=1;
    rhi_cmd_save_state(&state);
#define PASS(d,s,o,m,x,y) do { if(!pass(p,d,s,o,m,x,y,vertices))goto fail; } while(0)
    if(in->grade) {
        /* Gain map, saturation/tint and ramp are separate RGBA8 writes. */
        PASS(p->full[0],source,p->gain_map,0,0,0);
        PASS(p->full[1],p->full[0],source,1,0,0);
        PASS(p->full[0],p->full[1],p->ramp,2,0,0);
    } else PASS(p->full[0],source,source,10,0,0);
    out=p->full[0];
    if(in->glow) {
        /* Overbright, two blur pairs, then reverse-subtract the reduced scene. */
        PASS(p->half[2],p->full[0],source,10,0,0);
        PASS(p->half[0],p->half[2],source,5,in->bright_offset,0);
        for(int i=0;i<2;i++) { PASS(p->half[1],p->half[0],source,4,1.f/(p->width/2),0); PASS(p->half[0],p->half[1],source,4,0,1.f/(p->height/2)); }
        PASS(p->half[1],p->half[0],p->half[2],6,0,0);
        /* The separately submitted retail flare primitives are not yet present
         * in this history texture; retain and decay the bloom contribution. */
        n=1-p->history_index;
        PASS(p->history[n],p->history[p->history_index],source,7,0,0);
        PASS(p->history[p->history_index],p->half[1],p->history[n],8,in->bright_gain,0);
        p->history_valid=1;
        PASS(p->full[1],p->full[0],p->history[p->history_index],9,0,0);
        out=p->full[1];
    } else p->history_valid=0;
    rhi_cmd_restore_state(&state);rhi_cmd_set_viewport(in->view_x,in->view_y,dw,dh);
    q->mode=10;q->other=1;rhi_cmd_bind_pipeline(p->pipeline);rhi_cmd_bind_vertex_buffer(0,vertices,0);
    rhi_cmd_bind_texture(0,out);rhi_cmd_bind_texture(1,p->history[p->history_index]);rhi_cmd_draw(3,0);
    rhi_cmd_restore_state(&state);
#undef PASS
    return 1;
fail:
    rhi_cmd_restore_state(&state);return 0;
}
void post_chain_destroy(PostChain *p) {
    if(!p)return;
    free_textures(p);
    if(p->shader.id)rhi_shader_destroy(p->shader);
    for(int i=0;i<POST_PROGRAMS;i++) if(p->merged_shader[i].id)rhi_shader_destroy(p->merged_shader[i]);
    memset(p,0,sizeof(*p));
}

typedef struct DepthOfFieldParams {
    float step[2], projection[2], focus[2], mode;
    int blur, depth;
} DepthOfFieldParams;

static const RhiParamField dof_fields[] = {
    {"uStep", RHI_PARAM_VEC2, offsetof(DepthOfFieldParams, step), 1},
    {"uProjection", RHI_PARAM_VEC2, offsetof(DepthOfFieldParams, projection), 1},
    {"uFocus", RHI_PARAM_VEC2, offsetof(DepthOfFieldParams, focus), 1},
    {"uMode", RHI_PARAM_FLOAT, offsetof(DepthOfFieldParams, mode), 1},
    {"uBlur", RHI_PARAM_INT, offsetof(DepthOfFieldParams, blur), 1},
    {"uDepth", RHI_PARAM_INT, offsetof(DepthOfFieldParams, depth), 1}
};
static const RhiParamLayout dof_layout = {
    dof_fields, 6, sizeof(DepthOfFieldParams), "depth of field"
};
static const RhiParamLayout *const dof_blocks[] = {&dof_layout};

static const char dof_fragment[] =
    "#ifdef GL_ES\nprecision highp float;\n#endif\n"
    "uniform sampler2D uTex0,uBlur; uniform UVP sampler2D uDepth; varying UVP vec2 vUV;"
    "uniform vec2 uStep,uProjection,uFocus; uniform float uMode;"
    "void main(){"
    "if(uMode<0.5){vec2 d=uStep;gl_FragColor=0.25*("
    "texture2D(uTex0,vUV+d)+texture2D(uTex0,vUV-d)+"
    "texture2D(uTex0,vUV+vec2(d.x,-d.y))+texture2D(uTex0,vUV+vec2(-d.x,d.y)));}"
    "else if(uMode<1.5){vec2 d=uStep;gl_FragColor="
    "(texture2D(uTex0,vUV+d)+texture2D(uTex0,vUV-d))/3.0+"
    "(texture2D(uTex0,vUV+3.0*d)+texture2D(uTex0,vUV-3.0*d))/6.0;}"
    "else{vec4 sharp=texture2D(uTex0,vUV);vec3 blurred=texture2D(uBlur,vUV).rgb;"
    "float depth=texture2D(uDepth,vUV).r;"
    "float z=uProjection.y/(2.0*depth-1.0+uProjection.x);"
    "z=clamp(z,0.0,1024.0);"
    "float scale=0.05/uFocus.y;"
    "float weight=clamp((z-uFocus.x-0.5*uFocus.y)*scale,0.0,0.8)+"
    "clamp((uFocus.x-0.5*uFocus.y-z)*scale,0.0,0.8);"
    "gl_FragColor=vec4(mix(sharp.rgb,blurred,weight),sharp.a);}}";

static void dof_free_textures(DepthOfField *dof) {
    if (dof->scene.id) rhi_texture_destroy(dof->scene);
    if (dof->depth.id) rhi_texture_destroy(dof->depth);
    for (int i = 0; i < 2; i++) {
        if (dof->half[i].id) rhi_texture_destroy(dof->half[i]);
        dof->half[i].id = 0;
    }
    dof->scene.id = dof->depth.id = 0;
    dof->width = dof->height = 0;
}

static int dof_prepare(DepthOfField *dof, int width, int height) {
    static const float triangle[] = {-1,-1,0,0, 3,-1,2,0, -1,3,0,2};
    RhiSamplerDesc linear = {RHI_FILTER_LINEAR, RHI_FILTER_LINEAR, RHI_MIP_NONE,
                             RHI_WRAP_CLAMP, RHI_WRAP_CLAMP, 1.f};
    RhiSamplerDesc nearest = {RHI_FILTER_NEAREST, RHI_FILTER_NEAREST, RHI_MIP_NONE,
                              RHI_WRAP_CLAMP, RHI_WRAP_CLAMP, 1.f};
    RhiBufferDesc vertices = {0};
    RhiTextureDesc copy = {RHI_TEXTURE_2D, RHI_FORMAT_RGBA8, width, height,
                           RHI_TEXTURE_SAMPLED | RHI_TEXTURE_COPY_DST};
    RhiSampler sampler;
    const RhiBackend backend = rhi_caps()->backend;
    if (dof->failed_width == width && dof->failed_height == height) return 0;
    if (dof->width == width && dof->height == height && dof->half[1].id) return 1;
    dof_free_textures(dof);
    if (!create_program(&dof->shader, &dof->pipeline, dof_fragment, dof_blocks,
                        "depth of field", backend)) goto failed;
    vertices.usage = RHI_BUFFER_VERTEX;
    vertices.update = RHI_UPDATE_STATIC;
    vertices.size = sizeof triangle;
    vertices.data = triangle;
    if (!dof->vertices.id) dof->vertices = rhi_buffer_create(&vertices);
    sampler = rhi_sampler_create(&linear);
    if (!dof->vertices.id || !sampler.id) goto failed;
    dof->scene = rhi_texture_create(&copy);
    if (!dof->scene.id || rhi_texture_set_sampler(dof->scene, sampler) != RHI_OK) goto failed;
    if (backend == RHI_BACKEND_GL) {
        RhiSampler depth_sampler = rhi_sampler_create(&nearest);
        copy.format = RHI_FORMAT_DEPTH;
        dof->depth = rhi_texture_create(&copy);
        if (!dof->depth.id || !depth_sampler.id ||
            rhi_texture_set_sampler(dof->depth, depth_sampler) != RHI_OK) goto failed;
    }
    for (int i = 0; i < 2; i++)
        if (!create_tex(&dof->half[i], width / 2, height / 2, sampler)) goto failed;
    dof->width = width;
    dof->height = height;
    dof->failed_width = dof->failed_height = 0;
    return 1;
failed:
    dof_free_textures(dof);
    dof->failed_width = width;
    dof->failed_height = height;
    return 0;
}

static int dof_pass(DepthOfField *dof, RhiTexture target, RhiTexture source,
                    float mode, float dx, float dy) {
    RhiPassDesc pass_desc = {.color = {target, 0}, .color_load = RHI_LOAD_DISCARD};
    DepthOfFieldParams *params = rhi_shader_params(dof->shader, 0);
    if (!params || rhi_cmd_begin_pass(&pass_desc) != RHI_OK) return 0;
    params->mode = mode;
    params->step[0] = dx;
    params->step[1] = dy;
    rhi_cmd_bind_pipeline(dof->pipeline);
    rhi_cmd_bind_vertex_buffer(0, dof->vertices, 0);
    rhi_cmd_bind_texture(0, source);
    rhi_cmd_draw(3, 0);
    rhi_cmd_end_pass();
    return 1;
}

int depth_of_field_draw(DepthOfField *dof, int x, int y, int width, int height,
                        float center, float extent, const float projection[16]) {
    RhiStateSnapshot state;
    DepthOfFieldParams *params;
    int ok = 0, color_only_pass = 0;
    const RhiBackend backend = rhi_caps()->backend;
    RhiTexture depth = {0}, source = {0};
    if (!dof || !projection || extent == 0.f ||
        !isfinite(center) || !isfinite(extent) || !isfinite(projection[10]) ||
        !isfinite(projection[14]) || x < 0 || y < 0 || width < 2 || height < 2 ||
        (backend != RHI_BACKEND_GL && backend != RHI_BACKEND_GLES2)) return 0;
#ifdef N2_GLES
    if (x != 0 || y != 0) return 0;
    depth = rhi_gl_scene_depth_read(width, height);
    if (!depth.id) return 0;
    color_only_pass = rhi_caps()->samples == 1;
    if (!color_only_pass) source = rhi_scene_target_color(rhi_scene_target_selected());
#endif
    rhi_cmd_save_state(&state);
    if (!dof_prepare(dof, width, height)) {
        rhi_cmd_restore_state(&state);
        return 0;
    }
    if (center <= 0.f) center = 0.f;
    if (extent < 0.f) extent = 8.f;
    if ((!source.id && rhi_cmd_copy_main_to_texture(dof->scene, x, y, width, height) != RHI_OK) ||
        (backend == RHI_BACKEND_GL &&
         rhi_cmd_copy_main_to_texture(dof->depth, x, y, width, height) != RHI_OK)) {
        dof->failed_width = width;
        dof->failed_height = height;
        goto done;
    }
    if (!source.id) source = dof->scene;
    if (!dof_pass(dof, dof->half[0], source, 0.f, 0.5f / width, 0.5f / height))
        goto done;
    for (int i = 0; i < 2; i++) {
        if (!dof_pass(dof, dof->half[1], dof->half[0], 1.f, 1.f / (width / 2), 0.f) ||
            !dof_pass(dof, dof->half[0], dof->half[1], 1.f, 0.f, 1.f / (height / 2)))
            goto done;
    }
    params = rhi_shader_params(dof->shader, 0);
    if (!params) goto done;
    rhi_cmd_restore_state(&state);
    if (color_only_pass) {
        /* Sample scene depth while writing scene colour through a separate FBO.
         * The original depth/stencil attachment stays intact for flare replay. */
        RhiPassDesc pass = {.color = {rhi_scene_target_color(rhi_scene_target_selected()), 0},
                            .color_load = RHI_LOAD_DISCARD};
        if (rhi_cmd_begin_pass(&pass) != RHI_OK) goto done;
    }
    rhi_cmd_set_viewport(x, y, width, height);
    params->mode = 2.f;
    params->projection[0] = projection[10];
    params->projection[1] = projection[14];
    params->focus[0] = center;
    params->focus[1] = extent;
    params->blur = 1;
    params->depth = 2;
    rhi_cmd_bind_pipeline(dof->pipeline);
    rhi_cmd_bind_vertex_buffer(0, dof->vertices, 0);
    rhi_cmd_bind_texture(0, source);
    rhi_cmd_bind_texture(1, dof->half[0]);
    rhi_cmd_bind_texture(2, depth.id ? depth : dof->depth);
    rhi_cmd_draw(3, 0);
    if (color_only_pass) rhi_cmd_end_pass();
    ok = 1;
done:
    rhi_cmd_restore_state(&state);
    return ok;
}

void depth_of_field_destroy(DepthOfField *dof) {
    if (!dof) return;
    dof_free_textures(dof);
    if (dof->vertices.id) rhi_buffer_destroy(dof->vertices);
    if (dof->shader.id) rhi_shader_destroy(dof->shader);
    memset(dof, 0, sizeof(*dof));
}

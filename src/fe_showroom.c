#include "fe_showroom.h"
#include "fe_showroom_car.h"
#include "fe_showroom_env.h"
#include "wheel_spinner.h"
#include "car_lighting.h"
#include "lamp_flare_math.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

struct FeShowroom {
    N2Scene scene;
    GpuMesh *gpu;
    RhiTexture *textures;
    unsigned char *mode;     /* n2_tex_mode; an opaque texture's alpha is a mask */
    RhiTexture environment, window, lamp_flare[3];
    RhiTexture neon_blur, neon_floor;
    uint32_t neon_floor_key;
    float neon_time;
    float car_height;   /* body origin of the car last drawn */
    FeShowroomHydraulics hydraulics;
    RhiBuffer neon_strip_uv, neon_cap_uv;
    RProg program;
    RProg glow_program;
    RhiPipeline pipeline, additive, contact, reflecting, glass, lamp_cover;
    RhiPipeline glow_filter, glow_composite, glow_decay;
    GpuMesh contact_quad;
    float disc_center[3];
    int started;
    int is_lot, car_effects, shared, showroom;
    ClData light;               /* retail light sets + light materials (car_lighting.h) */
    const ClLightSet *light_set;/* Platform light set or retail fallback */
};

struct FeShowroomPrepared {
    FeShowroom *room;
    N2Tex *textures;
    unsigned char *decoded;
    N2Tex effects[5];
    unsigned char effect_decoded[5];
    unsigned char *environment;
    int environment_side;
    int finish_stage, finish_index;
};

static void prepared_tex_free(N2Tex *tex) {
    free(tex->rgb); free(tex->alpha); free(tex->dxt);
}

void fe_showroom_prepared_free(FeShowroomPrepared *p) {
    if(!p)return;
    if(p->textures && p->room)
        for(int i=0;i<p->room->scene.count;i++)prepared_tex_free(&p->textures[i]);
    for(int i=0;i<5;i++)prepared_tex_free(&p->effects[i]);
    free(p->textures);free(p->decoded);free(p->environment);
    if(p->room) {
        cl_free(&p->room->light);n2_free_scene(&p->room->scene);
        free(p->room->textures);free(p->room->mode);free(p->room);
    }
    free(p);
}

/* FE flare types 0 and 1 at 0x7f3cc8 select the records at 0x7f3a30,
 * 0x7f3a5c and 0x7f3a88. Texture indices resolve through 0x7f39cc. */
static const struct {
    uint32_t texture;
    float size_min, size_max;
    float rgb[3], alpha, facing_power, eye_offset, depth_min, depth_max;
} lamp_flare[] = {
    {0x8868656fu, 0, 64, {100,120,170}, 80, 2.8f, .8f, .01f, .048f},
    {0x88d8e8a2u, 28, 28, {100,120,140}, 20, 3.0f, .8f, .01f, .015f},
    {0x3394fe62u, 20, 30, {128,25,25}, 120, .45f, .2f, .01f, .03f},
};

static const unsigned char room_vs[] =
    "attribute vec3 aPos;attribute vec2 aUV;attribute vec3 aNor;attribute vec4 aColor;"
    "uniform mat4 uMVP;uniform mat4 uModel;varying vec2 vUV;varying vec4 vColor;varying vec3 vNormal;varying vec3 vPos;"
    /* Retail car vertex lighting (CAR-FX.md): per-vertex, object space, as the retail vs_1_1 does. */
    "uniform vec4 uCarSH[10];uniform vec4 uCarMat[7];uniform vec4 uCarEye;uniform vec4 uCarView[3];uniform float uCarModel;"
    "varying vec4 vCarD0;varying vec4 vCarD1;varying vec3 vCarEnv;"
    "vec4 carSH(vec3 n){return uCarSH[0]+uCarSH[1]*n.x*n.x+uCarSH[2]*n.y*n.y+uCarSH[3]*n.z*n.z+uCarSH[4]*n.x*n.y"
    "+uCarSH[5]*n.x*n.z+uCarSH[6]*n.y*n.z+uCarSH[7]*n.x+uCarSH[8]*n.y+uCarSH[9]*n.z;}"
    "void main(){vUV=aUV;vColor=aColor;vNormal=mat3(uModel)*aNor;vPos=(uModel*vec4(aPos,1.0)).xyz;gl_Position=uMVP*vec4(aPos,1.0);"
    "vCarD0=vec4(0.0);vCarD1=vec4(0.0);vCarEnv=vec3(0.0,0.0,1.0);"
    "if(uCarModel>0.5){vec3 n=aNor;vec3 v=normalize(uCarEye.xyz-aPos);float f=max(dot(v,n),0.01);"
    "vCarD0=vec4(carSH(n).rgb,1.0)*(uCarMat[0]+uCarMat[1]*f)*0.5;"
    "vec3 r=2.0*f*n-v;vec4 s=carSH(r);float sp=uCarMat[6].x;"
    "vCarD1.rgb=s.rgb*pow(clamp(s.w,0.0,1.0),sp)*(uCarMat[2].rgb+uCarMat[3].rgb*pow(f,sp))*0.5;"
    "vCarD1.a=pow(f,uCarMat[6].y);"
    "vCarEnv=vec3(dot(uCarView[0].xyz,r),dot(uCarView[1].xyz,r),dot(uCarView[2].xyz,r));vCarD0=clamp(vCarD0,0.0,1.0);vCarD1=clamp(vCarD1,0.0,1.0);}}";
static const unsigned char room_fs[] =
    "uniform sampler2D uTex;uniform vec3 uColor;uniform float uUseTex;uniform float uVColor;uniform float uAlphaTest;uniform float uPaintMask;uniform float uDecal;uniform float uSpec;uniform float uTextureAlpha;uniform float uSoft;uniform float uAlpha;uniform float uVista;uniform float uEnv;uniform float uEnvReady;uniform samplerCube uEnvCube;uniform float uFresnel;uniform vec3 uEmissive;uniform vec3 uCamPos;"
    "varying vec2 vUV;varying vec4 vColor;varying vec3 vNormal;varying vec3 vPos;"
    "uniform vec4 uCarMat[7];uniform float uCarModel;varying vec4 vCarD0;varying vec4 vCarD1;varying vec3 vCarEnv;"
    "void main(){if(uSoft>1.5){vec4 t=texture2D(uTex,vUV);gl_FragColor=vec4(t.rgb*uColor,t.a*uAlpha);return;}"
    "if(uCarModel>0.5){"
    /* IDI_CAR_FX PS at 0x3448 has mul_x2 on the cube, diffuse and highlight products. */
    "vec4 t=uUseTex>0.5?texture2D(uTex,vUV):vec4(1.0);if(uAlphaTest>0.5&&t.a<0.2)discard;"
    "vec3 base=uDecal>0.5?mix(uColor,t.rgb,t.a):t.rgb*uColor;float ta=(uDecal>0.5||uUseTex<0.5)?uAlpha:t.a;"
    "vec4 d=2.0*vec4(base,ta)*vCarD0;"
    "vec3 env=uEnvReady>0.5?textureCube(uEnvCube,vCarEnv).rgb:vec3(0.0);"
    "vec3 highlight=2.0*env*(uCarMat[4].rgb+uCarMat[5].rgb*vCarD1.a)+vCarD1.rgb;"
    "vec3 rgb=2.0*highlight*d.a+d.rgb;"
    "gl_FragColor=vec4(rgb,uTextureAlpha>0.5?d.a:1.0);return;}"
    "if(uSoft>0.5){float d=length((vUV-vec2(0.5))*2.0);"
    "gl_FragColor=vec4(0.0,0.0,0.0,uAlpha*(1.0-smoothstep(0.15,1.0,d)));return;}"
    "vec4 t=uUseTex>0.5?texture2D(uTex,vUV):vec4(1.0);"
    "if(uAlphaTest>0.5&&t.a<0.2)discard;vec3 n=normalize(vNormal);"
    "float diffuse=0.25+0.75*abs(dot(n,normalize(vec3(-0.4,-0.5,1.0))));"
    "vec3 light=uVColor>0.5?(uVColor>1.5?vColor.rgb:max(vColor.rgb*2.0,vec3(0.25))):vec3(diffuse);"
    "vec3 base=uDecal>0.5?mix(uColor,t.rgb,t.a):"
    "(uVista>0.5&&uUseTex>0.5?t.rgb:t.rgb*uColor);"
    "vec3 halfdir=normalize(normalize(vec3(-0.4,-0.5,1.0))+normalize(uCamPos-vPos));"
    "float shine=pow(max(dot(n,halfdir),0.0),48.0)*uSpec;"
    "float paintMask=uPaintMask>0.5?t.a:1.0;"
    "vec3 lit=base*light+vec3(shine*paintMask);"
    "if(uEnvReady>0.5&&uEnv>0.0){vec3 v=normalize(uCamPos-vPos);"
    "vec3 r=reflect(-v,n);vec3 env=textureCube(uEnvCube,vec3(r.x,-r.y,r.z)).rgb;"
    "float fres=0.4+0.6*pow(1.0-abs(dot(n,v)),3.0);"
    "lit=mix(lit,env,clamp(uEnv*fres*paintMask,0.0,0.9));}"
    "lit+=uEmissive*(0.55+0.45*abs(dot(n,normalize(uCamPos-vPos))));"
    "float a=uFresnel>0.5?uAlpha:(uTextureAlpha>0.5?(uVColor>1.5?t.a*vColor.a:t.a):1.0);"
    "gl_FragColor=vec4(lit,a);}";

static const unsigned char glow_vs[] =
    "attribute vec3 aPos;varying vec2 uv;"
    "void main(){uv=aPos.xy;gl_Position=vec4(uv*2.0-1.0,0.0,1.0);}";

/* IDI_OVERBRIGHT_FX and IDI_FILTER_FX. uSoft selects the filter and uColor.xy
 * supplies the UV delta for one source texel along the blur axis. */
static const unsigned char glow_fs[] =
    "uniform sampler2D uTex;uniform sampler2D uReflectionColor;"
    "uniform vec3 uColor;uniform float uSoft;varying vec2 uv;"
    /* IDI_SCREENFILTER_FX applies gain, saturation tint, then cool tint
       before the FE glow extraction. The intermediate targets are RGBA8. */
    "vec4 gainCurve(vec4 x){"
    "vec4 s=(1.0-x/0.4)*(1.0/0.247999966-2.0);"
    "vec4 upper=step(0.4,x);return mix(x,x-s,upper)/mix(1.0+s,1.0-s,upper);}"
    "vec4 gainLookup(vec4 c){"
    "vec4 x=clamp(32.0*c-0.5,0.0,31.0);vec4 lo=floor(x);"
    "return mix(floor(255.0*gainCurve(lo/31.0)),"
    "floor(255.0*gainCurve(min(lo+1.0,31.0)/31.0)),x-lo)/255.0;}"
    "vec3 screenFilter(vec3 c){"
    "vec4 g=gainLookup(vec4(c,dot(c,vec3(0.3,0.59,0.11))));"
    "float blend=g.a;"
    "float a=floor(255.0*blend*(g.r+1.0-blend)+0.5)/255.0;"
    "c=floor(255.0*mix(g.rgb,c,blend)+0.5)/255.0;"
    "c=min(c+vec3(0.105)*(0.4*clamp(1.0-max(c.r,c.g)+c.b,0.0,1.0)),1.0);"
    "c=floor(255.0*c+0.5)/255.0;"
    "c.b=c.b/(1.0+(1.0-c.b)*(1.0/0.45-2.0));"
    "return 0.8*c+vec3(0.2*a);}"
    "void main(){"
    /* Streak history blend factor at 0x5cbb57 (D3D ARGB 0xff785aaa). */
    "if(uSoft==5.0){gl_FragColor=vec4(vec3(120.0,90.0,170.0)/255.0,1.0);return;}"
    "vec3 c=texture2D(uTex,uv).rgb;"
    "if(uSoft==6.0)c=screenFilter(c);"
    /* IDI_OVERBRIGHT_FX uses mad_x4_sat at 0xe34 before the greyscale dot. */
    "if(uSoft==1.0){c=clamp(4.0*(c-vec3(129.0/510.0)),0.0,1.0);"
    "c*=dot(c,vec3(150.0/255.0));c*=c;}"
    "if(uSoft==2.0){vec2 d=uColor.xy;"
    "c=(texture2D(uTex,uv-d).rgb+texture2D(uTex,uv+d).rgb)/3.0"
    "+(texture2D(uTex,uv-3.0*d).rgb+texture2D(uTex,uv+3.0*d).rgb)/6.0;}"
    "if(uSoft==3.0){vec3 scene=texture2D(uReflectionColor,uv).rgb;"
    "c=max(c-(160.0/255.0)*scene,0.0);}"
    "if(uSoft==4.0)c*=80.0/255.0;"
    "gl_FragColor=vec4(c,1.0);}";

/* At most the Showroom and one shop room are loaded, and only one of them
 * draws in a frame: they share programs, pipelines and the full-window glow
 * targets. */
static struct {
    int users;
    RProg program, glow_program;
    RhiPipeline pipeline, additive, contact, reflecting, glass, lamp_cover, glow_filter, glow_composite, glow_decay;
    RhiTexture glow_source, glow_graded, glow_half[3], glow_streak;
    int glow_width, glow_height, glow_streak_valid;
    const void *glow_owner;
} room_shared;

static void free_glow_textures(void) {
    if(room_shared.glow_source.id)rhi_texture_destroy(room_shared.glow_source);
    room_shared.glow_source=(RhiTexture){0};
    if(room_shared.glow_graded.id)rhi_texture_destroy(room_shared.glow_graded);
    room_shared.glow_graded=(RhiTexture){0};
    if(room_shared.glow_streak.id)rhi_texture_destroy(room_shared.glow_streak);
    room_shared.glow_streak=(RhiTexture){0};
    room_shared.glow_streak_valid=0;
    for(int i=0;i<3;i++){
        if(room_shared.glow_half[i].id)rhi_texture_destroy(room_shared.glow_half[i]);
        room_shared.glow_half[i]=(RhiTexture){0};
    }
}

void fe_showroom_free(FeShowroom *r) {
    if (!r) return;
    cl_free(&r->light);
    if(r->environment.id)rhi_texture_destroy(r->environment);
    if(r->window.id)rhi_texture_destroy(r->window);
    for(int i=0;i<3;i++)if(r->lamp_flare[i].id)rhi_texture_destroy(r->lamp_flare[i]);
    rhi_texture_destroy(r->neon_blur);
    rhi_texture_destroy(r->neon_floor);
    rhi_buffer_destroy(r->neon_strip_uv);
    rhi_buffer_destroy(r->neon_cap_uv);
    rhi_buffer_destroy(r->contact_quad.vbo);
    rhi_buffer_destroy(r->contact_quad.nbo);
    rhi_buffer_destroy(r->contact_quad.ibo);
    free_scene_gpu(r->gpu,r->scene.count);
    if (r->textures) for (int i=0;i<r->scene.count;i++)
        if (r->textures[i].id) rhi_texture_destroy(r->textures[i]);
    free(r->textures);
    free(r->mode);
    if(r->shared && !--room_shared.users) {
        free_glow_textures();
        if(room_shared.glow_program.shader.id)rhi_shader_destroy(room_shared.glow_program.shader);
        if(room_shared.program.shader.id)rhi_shader_destroy(room_shared.program.shader);
        memset(&room_shared,0,sizeof room_shared);
    }
    n2_free_scene(&r->scene);
    free(r);
}

typedef struct {
    N2SlotHdr art, mask;
    unsigned char *art_indices, *mask_indices;
} ShowroomVinylLayer;

// 0x61210f–0x612159 weights each paint by one artwork RGB byte.
static void remap_vinyl_palette(unsigned char palette[1024], const unsigned char colors[3][4]) {
    for (int i = 0; i < 256; i++) {
        unsigned char *bgra = palette + 4 * i;
        unsigned rgb[3] = {0}, alpha = 0;
        for (int channel = 0; channel < 3; channel++) {
            const unsigned char level = bgra[2 - channel];
            if (level <= 1) continue;  // 0x611e07–0x611e12
            const float weight = level * (1.0f / 255.0f);
            for (int c = 0; c < 3; c++)
                rgb[c] += (unsigned)(colors[channel][c] * (double)weight);
            unsigned a = (unsigned)(colors[channel][3] * (double)weight);
            if (a > alpha) alpha = a;
        }
        for (int c = 0; c < 3; c++) bgra[2 - c] = rgb[c] > 255 ? 255 : rgb[c];
        bgra[3] = alpha;
    }
}

static void blend_paint_texel(unsigned char dst[4], const unsigned char src[4],
                              unsigned weight) {
    // 0x612161–0x6121e2 and 0x611e27–0x611ea9.
    if (weight > 128) weight = 128;
    for (int c = 0; c < 4; c++)
        dst[c] = ((dst[c] * (128 - weight)) >> 7) + ((src[c] * weight) >> 7);
}

static RhiTexture build_paint_atlas(const CdPaint *paint, const char *car,
                                   const unsigned char *data, long len, float anisotropy,
                                   const ShowroomVinylLayer *vinyl, int nlayers) {
    RhiTexture atlas = {0};
    if (!paint || !data || len <= 0) return atlas;

    char name[96];
    N2Tex door = {0}, mask = {0};
    snprintf(name, sizeof name, "%s_DOORLINE", car);
    int have_door = n2_load_car_tex_by_key(data, len, cd_hash(name), &door);
    snprintf(name, sizeof name, "%s_DOORLINE_MASK", car);
    int have_mask = n2_load_car_tex_by_key(data, len, cd_hash(name), &mask);

    int paired = have_door && have_mask && door.w == mask.w && door.h == mask.h;
    int w = nlayers ? vinyl->art.w : paired ? door.w : 1;
    int h = nlayers ? vinyl->art.h : paired ? door.h : 1;
    if (paired && (door.w != w || door.h != h)) goto cleanup;
    const unsigned char base[4] = {paint->rgb[0], paint->rgb[1],
                                   paint->rgb[2], paint->gloss};
    size_t count = (size_t)w * h;
    unsigned char *rgba = malloc(count * 4);
    if (rgba) {
        for (size_t i = 0; i < count; i++) {
            memcpy(rgba + i * 4, base, 4);
            for (int layer = 0; layer < nlayers; layer++) {
                const ShowroomVinylLayer *v = &vinyl[layer];
                const unsigned char *color = v->art.palette + 4 * v->art_indices[i];
                unsigned green = v->mask.palette[4 * v->mask_indices[i] + 1];
                const unsigned char overlay[4] = {color[2], color[1], color[0], color[3]};
                blend_paint_texel(rgba + i * 4, overlay, green);
            }
            if (paired) {
                const unsigned char overlay[4] = {door.rgb[i * 3], door.rgb[i * 3 + 1],
                                                  door.rgb[i * 3 + 2], door.alpha ? door.alpha[i] : 255};
                blend_paint_texel(rgba + i * 4, overlay, mask.rgb[i * 3 + 1]);
            }
        }
        atlas = rhi_texture_create(&(RhiTextureDesc){
            RHI_TEXTURE_2D, RHI_FORMAT_RGBA8, w, h, RHI_TEXTURE_SAMPLED});
        if (atlas.id && rhi_texture_upload(atlas, 0, 0, rgba, 0) == RHI_OK) {
            rhi_texture_set_sampler(atlas, rhi_sampler_create(&(RhiSamplerDesc){
                RHI_FILTER_LINEAR, RHI_FILTER_LINEAR, RHI_MIP_NONE,
                RHI_WRAP_REPEAT, RHI_WRAP_REPEAT, anisotropy}));
        } else {
            rhi_texture_destroy(atlas);
            atlas = (RhiTexture){0};
        }
        free(rgba);
    }
cleanup:
    free(door.rgb); free(door.alpha); free(door.dxt);
    free(mask.rgb); free(mask.alpha); free(mask.dxt);
    return atlas;
}

RhiTexture fe_showroom_build_paint_atlas(const CdPaint *paint, const char *car,
                                        const unsigned char *data, long len, float anisotropy) {
    return build_paint_atlas(paint, car, data, len, anisotropy, NULL, 0);
}

static RhiTexture build_vinyl_atlas(const CdPaint *paint, const char *car,
                                    const unsigned char *data, long len, float anisotropy,
                                    FeShowroomVinyl vinyl) {
    ShowroomVinylLayer layers[FE_SHOWROOM_VINYL_LAYERS] = {0};
    RhiTexture atlas = {0};
    int count = 0;
    for (int i = 0; i < FE_SHOWROOM_VINYL_LAYERS; i++) {
        const FeShowroomVinylSlot *slot = &vinyl.slot[i];
        if (!slot->artwork) continue;
        ShowroomVinylLayer *layer = &layers[count++];
        if (!n2_car_slot_header(vinyl.data, vinyl.len, slot->artwork, &layer->art) ||
            !n2_car_slot_header(vinyl.data, vinyl.len, slot->mask, &layer->mask) ||
            !layer->art.has_palette || !layer->mask.has_palette ||
            layer->art.w != layer->mask.w || layer->art.h != layer->mask.h ||
            layer->art.w != layers[0].art.w || layer->art.h != layers[0].art.h)
            goto cleanup;
        layer->art_indices = n2_car_slot_indices(vinyl.data, vinyl.len, &layer->art);
        layer->mask_indices = n2_car_slot_indices(vinyl.data, vinyl.len, &layer->mask);
        if (!layer->art_indices || !layer->mask_indices) goto cleanup;
        if (slot->remap) remap_vinyl_palette(layer->art.palette, slot->colors);
    }
    atlas = build_paint_atlas(paint, car, data, len, anisotropy, layers, count);
cleanup:
    for (int i = 0; i < count; i++) {
        free(layers[i].art_indices);
        free(layers[i].mask_indices);
    }
    return atlas;
}

static int same_vinyl(const FeShowroomVinyl *a, const FeShowroomVinyl *b) {
    if (a->data != b->data || a->len != b->len) return 0;
    for (int i = 0; i < FE_SHOWROOM_VINYL_LAYERS; i++) {
        const FeShowroomVinylSlot *x = &a->slot[i], *y = &b->slot[i];
        if (x->artwork != y->artwork || x->mask != y->mask || x->remap != y->remap ||
            memcmp(x->colors, y->colors, sizeof x->colors)) return 0;
    }
    return 1;
}

RhiTexture fe_showroom_select_paint_atlas(FeShowroomPaintAtlas *cache,
                                         const CdPaint *paint, const CdPaint *stock,
                                         RhiTexture stock_atlas, RhiTexture decal,
                                         FeShowroomVinyl vinyl, const char *car,
                                         const unsigned char *data, long len, float anisotropy) {
    int has_vinyl = 0;
    for (int i = 0; i < FE_SHOWROOM_VINYL_LAYERS; i++) has_vinyl |= vinyl.slot[i].artwork != 0;
    if (!paint || (decal.id && !has_vinyl)) return (RhiTexture){0};
    if (!has_vinyl && stock && paint->key == stock->key) return stock_atlas;
    if (!cache->attempted || cache->key != paint->key || !same_vinyl(&cache->vinyl, &vinyl)) {
        rhi_texture_destroy(cache->texture);
        cache->texture = has_vinyl ? build_vinyl_atlas(paint, car, data, len, anisotropy, vinyl)
                                      : fe_showroom_build_paint_atlas(paint, car, data, len, anisotropy);
        cache->key = paint->key;
        cache->vinyl = vinyl;
        cache->attempted = 1;
    }
    return cache->texture;
}

/* The retail reflection pack stores BGRA8 cube faces, a format the generic
   world TPK reader deliberately does not decode. A missing or invalid pack
   leaves the room usable without the optional reflections. */
static RhiTexture showroom_environment(const FeShowroomPrepared *p) {
    RhiTexture cube={0};
    if(!p->environment)return cube;
    int side=p->environment_side,valid=1;
    size_t bytes=(size_t)side*side*4;
    cube=rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_CUBE,RHI_FORMAT_RGBA8,
                                              side,side,RHI_TEXTURE_SAMPLED});
    if(!cube.id)valid=0;
    for(int f=0;f<6 && valid;f++)
        if(rhi_texture_upload(cube,f,0,p->environment+(size_t)f*bytes,0)!=RHI_OK)valid=0;
    if(valid) {
        RhiSamplerDesc desc={RHI_FILTER_LINEAR,RHI_FILTER_LINEAR,RHI_MIP_NONE,
                             RHI_WRAP_CLAMP,RHI_WRAP_CLAMP,1};
        RhiSampler sampler=rhi_sampler_create(&desc);
        if(!sampler.id || rhi_texture_set_sampler(cube,sampler)!=RHI_OK)valid=0;
    }
    if(!valid){if(cube.id)rhi_texture_destroy(cube);return (RhiTexture){0};}
    fprintf(stderr,"showroom: loaded six %dx%d reflection faces\n",side,side);
    return cube;
}

FeShowroom *fe_showroom_load(const char *root) {
    return fe_showroom_load_platform(root,"Showroom.BIN");
}

static void prepare_showroom_textures(FeShowroomPrepared *p,const char *root) {
    char path[1024];
    int written=snprintf(path,sizeof path,"%s/GLOBAL/GLOBALB.BUN",root);
    if(written<0 || (size_t)written>=sizeof path)return;
    long len=0;unsigned char *data=n2_read_file(path,&len);
    if(!data)return;
    N2Tpk tpk=n2_tpk_open(data,len);
    const uint32_t keys[5]={lamp_flare[0].texture,lamp_flare[1].texture,
                            lamp_flare[2].texture,0x04f54c24u,0x834b8017u};
    for(int i=0;i<5;i++)p->effect_decoded[i]=(unsigned char)
        !!n2_tpk_decode(data,len,tpk,keys[i],&p->effects[i]);
    free(tpk.blk);free(data);
}

static int create_room_programs(void) {
    static const char *const attributes[]={"aPos","aUV","aNor","aColor"};
    static const RhiParamLayout *const blocks[]={&ug2_params_layout};
    room_shared.program.shader=render_shader_create("showroom",GLSL_VS_HEADER,room_vs,sizeof room_vs-1,
        GLSL_FS_HEADER,room_fs,sizeof room_fs-1,attributes,4,blocks,1);
    room_shared.program.p=rhi_shader_params(room_shared.program.shader,0);
    RhiPipelineDesc d;rhi_pipeline_desc_init(&d);d.shader=room_shared.program.shader;
    d.vertex.attribs[0]=(RhiVertexAttrib){3,2,0,RHI_VERTEX_UNORM8X4};
    d.vertex.attribs[1]=(RhiVertexAttrib){0,0,0,RHI_VERTEX_FLOAT3};
    d.vertex.attribs[2]=(RhiVertexAttrib){1,0,12,RHI_VERTEX_FLOAT2};
    d.vertex.attribs[3]=(RhiVertexAttrib){2,1,0,RHI_VERTEX_FLOAT3};
    d.vertex.attrib_count=4;d.vertex.stride[0]=5*sizeof(float);
    d.vertex.stride[1]=3*sizeof(float);d.vertex.stride[2]=4;
    d.cull=RHI_CULL_NONE;d.depth_test=1;d.depth_write=1;
    room_shared.pipeline=rhi_pipeline_create(&d);
    d.depth_write=0;d.blend=1;
    d.src_rgb=d.src_alpha=RHI_BLEND_SRC_ALPHA;d.dst_rgb=d.dst_alpha=RHI_BLEND_ONE;
    room_shared.additive=rhi_pipeline_create(&d);
    d.dst_rgb=d.dst_alpha=RHI_BLEND_ONE_MINUS_SRC_ALPHA;
    room_shared.contact=rhi_pipeline_create(&d);
    d.depth_write=1;d.src_rgb=d.src_alpha=RHI_BLEND_ONE;
    d.dst_rgb=d.dst_alpha=RHI_BLEND_SRC_ALPHA;
    room_shared.reflecting=rhi_pipeline_create(&d);
    d.depth_write=0;d.src_rgb=d.src_alpha=RHI_BLEND_SRC_ALPHA;
    d.cull=RHI_CULL_BACK;
    room_shared.glass=rhi_pipeline_create(&d);
    d.dst_rgb=d.dst_alpha=RHI_BLEND_ONE;
    room_shared.lamp_cover=rhi_pipeline_create(&d);
    d.cull=RHI_CULL_NONE;
    room_shared.glow_program.shader=render_shader_create("showroom overbright",GLSL_VS_HEADER,
        glow_vs,sizeof glow_vs-1,GLSL_FS_HEADER,glow_fs,sizeof glow_fs-1,attributes,4,blocks,1);
    room_shared.glow_program.p=rhi_shader_params(room_shared.glow_program.shader,0);
    if(room_shared.glow_program.p){
        d.shader=room_shared.glow_program.shader;d.depth_test=0;d.blend=0;
        room_shared.glow_filter=rhi_pipeline_create(&d);
        d.blend=1;d.src_rgb=d.dst_rgb=RHI_BLEND_ONE;
        room_shared.glow_composite=rhi_pipeline_create(&d);
        d.src_rgb=RHI_BLEND_ZERO;d.dst_rgb=RHI_BLEND_SRC_COLOR;
        room_shared.glow_decay=rhi_pipeline_create(&d);
    }
    if(room_shared.program.shader.id && room_shared.program.p && room_shared.pipeline.id &&
       room_shared.additive.id && room_shared.contact.id)return 1;
    if(room_shared.glow_program.shader.id)rhi_shader_destroy(room_shared.glow_program.shader);
    if(room_shared.program.shader.id)rhi_shader_destroy(room_shared.program.shader);
    memset(&room_shared,0,sizeof room_shared);
    return 0;
}

/* GarageMain gives the backdrop, its floor and the mirrored base an identity
 * matrix (0x4a73c1-0x4a7489, 0x4a770f-0x4a778e), so the matrix in the solid's
 * own header takes no part. The specialties shop's backdrop carries a scale
 * there that would squeeze the room to half its width. */
static int room_solid_chunk(const unsigned char *data,uint32_t tag,long off,long end,void *user) {
    static const char *const fixed[]={"BACKDROP","BACKDROP_FLOOR","PLATFORMBASE"};
    if(tag!=0x00134011u)return (tag&0x80000000u)!=0;
    const long head=off+n2_skip_filler(data+off,(int)(end-off));
    if(head+0x80>end)return 0;
    for(int i=0;i<3;i++)if(n2_u32(data+head+0x10)==cd_hash(fixed[i])) {
        unsigned char *matrix=(unsigned char *)user+head+0x40;
        for(int k=0;k<16;k++) {
            const float v=k%5==0;
            memcpy(matrix+4*k,&v,4);
        }
    }
    return 0;
}

FeShowroomPrepared *fe_showroom_prepare_platform(const char *root, const char *file) {
    const char *dir="/FRONTEND/PLATFORMS/";
    size_t n=strlen(root)+strlen(dir)+strlen(file)+1;
    char *path=malloc(n); if(!path)return NULL;
    snprintf(path,n,"%s%s%s",root,dir,file);
    long len=0; unsigned char *data=n2_read_file(path,&len); free(path);
    if(!data)return NULL;
    FeShowroomPrepared *p=calloc(1,sizeof *p);
    FeShowroom *r=calloc(1,sizeof *r);
    if(!p || !r){free(p);free(r);free(data);return NULL;}
    p->room=r;
    r->is_lot=n2_path_equal(file,"CarLot01.BIN");
    r->car_effects=!r->is_lot;
    r->showroom=n2_path_equal(file,"Showroom.BIN");
    /* each room has its own light set */
    cl_load(&r->light,root);
    if(r->light.nmats) {
        char set[32];
        fe_showroom_light_name(file,set,sizeof set);
        r->light_set=cl_find_set(&r->light,set);
    }
    N2Tpk tpk=n2_tpk_open(data,len);
    uint32_t keys[2048];int nk=n2_tpk_keys(data,tpk,keys,2048);
    asset_chunks_walk(data,0,len,room_solid_chunk,data);
    n2_load_scene(data,len,&r->scene,keys,nk);
    r->textures=calloc((size_t)r->scene.count,sizeof *r->textures);
    r->mode=calloc((size_t)r->scene.count,1);
    if(!r->scene.count || !r->textures || !r->mode)goto fail;
    /* DISC01's flat indexed subdisk is the receiving plane. The showroom's
       carries texture 0xeb977660; other venues (CarLot01) use their own
       textures, so fall back to any flat DISC01 piece. */
    int have_disc=0;
    for(int pass=0;pass<2 && !have_disc;pass++)
    for(int i=0;i<r->scene.count;i++) {
        const N2Mesh *m=&r->scene.meshes[i];
        if(strcmp(m->sname,"DISC01") || m->nidx<=0)continue;
        if(pass==0 && m->texkey!=0xeb977660u)continue;
        float lo[3]={1e30f,1e30f,1e30f},hi[3]={-1e30f,-1e30f,-1e30f};
        for(int j=0;j<m->nidx;j++)if(m->idx[j]<m->nverts)for(int a=0;a<3;a++) {
            float v=m->verts[(size_t)m->idx[j]*5+a];
            if(v<lo[a])lo[a]=v;
            if(v>hi[a])hi[a]=v;
        }
        if(hi[2]>=lo[2] && hi[2]-lo[2]<.01f) {
            r->disc_center[0]=(lo[0]+hi[0])*.5f;
            r->disc_center[1]=(lo[1]+hi[1])*.5f;r->disc_center[2]=hi[2];have_disc=1;
            break;
        }
        if(pass==0)break;
    }
    if(!have_disc){fprintf(stderr,"platform %s: no flat DISC01 receiving plane\n",file);goto fail;}
    p->textures=calloc((size_t)r->scene.count,sizeof *p->textures);
    p->decoded=calloc((size_t)r->scene.count,1);
    if(!p->textures || !p->decoded)goto fail;
    for(int i=0;i<r->scene.count;i++) {
        N2Tex *tex=&p->textures[i];
        p->decoded[i]=(unsigned char)!!n2_tpk_decode(data,len,tpk,r->scene.meshes[i].texkey,tex);
        r->mode[i]=(unsigned char)n2_tex_mode(tex);
    }
    FeShowroomEnvFaces faces;
    if(fe_showroom_env_faces(data,len,tpk,&faces)) {
        size_t pixels=(size_t)faces.side*faces.side, bytes=pixels*4;
        p->environment=malloc(bytes*6);
        if(p->environment) {
            p->environment_side=faces.side;
            for(int f=0;f<6;f++)fe_showroom_env_rgba(p->environment+(size_t)f*bytes,faces.bgra[f],pixels);
        }
    }
    free(tpk.blk);free(data);data=NULL;tpk.blk=NULL;
    if(r->car_effects)prepare_showroom_textures(p,root);
    return p;
fail:
    free(tpk.blk);free(data);fe_showroom_prepared_free(p);return NULL;
}

void fe_showroom_finish_cancel(FeShowroomPrepared *p) {
    if(!p)return;
    FeShowroom *r=p->room;
    for(int i=0;i<r->scene.count;i++)prepared_tex_free(&p->textures[i]);
    p->room=NULL;fe_showroom_prepared_free(p);fe_showroom_free(r);
}

/* Each call performs at most one texture or mesh upload. */
int fe_showroom_finish_step(FeShowroomPrepared **prepared,FeShowroom **out) {
    FeShowroomPrepared *p=*prepared;
    if(!p){*out=NULL;return -1;}
    FeShowroom *r=p->room;
    if(p->finish_stage==0) {
        int i=p->finish_index++;
        if(p->decoded[i])r->textures[i]=upload_tex(&p->textures[i]);
        if(p->finish_index==r->scene.count){p->finish_stage++;p->finish_index=0;}
        return 0;
    }
    if(p->finish_stage==1) {
        r->environment=showroom_environment(p);p->finish_stage++;return 0;
    }
    if(p->finish_stage==2) {
        int i=p->finish_index++;
        if(r->car_effects && p->effect_decoded[i]) {
            RhiTexture tex=upload_tex(&p->effects[i]);
            if(i<3){r->lamp_flare[i]=tex;if(tex.id)render_texture_clamp_edges(tex);}
            else if(i==3){r->neon_blur=tex;render_texture_clamp_edges(tex);}
            else r->window=tex;
        }
        if(p->finish_index==5){p->finish_stage++;p->finish_index=0;}
        return 0;
    }
    if(p->finish_stage==3) {
        if(!r->gpu) {
            r->gpu=calloc((size_t)r->scene.count,sizeof *r->gpu);
            if(!r->gpu)goto fail;
        }
        int i=p->finish_index++;
        N2Scene one={&r->scene.meshes[i],1,1};
        GpuMesh *mesh=upload_scene(&one);
        if(!mesh)goto fail;
        r->gpu[i]=mesh[0];free(mesh);
        if(p->finish_index==r->scene.count){p->finish_stage++;p->finish_index=0;}
        return 0;
    }
    if(!room_shared.users && !create_room_programs())goto fail;
    room_shared.users++; r->shared=1;
    r->program=room_shared.program;
    r->pipeline=room_shared.pipeline; r->additive=room_shared.additive; r->contact=room_shared.contact;
    r->reflecting=room_shared.reflecting;
    if(r->car_effects) {
        r->glass=room_shared.glass; r->lamp_cover=room_shared.lamp_cover;
        r->glow_program=room_shared.glow_program; r->glow_filter=room_shared.glow_filter;
        r->glow_composite=room_shared.glow_composite; r->glow_decay=room_shared.glow_decay;
    }
    r->contact_quad=make_quad();
    if(r->neon_blur.id) {
        /* Centre slice and half-sheet cap in 0x60df73 and 0x60ec59. */
        const float strip[]={0,0,0,.5f,0, 1,0,0,.5f,0, 1,1,0,.5f,1, 0,1,0,.5f,1};
        const float cap[]={0,0,0,0,0, 1,0,0,.5f,0, 1,1,0,.5f,1, 0,1,0,0,1};
        r->neon_strip_uv=rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX,RHI_UPDATE_STATIC,sizeof strip,strip});
        r->neon_cap_uv=rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX,RHI_UPDATE_STATIC,sizeof cap,cap});
    }
    if(!r->gpu || !r->program.shader.id || !r->program.p || !r->pipeline.id || !r->additive.id ||
       !r->contact.id || !r->contact_quad.vbo.id || !r->contact_quad.nbo.id || !r->contact_quad.ibo.id)goto fail;
    fprintf(stderr,"showroom: loaded %d material ranges\n",r->scene.count);
    p->room=NULL;
    for(int i=0;i<r->scene.count;i++)prepared_tex_free(&p->textures[i]);
    fe_showroom_prepared_free(p);*prepared=NULL;*out=r;
    return 1;
fail:
    fe_showroom_finish_cancel(p);*prepared=NULL;*out=NULL;return -1;
}

FeShowroom *fe_showroom_finish_platform(FeShowroomPrepared *p) {
    FeShowroom *room=NULL;
    while(p && fe_showroom_finish_step(&p,&room)==0) {}
    return room;
}

FeShowroom *fe_showroom_load_platform(const char *root,const char *file) {
    return fe_showroom_finish_platform(fe_showroom_prepare_platform(root,file));
}

static void contact_quad(FeShowroom *r,UG2Params *p,const float vp[16],
                         const float plane[16],float x,float y,float w,float h,float alpha) {
    float local[16],model[16];mat_trans(x-w*.5f,y-h*.5f,0,local);
    local[0]=w;local[5]=h;mat_mul(plane,local,model);mat_mul(vp,model,p->uMVP);
    p->uAlpha=alpha;render_draw_gpumesh(&r->contact_quad);
}


/* Retail 0x48e6c0 rotates the assembled SH polynomial into part space.
 * Keep the quadratic cross terms intact when changing basis. */
#define CL_HASH_DEFAULT 0x2c420d64u   /* "DEFAULT" light material */
#define CL_HASH_WINDSHIELD 0x471a1dcau /* "WINDSHIELD" light material */
static int car_light_setup(const FeShowroom *r,UG2Params *p,const float view[16],
                           const float model[16],
                           const float eye[3],uint32_t material,unsigned draw_flags) {
    if(!r->light_set){p->uCarModel=0;return 0;}
    return cl_draw_setup(&r->light,r->light_set,NULL,0,0,8.0f,p,view,model,eye,material,draw_flags);
}

/* 0x61ad6c submits the car's headlamp sockets to 0x490920 in mode 0.
 * Use the same socket basis, facing curve and distance clamps for the two quads. */
static void draw_lamp_flares(FeShowroom *r, const N2Scene *car, const FeShowroomLook *look,
                                  const unsigned char *geometry, long length, int width,
                                  const float model[16], const float view[16],
                                  const float projection[16], const float vp[16], const float eye[3]) {
    /* 0x5c809d uses 256 / tan(half the nominal camera FOV). */
    const float flare_depth=256.0f/tanf(16.0f*(float)M_PI/180.0f);
    UG2Params *p=r->program.p;
    rhi_cmd_bind_pipeline(r->additive);
    p->uSoft=2;
    for(int lamp=0;lamp<4;lamp++) {
        const int rear=lamp/2;
        float socket[16],world[16];
        if(!fe_showroom_lamp_frame(geometry,length,car,rear,lamp%2,socket))continue;
        mat_mul(model,socket,world);
        float toward_eye[3]={eye[0]-world[12],eye[1]-world[13],eye[2]-world[14]};
        float distance_squared=toward_eye[0]*toward_eye[0]+toward_eye[1]*toward_eye[1]+toward_eye[2]*toward_eye[2];
        if(distance_squared<=0 || distance_squared>=40000.0f)continue;
        float distance=sqrtf(distance_squared);
        for(int axis=0;axis<3;axis++)toward_eye[axis]/=distance;
        float facing=0,depth=0;
        for(int axis=0;axis<3;axis++) {
            facing+=toward_eye[axis]*world[8+axis];
            depth+=distance*toward_eye[axis]*view[2+axis*4];
        }
        if(facing<=0 || depth<=0)continue;
        facing/=hypotf(hypotf(world[8],world[9]),world[10]);
        float fade=lamp_flare_mode0_fade(distance_squared);
        float ndc_depth=(-projection[10]+projection[14]/depth)*.5f+.5f;
        float angle=240.0f*ndc_depth/width*((float)M_PI/180.0f);
        float cs=cosf(angle),sn=sinf(angle);
        for(int i=rear?2:0;i<(rear?3:2);i++) {
            if(!r->lamp_flare[i].id)continue;
            /* Null FE state supplies gains 1 and .85 at 0x7a6680/0x7a6684. */
            float intensity=powf(fminf(facing,1.0f),lamp_flare[i].facing_power)*(rear?.85f:1.f);
            float half=lamp_flare_half_size(lamp_flare[i].size_min,
                lamp_flare[i].size_max,intensity,depth,flare_depth,
                lamp_flare[i].depth_min,lamp_flare[i].depth_max);
            float quad[16]={0};
            for(int axis=0;axis<3;axis++) {
                float right=view[axis*4],down=-view[axis*4+1];
                quad[axis]=2*half*(cs*right+sn*down);
                quad[4+axis]=2*half*(-sn*right+cs*down);
                quad[12+axis]=world[12+axis]+lamp_flare[i].eye_offset*toward_eye[axis]-
                    .5f*(quad[axis]+quad[4+axis]);
            }
            quad[15]=1;
            mat_mul(vp,quad,p->uMVP);
            /* 0x4915f6–0x491641 replaces RGB on both front layers when
               the packed part colour is nonzero. The layer still drives alpha. */
            int override=!rear && (look->bulb_rgb[0] || look->bulb_rgb[1] || look->bulb_rgb[2]);
            for(int channel=0;channel<3;channel++)
                p->uColor[channel]=override?look->bulb_rgb[channel]/255.f:
                    truncf(lamp_flare[i].rgb[channel]*intensity)/255.f;
            p->uAlpha=lamp_flare_alpha(lamp_flare[i].alpha,intensity,fade);
            rhi_cmd_bind_texture(0,r->lamp_flare[i]);
            render_draw_gpumesh(&r->contact_quad);
        }
    }
    p->uSoft=0;
}

static void neon_setup(FeShowroom *r, RhiTexture texture, const float rgb[3], float alpha) {
    UG2Params *p=r->program.p;
    rhi_cmd_bind_pipeline(r->additive);
    rhi_cmd_bind_texture(0,texture);
    p->uVista=0;p->uCarModel=0;p->uAlphaTest=0;p->uVColor=0;
    p->uEmissiveTex=1;p->uAlpha=alpha;
    ug2_copy(p->uColor,rgb,3);
}

static void draw_neon_floor(FeShowroom *r,const FeShowroomLook *look,const float vp[16],
                            const float plane[16],const float bounds[6]) {
    const CdNeonColour *colour=look->neon+FE_NEON_UNDER;
    if(!look->neon_floor || !colour->rgba[3])return;
    if(r->neon_floor_key!=look->neon_floor) {
        rhi_texture_destroy(r->neon_floor);
        r->neon_floor=(RhiTexture){0};
        r->neon_floor_key=look->neon_floor;
        N2Tex tex={0};
        if(look->neon_car_textures && n2_load_car_tex_by_key(look->neon_car_textures,
           look->neon_car_texture_length,look->neon_floor,&tex)) {
            r->neon_floor=upload_tex(&tex);
            render_texture_clamp_edges(r->neon_floor);
        }
        free(tex.rgb);free(tex.alpha);free(tex.dxt);
    }
    if(!r->neon_floor.id)return;
    float rgb[3];int alpha;
    fe_showroom_neon_colour(colour,r->neon_time,rgb,&alpha);
    neon_setup(r,r->neon_floor,rgb,fminf(255.f,4.f*alpha)/255.f);
    /* 0x62211b–0x6221ca scales the receiver footprint. The showroom
     * receiver is flat, so it only needs a single textured quadrilateral. */
    contact_quad(r,r->program.p,vp,plane,(bounds[0]+bounds[3])*.5f*1.20f,
                 (bounds[1]+bounds[4])*.5f*1.14f,(bounds[3]-bounds[0])*1.20f,
                 (bounds[4]-bounds[1])*1.14f,r->program.p->uAlpha);
    r->program.p->uEmissiveTex=0;
}

static void neon_quad(FeShowroom *r,const float vp[16],RhiBuffer vertices,
                      const float a[3],const float b[3],const float offset[3]) {
    float quad[16]={0};
    for(int j=0;j<3;j++) {
        quad[j]=b[j]-a[j];
        quad[4+j]=2*offset[j];
        quad[12+j]=a[j]-offset[j];
    }
    quad[15]=1;
    mat_mul(vp,quad,r->program.p->uMVP);
    GpuMesh mesh=r->contact_quad;
    mesh.vbo=vertices;
    render_draw_gpumesh(&mesh);
}

static void draw_neon_strips(FeShowroom *r,const FeShowroomLook *look,const N2Scene *car,
                             const unsigned char *data,long len,const float model[16],
                             const float view[16],const float vp[16],const float eye[3],float fov) {
    if(!r->neon_blur.id || !r->neon_strip_uv.id || !r->neon_cap_uv.id)return;
    int enabled=0;
    for(int group=0;group<FE_NEON_COUNT;group++)enabled|=look->neon[group].rgba[3];
    if(!enabled)return;
    FeNeonMarkers markers=fe_showroom_neon_markers(data,len,car,look->widebody,look->cabin_frame);
    float dx=eye[0]-model[12],dy=eye[1]-model[13],dz=eye[2]-model[14];
    float distance=sqrtf(dx*dx+dy*dy+dz*dz);
    /* 0x60d8eb–0x60d94f and 0x7a6730. The showroom uses the full
     * viewport; the thresholds scale with the camera's FOV word. */
    float fov_scale=13018.f/truncf(fov*(65536.f/360.f));
    float near=10.f*fov_scale, far=75.f*fov_scale;
    if(distance>=far)return;
    float fade=fmaxf(0.f,(distance-near)/(far-near));
    static const float width[]={.045f,.0175f,.0225f,.0225f};
    for(int group=0;group<FE_NEON_COUNT;group++) {
        if(!look->neon[group].rgba[3] || !markers.count[group])continue;
        float rgb[3];int alpha;
        fe_showroom_neon_colour(look->neon+group,r->neon_time,rgb,&alpha);
        /* 0x615b37 and 0x615c57 add a wide layer for engine and trunk. */
        const float broadening=group==FE_NEON_ENGINE?10.f:group==FE_NEON_TRUNK?3.5f:1.f;
        const float broad_alpha=group==FE_NEON_ENGINE?.3f:.35f;
        for(int layer=0;layer<(broadening>1.f?2:1);layer++) {
            float layer_alpha=layer?truncf(alpha*broad_alpha):alpha;
            neon_setup(r,r->neon_blur,rgb,fminf(254.f,2.f*truncf(layer_alpha*(1-fade)))/255.f);
            float radius=width[group]*(1+19*fade)*(layer?broadening:1.f);
            for(int i=0;i<markers.count[group];i++) {
                float ends[2][3],a[3],b[3],offset[3],u=0,v=0;
                const FeNeonPair *pair=markers.pair[group]+i;
                for(int j=0;j<3;j++) {
                    for(int k=0;k<2;k++)
                        ends[k][j]=model[j]*pair->end[k][0]+model[4+j]*pair->end[k][1]+
                                   model[8+j]*pair->end[k][2]+model[12+j];
                    float delta=ends[1][j]-ends[0][j];
                    /* Undercar pair 1 is inset at both ends (0x60db71–0x60dc37). */
                    if(group==FE_NEON_UNDER && i==1) {
                        ends[0][j]+=.06f*delta;
                        ends[1][j]-=.06f*delta;
                        delta=ends[1][j]-ends[0][j];
                    }
                    u+=delta*view[j*4];
                    v+=delta*view[j*4+1];
                }
                float projected=hypotf(u,v);
                if(projected<=0)continue;
                for(int j=0;j<3;j++) {
                    float right=view[j*4],up=view[j*4+1];
                    float along=radius*(u*right+v*up)/projected;
                    offset[j]=radius*(-v*right+u*up)/projected;
                    a[j]=ends[0][j]-along;
                    b[j]=ends[1][j]+along;
                }
                neon_quad(r,vp,r->neon_strip_uv,ends[0],ends[1],offset);
                neon_quad(r,vp,r->neon_cap_uv,a,ends[0],offset);
                neon_quad(r,vp,r->neon_cap_uv,b,ends[1],offset);
            }
        }
    }
    r->program.p->uEmissiveTex=0;
}

static int glow_pass(FeShowroom *r, RhiTexture target, RhiTexture source, float mode) {
    RhiPassDesc pass={.color={target,0}};
    if(rhi_cmd_begin_pass(&pass)!=RHI_OK)return 0;
    rhi_cmd_bind_pipeline(r->glow_filter);
    rhi_cmd_bind_texture(0,source);
    r->glow_program.p->uSoft=mode;
    render_draw_gpumesh(&r->contact_quad);
    rhi_cmd_end_pass();
    return 1;
}

static void draw_showroom_glow(FeShowroom *r, int width, int height) {
    if(!r->glow_filter.id || !r->glow_composite.id || !r->glow_decay.id || width<2 || height<2)return;
    const int half_width=width/2, half_height=height/2;
    if(room_shared.glow_owner!=r){room_shared.glow_owner=r;room_shared.glow_streak_valid=0;}
    if(room_shared.glow_width!=width || room_shared.glow_height!=height || !room_shared.glow_source.id){
        free_glow_textures();
        room_shared.glow_width=width;room_shared.glow_height=height;
        room_shared.glow_source=rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,RHI_FORMAT_RGBA8,
            width,height,RHI_TEXTURE_COPY_DST|RHI_TEXTURE_SAMPLED});
        room_shared.glow_graded=rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,RHI_FORMAT_RGBA8,
            width,height,RHI_TEXTURE_COLOR_TARGET|RHI_TEXTURE_SAMPLED});
        room_shared.glow_streak=rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,RHI_FORMAT_RGBA8,
            width,height,RHI_TEXTURE_COLOR_TARGET|RHI_TEXTURE_SAMPLED});
        RhiSampler sampler=rhi_sampler_create(&(RhiSamplerDesc){RHI_FILTER_LINEAR,RHI_FILTER_LINEAR,
            RHI_MIP_NONE,RHI_WRAP_CLAMP,RHI_WRAP_CLAMP,1});
        if(!room_shared.glow_source.id || !room_shared.glow_graded.id || !room_shared.glow_streak.id || !sampler.id ||
           rhi_texture_upload(room_shared.glow_graded,0,0,NULL,0)!=RHI_OK ||
           rhi_texture_upload(room_shared.glow_streak,0,0,NULL,0)!=RHI_OK ||
           rhi_texture_set_sampler(room_shared.glow_source,sampler)!=RHI_OK ||
           rhi_texture_set_sampler(room_shared.glow_graded,sampler)!=RHI_OK ||
           rhi_texture_set_sampler(room_shared.glow_streak,sampler)!=RHI_OK){free_glow_textures();return;}
        for(int i=0;i<3;i++){
            room_shared.glow_half[i]=rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,RHI_FORMAT_RGBA8,
                half_width,half_height,RHI_TEXTURE_COLOR_TARGET|RHI_TEXTURE_SAMPLED});
            if(!room_shared.glow_half[i].id ||
               rhi_texture_upload(room_shared.glow_half[i],0,0,NULL,0)!=RHI_OK ||
               rhi_texture_set_sampler(room_shared.glow_half[i],sampler)!=RHI_OK){free_glow_textures();return;}
        }
    }
    if(rhi_cmd_copy_main_to_texture(room_shared.glow_source,0,0,width,height)!=RHI_OK)return;
    RhiStateSnapshot main_target;
    rhi_cmd_save_state(&main_target);
    UG2Params *p=r->glow_program.p;
    p->uTex=0;p->uReflectionColor=3;
    if(!glow_pass(r,room_shared.glow_graded,room_shared.glow_source,6) ||
       !glow_pass(r,room_shared.glow_half[0],room_shared.glow_graded,0) ||
       !glow_pass(r,room_shared.glow_half[1],room_shared.glow_half[0],1))goto restore;
    /* Two four-tap horizontal/vertical pairs, 0x5cca69–0x5ccac1. */
    for(int i=0;i<2;i++){
        ug2_vec3(p->uColor,1.f/half_width,0,0);
        if(!glow_pass(r,room_shared.glow_half[2],room_shared.glow_half[1],2))goto restore;
        ug2_vec3(p->uColor,0,1.f/half_height,0);
        if(!glow_pass(r,room_shared.glow_half[1],room_shared.glow_half[2],2))goto restore;
    }
    rhi_cmd_bind_texture(3,room_shared.glow_half[0]);
    if(!glow_pass(r,room_shared.glow_half[2],room_shared.glow_half[1],3))goto restore;

    /* 0x5cbb91 decays the previous streak target. 0x5ccba5 adds this
       frame's filtered overbright and 0x5ccbf0 composites it at unit gain. */
    RhiPassDesc streak_pass={.color={room_shared.glow_streak,0},
        .color_load=room_shared.glow_streak_valid?RHI_LOAD_KEEP:RHI_LOAD_CLEAR};
    rhi_cmd_bind_texture(0,room_shared.glow_half[2]);
    if(rhi_cmd_begin_pass(&streak_pass)!=RHI_OK)goto restore;
    if(room_shared.glow_streak_valid){
        rhi_cmd_bind_pipeline(r->glow_decay);
        p->uSoft=5;
        render_draw_gpumesh(&r->contact_quad);
    }
    rhi_cmd_bind_pipeline(r->glow_composite);
    p->uSoft=4;
    render_draw_gpumesh(&r->contact_quad);
    rhi_cmd_end_pass();
    room_shared.glow_streak_valid=1;

    /* Retail adds the streak to the graded RGBA8 target, then copies the
       result to the backbuffer before UI rendering (draws 12968 and 12999). */
    RhiPassDesc graded_pass={.color={room_shared.glow_graded,0},.color_load=RHI_LOAD_KEEP};
    if(rhi_cmd_begin_pass(&graded_pass)!=RHI_OK)goto restore;
    p->uSoft=0;
    rhi_cmd_bind_pipeline(r->glow_composite);
    rhi_cmd_bind_texture(0,room_shared.glow_streak);
    render_draw_gpumesh(&r->contact_quad);
    rhi_cmd_end_pass();

    rhi_cmd_restore_state(&main_target);
    rhi_cmd_bind_pipeline(r->glow_filter);
    rhi_cmd_bind_texture(0,room_shared.glow_graded);
    render_draw_gpumesh(&r->contact_quad);
    return;

restore:
    rhi_cmd_restore_state(&main_target);
}

float fe_showroom_car_height(const FeShowroom *room) { return room ? room->car_height : 0; }

int fe_showroom_camera_class(const unsigned char *data, long length, const char *car) {
    long record = data ? n2_global_car_record(data, length, car) : -1;
    return record >= 0 && data[record + 0x88a] != 0;
}

typedef struct {
    float yaw, steer, fov;
    float target[3], eye[3];
} LotCameraRow;

/* View 0, enabled rows 42–48 of 0x7f4608. Both auxiliary mover
 * channels are zero and the trailing row field (+0x38) is 20. */
static const LotCameraRow lot_camera_rows[] = {
    /* 0x7f4fe0 */ {125.2885f, 24, 30, {.19976f, 4, 1.3596f}, {-.3001f, -4, 1.23f}},
    /* 0x7f501c */ {115.8436f, 33, 20, {.09904f, 4, 1.1585f}, {-.201f, -4, 1.3216f}},
    /* 0x7f5058 */ {63.8488f, -20, 30, {-.0004f, 4, 1.3996f}, {0, -4, 3.1688f}},
    /* 0x7f5094 */ {248.8915f, -28, 17, {-.3004f, 4, .99888f}, {-.4007f, -4, 1.27f}},
    /* 0x7f50d0 */ {359, 25, 33, {-.1001f, 4, 1.83836f}, {-.2003f, -4, 3.5981f}},
    /* 0x7f510c */ {233.1009f, -35, 20, {-.1004f, 4, .99888f}, {.19932f, -4, 1.27f}},
    /* 0x7f5148 */ {307, 20, 30, {.09996f, 4, 1.2f}, {0, -4, 1.27f}},
};

#define FE_SHOWROOM_YAW 305.772888f   /* 0x7f608c */
#define FE_SHOWROOM_STEER 30.0f       /* 0x7f6090 */

/* GarageMain selects the sedan or SUV record at 0x4eaee3–0x4eaf13;
 * the records are at 0x7f6088 and 0x7f60b8. */
static FeShowroomPose showroom_whole_pose(int suv, float projection_mix) {
    return (FeShowroomPose){
        .eye = {0, -4.0f, 1.3997f},
        .target = {0, 4.0f, suv ? 1.4996f : 1.3f},
        .fov = suv ? 37.0f : 32.0f,
        .projection_mix = projection_mix,
    };
}

static void showroom_blend_pose(FeShowroomCamera *camera) {
    const FeShowroomPose *start = &camera->start, *end = &camera->end;
    const float t = fe_showroom_ease(camera->elapsed, camera->duration);
    for (int i = 0; i < 3; i++) {
        camera->current.eye[i] = start->eye[i] + t * (end->eye[i] - start->eye[i]);
        camera->current.target[i] = start->target[i] + t * (end->target[i] - start->target[i]);
    }
    camera->current.fov = start->fov + t * (end->fov - start->fov);
    camera->current.projection_mix = start->projection_mix +
        t * (end->projection_mix - start->projection_mix);
}

static void showroom_begin_blend(FeShowroomCamera *camera, FeShowroomPose next,
                                 float yaw_delta, float dt, float cap) {
    camera->start = camera->current;
    camera->end = next;
    camera->elapsed = 0;
    /* Existing PC and WidescreenFix projection policies differ by about
     * 1.19 degrees vertically at 4:3. Ease that change on platform swaps. */
    const float angular = fmaxf(fabsf(next.fov - camera->start.fov),
                                1.19f * fabsf(next.projection_mix - camera->start.projection_mix));
    camera->duration = fe_showroom_duration(yaw_delta, angular,
        fe_showroom_vector_distance(camera->start.eye, next.eye),
        fe_showroom_vector_distance(camera->start.target, next.target), dt, cap);
}

void fe_showroom_lot_mouse_event(FeShowroomLotInput *input, const SDL_Event *event) {
    /* 0x5bf88a–0x5bf935 polls relative counts and button state together;
     * 0x4a5e0e gates the whole sample using the final held state. */
    if (event->type == SDL_MOUSEMOTION && event->motion.which != SDL_TOUCH_MOUSEID) {
        input->middle_dx += event->motion.xrel;
        input->middle_dy += event->motion.yrel;
    }
    if (event->type == SDL_MOUSEWHEEL && event->wheel.which != SDL_TOUCH_MOUSEID)
        input->wheel_delta += event->wheel.direction == SDL_MOUSEWHEEL_FLIPPED
            ? -event->wheel.y : event->wheel.y;
}

void fe_showroom_camera_update_sim(FeShowroomCamera *camera, int suv, int lot, float dt,
                                   float sim_dt, FeShowroomLotInput input) {
    /* TODO(0x4eaec8–0x4eaf13, 0x523d4a–0x523db4): verify live lot
     * entry and any later pose overrides; these are the traced settled poses. */
    /* TODO(0x4a5d90–0x4a5d9a, 0x4d88c1–0x4d88fb): map the state
     * returned by 0x510c30 to host state; it reads 0x838578 and gates
     * mouse processing and idle arming in retail. The setters at
     * 0x510c50–0x510c7a write 1, 2 and 0 respectively. */
    const FeShowroomPose base = showroom_whole_pose(suv, (float)lot);
    if (camera->shop) {   /* the shop room is gone, and its view with it */
        const unsigned idle_row = camera->idle_row;
        *camera = (FeShowroomCamera){.idle_row = idle_row};
    }
    if (!camera->initialized) {
        camera->initialized = 1;
        camera->current = camera->end = base;
    }
    if (lot != camera->lot) {
        camera->idle_armed = 0;
        camera->idle_seconds = 0;
        camera->step_ticks = 0;
        camera->step_clock_remainder = 0;
        /* The preset index at 0x836400 survives GarageMain construction;
         * its scan and direct code writes are at 0x4d8964–0x4d89b6. */
        /* TODO(0x4d8976–0x4d89b6): account for another view advancing
         * the shared index if that view's idle cycle is implemented. */
        camera->wheel_active = 0;
        camera->lot_yaw = FE_SHOWROOM_YAW;
        camera->lot_steer = FE_SHOWROOM_STEER;
    }

    const int entered_lot = lot && !camera->lot;
    int base_changed = lot != camera->lot || suv != camera->suv;
    camera->lot = lot;
    camera->suv = suv;
    int wheel_input = 0;
    if (lot && !input.dialog_open) {
        /* 0x4a5dc5 also resets on the first zero sample after a wheel pulse. */
        wheel_input = input.wheel_delta || camera->wheel_active;
        camera->wheel_active = input.wheel_delta != 0;
    }
    const int zoom_active = lot && input.zoom_gate && input.zoom_input != 0;
    /* Mouse Y overwrites the same vertical channel used by orbit input:
     * 0x4a5e28–0x4a5e34 writes GarageMain +0x24c, passed via
     * 0x4d89e2–0x4d89e8 to 0x4a56b5–0x4a56cd. */
    const float vertical = input.middle_held ? input.middle_dy * .5f : input.orbit_vertical;
    const int orbit_active = input.orbit_active || vertical != 0 || zoom_active;
    const int activity = lot && (wheel_input || input.middle_held || orbit_active);
    if (activity) {
        /* Mouse input clears the arm flag before the orbit restore check. */
        base_changed |= camera->idle_armed && orbit_active &&
                        !wheel_input && !input.middle_held;
        camera->idle_armed = 0;
        camera->idle_seconds = 0;
        /* TODO(0x4d8a4d–0x4d8a85, 0x4d8b1c–0x4d8b24,
         * 0x4532b0–0x453373): retail gates manual yaw on mover +0x30
         * and byte 0x8363fc both being zero. 0x453308 sets the mover
         * field and 0x45336c clears it; the circumstances and effects
         * of these gates in the lot remain unverified. */
        if (input.middle_held)
            camera->lot_yaw = fe_showroom_spin_yaw(camera->lot_yaw, input.middle_dx, dt);
    }

    int blend_started = base_changed;
    if (entered_lot) {
        /* Fresh GarageMain copies its selected record straight into the mover
         * at 0x4eaec8–0x4eaf13; it has no previous-screen start pose. */
        camera->current = camera->start = camera->end = base;
        camera->elapsed = camera->duration = 0;
    } else if (base_changed) {
        showroom_begin_blend(camera, base, 0, dt, FE_SHOWROOM_MOVE_CAP);
        /* 0x4d8505–0x4d855b changes the mover only. The car's
         * preset blend continues on GarageMain's separate clock. */
    }

    if (lot) {
        /* 0x57a051–0x57a0c9 maintains separate quantized clocks. */
        float clock_dt = fmaxf(sim_dt, 0);
        float accumulated = clock_dt + camera->step_clock_remainder;
        int ticks = (int)(accumulated * 60.0f);
        camera->step_clock_remainder = accumulated - ticks / 60.0f;
        if (ticks == 0) ticks = 1;
        if (!activity && !entered_lot)
            camera->idle_seconds += floorf(clock_dt * 4000.0f + .5f) / 4000.0;
        if (!activity && !camera->idle_armed && camera->idle_seconds > 300.0) {
            /* 0x4d88e1 arms before the step clock check at 0x4d8919. */
            camera->idle_armed = 1;
            camera->yaw_start = camera->lot_yaw;
            camera->yaw_arc = 0;
            camera->steer_start = camera->steer_target = camera->lot_steer;
            camera->yaw_elapsed = camera->yaw_duration = 0;
        }
        /* 0x4d8919–0x4d8941 refreshes the step clock during a mover
         * blend only while the idle path is armed and the gate is clear. */
        if (camera->idle_armed && !input.zoom_gate &&
            camera->elapsed < camera->duration) camera->step_ticks = 0;
        else if (!entered_lot && camera->step_ticks <= 1200) {
            /* 0x4d8946–0x4d895a compares elapsed counter ticks to 1200. */
            unsigned remaining = 1201 - camera->step_ticks;
            camera->step_ticks += (unsigned)ticks < remaining ? (unsigned)ticks : remaining;
        }
        if (!input.zoom_gate && !activity && !base_changed && camera->idle_armed &&
            camera->step_ticks > 1200) {
            camera->idle_armed = 1;
            camera->idle_seconds = 0;
            camera->step_ticks = 0;
            const LotCameraRow *row = &lot_camera_rows[camera->idle_row];
            camera->idle_row = (camera->idle_row + 1) %
                (sizeof lot_camera_rows / sizeof lot_camera_rows[0]);
            FeShowroomPose next = {.fov = row->fov, .projection_mix = 1};
            memcpy(next.eye, row->eye, sizeof next.eye);
            memcpy(next.target, row->target, sizeof next.target);
            /* 0x44d193 takes the raw yaw difference for duration.
             * 0x4a5c76 computes the shortest arc separately. */
            float yaw_delta = row->yaw - camera->lot_yaw;
            showroom_begin_blend(camera, next, yaw_delta, dt, FE_SHOWROOM_MOVE_CAP);
            /* 0x4a5c5e–0x4a5c64 copies the mover duration to
             * GarageMain; 0x4d8a85–0x4d8a91 advances its own clock. */
            camera->yaw_elapsed = 0;
            camera->yaw_duration = camera->duration;
            camera->yaw_start = camera->lot_yaw;
            camera->yaw_arc = fe_showroom_yaw_arc(camera->lot_yaw, row->yaw);
            camera->steer_start = camera->lot_steer;
            camera->steer_target = row->steer;
            blend_started = 0; /* Retail updates the idle blend on its first frame. */
        }
    }

    /* Mode 0 ignores orbit callbacks (0x4454c0–0x4454f8), including
     * the frame that completes the blend (0x44ceeb–0x44d0e9). */
    const int blending = camera->elapsed < camera->duration;
    if (!blend_started && blending) camera->elapsed += dt;
    if (camera->idle_armed) {
        camera->yaw_elapsed += dt;
        float t = camera->yaw_duration > 0 && camera->yaw_elapsed < camera->yaw_duration
            ? camera->yaw_elapsed / camera->yaw_duration : 1;
        /* 0x4d8adb–0x4d8af5 stores the interpolated yaw before the
         * single wrap shared with manual input at 0x4d8b2a–0x4d8b6e. */
        camera->lot_yaw = camera->yaw_start + t * camera->yaw_arc;
        camera->lot_steer = camera->steer_start + t * (camera->steer_target - camera->steer_start);
    }
    /* 0x4d8b2a–0x4d8b6e also corrects yaw on frames without mouse input. */
    if (lot && !(activity && input.middle_held))
        camera->lot_yaw = fe_showroom_spin_yaw(camera->lot_yaw, 0, dt);
    if (camera->elapsed >= camera->duration) {
        camera->current = camera->end;
        if (lot && !base_changed && !blending) {
            /* 0x445565–0x44557c place eye XYZ at mover +0xa0..+0xa8.
             * 0x44ce1f–0x44cea1 integrates Y and Z; the enable byte
             * skips both clamps. 0x787120 is 0.1, giving 6 units/s
             * at full vertical orbit (0x44ce49–0x44ce5d). */
            camera->current.eye[1] -= (input.zoom_gate ? input.zoom_input : 0) * 30.0f * dt;
            camera->current.eye[2] += vertical * 6.0f * dt;
            if (!input.zoom_gate) {
                camera->current.eye[1] = fmaxf(-6.5f, fminf(-.1f, camera->current.eye[1]));
                camera->current.eye[2] = fmaxf(1.2f, fminf(5.2f, camera->current.eye[2]));
            }
            camera->end = camera->current;
        }
    } else {
        showroom_blend_pose(camera);
    }
}

ShopView fe_showroom_whole_view(int suv) {
    const FeShowroomPose pose = showroom_whole_pose(suv, 0);
    ShopView v = {.yaw = FE_SHOWROOM_YAW, .steer = FE_SHOWROOM_STEER, .fov = pose.fov};
    memcpy(v.eye, pose.eye, sizeof v.eye);
    memcpy(v.target, pose.target, sizeof v.target);
    return v;
}

void fe_showroom_camera_update_shop(FeShowroomCamera *camera, int suv, float steer, int part,
                                    const ShopView *view, float dt, FeShowroomLotInput input) {
    const FeShowroomPose whole = showroom_whole_pose(suv, 0);
    /* The travel formula divides by the frame delta. Retail ran it at 60 Hz;
     * a fixed step keeps the moves the same length at other rates. */
    const float step = 1.0f / 60.0f;
    if (!view) part = 0;
    if (!camera->shop) {
        /* A new room starts on its whole-car record (0x4eaec8-0x4eaf24). */
        const unsigned idle_row = camera->idle_row;
        *camera = (FeShowroomCamera){.initialized = 1, .shop = 1, .suv = suv, .idle_row = idle_row,
                                     .current = whole, .start = whole, .end = whole,
                                     .lot_yaw = FE_SHOWROOM_YAW, .lot_steer = steer};
    } else {
        camera->arrival += dt;
    }
    if (part && part != camera->part) {
        /* Entry 0x4c1d40: camera, yaw and steer share one time. */
        FeShowroomPose next = {.fov = view->fov};
        memcpy(next.eye, view->eye, sizeof next.eye);
        memcpy(next.target, view->target, sizeof next.target);
        showroom_begin_blend(camera, next, view->yaw - camera->lot_yaw, step, FE_SHOWROOM_PART_CAP);
        camera->yaw_elapsed = 0;
        camera->yaw_duration = camera->duration;
        camera->yaw_start = camera->lot_yaw;
        camera->yaw_arc = fe_showroom_yaw_arc(camera->lot_yaw, view->yaw);
        camera->steer_start = camera->lot_steer;
        camera->steer_target = view->steer;
    } else if (!part && (camera->part || suv != camera->suv)) {
        /* Exit 0x4c1fa0 moves the camera back and writes neither yaw nor steer. */
        showroom_begin_blend(camera, whole, 0, step, FE_SHOWROOM_MOVE_CAP);
    }
    camera->part = part;
    camera->suv = suv;

    camera->elapsed += dt;
    if (camera->elapsed >= camera->duration) camera->current = camera->end;
    else showroom_blend_pose(camera);

    /* 0x4d8a53: a part view runs the scripted turn (0x4d8a85-0x4d8b09), any
     * other view takes the manual spin. */
    if (part) {
        camera->yaw_elapsed += dt;
        float t = camera->yaw_elapsed < camera->yaw_duration ? camera->yaw_elapsed / camera->yaw_duration : 1;
        camera->lot_yaw = camera->yaw_start + t * camera->yaw_arc;
        camera->lot_steer = camera->steer_start + t * (camera->steer_target - camera->steer_start);
    }
    camera->lot_yaw = fe_showroom_spin_yaw(camera->lot_yaw,
                                           !part && input.middle_held ? input.middle_dx : 0, dt);
}

int fe_showroom_load_views(const char *root, ShopViews *out) {
    char path[1024];
    unsigned char *exe = NULL, *side = NULL;
    long exe_len = 0, side_len = 0;
    if (snprintf(path, sizeof path, "%s/speed2.exe", root) < (int)sizeof path) exe = n2_read_file(path, &exe_len);
    if (snprintf(path, sizeof path, "%s/shop_views.bin", root) < (int)sizeof path) side = n2_read_file(path, &side_len);
    int ok = shop_view_load(exe, exe ? (size_t)exe_len : 0, side, side ? (size_t)side_len : 0, out);
    fprintf(stderr, "shop views: %s\n", ok ? "retail presets" : "presets not readable, using our own");
    free(exe);
    free(side);
    return ok;
}

static int moving_panel(const FeShowroomLook *look,const unsigned char *geometry,long len,
                        const N2Mesh *mesh) {
    if(!look->moving_panels || !geometry)return -1;
    char name[64];
    n2_car_source_name(geometry,len,mesh,name);
    int panel=mesh->showroom_panel?mesh->showroom_panel-1:showroom_panel(name,look->split_hood);
    if(panel<0 && look->car_name && strstr(name,"_DOOR_PAN")) {
        /* Long car names can truncate the side out of the solid display name. */
        long off=mesh->car_source;
        uint32_t key=showroom_object_key(geometry,off,off+n2_u32(geometry+off-4));
        static const char *const side[]={"LEFT","RIGHT"};
        char model[64];
        for(int i=0;i<2;i++) {
            if(look->widebody>1)
                snprintf(model,sizeof model,"%s_KITW%02d_DOOR_PANEL_%s_A",look->car_name,look->widebody-1,side[i]);
            else
                snprintf(model,sizeof model,"%s_KIT00_DOOR_PANEL_%s_A",look->car_name,side[i]);
            if(key==cd_hash(model))panel=CAR_DOOR_LEFT+i;
        }
    }
    return panel>=0 && (look->moving_panels&(1u<<panel))?panel:-1;
}

/* A picture mirrored about the plane z = `height`, in the last sliver of the
 * depth range: whatever stands in the room covers it. */
static void mirrored_view(const float vp[16],float height,float out[16]) {
    const float sliver=.002f;
    float mirror[16];
    mat_trans(0,0,2*height,mirror);
    mirror[10]=-1;
    mat_mul(vp,mirror,out);
    for(int c=0;c<4;c++)out[4*c+2]=(1-sliver)*out[4*c+3]+sliver*out[4*c+2];
}

/* The floors and turntables of the shops carry the reflected world effect
 * (solid flag 0x40, chosen at 0x5c58cf). It adds the picture of the road
 * reflection pass times texture alpha times vertex alpha. GarageMain fills that
 * picture with the backdrop and the platform base mirrored at the floor
 * (0x4a7404, 0x4a7746) and the car mirrored at 0.15 m (0x630efb, 0x7f45a8). Here
 * the mirrored picture is drawn first and the floor blends over it, which gives
 * the same sum without a second target. */
enum { PASS_PLAIN, PASS_MIRRORED, PASS_OVER_MIRROR };

/* Hub position and steer of the wheel, the brake's own size, its outer side (authored towards -y) turned
 * out and its depth from the fitted wheel's marker. */
static void brake_transform(const float wheel[16],float outward,float out[16]) {
    float side=wheel[13]<0?-1.f:1.f;
    memcpy(out,wheel,16*sizeof *out);
    for(int c=0;c<3;c++) {
        float *v=out+4*c,n=sqrtf(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
        float sign=c==0?side:c==1?-1.f:1.f;
        if(n>1e-6f)for(int i=0;i<3;i++)v[i]*=sign/n;
    }
    out[13]+=side*outward;
}
static void draw_pass(FeShowroom *r,int pass,int width,const float projection[16],const float view[16],
                      const FeShowroomCamera *camera,float frame_seconds,
                      const N2Scene *car,const GpuMesh *gpu,int stock_wheel,int stock_rsx_preview,
                      int eclipse_preview,
                      const float wheel[4][16],float wheel_ride,const float bounds[6],const float paint[3],uint32_t paint_material,float paint_alpha,
                      const uint32_t *keys,const RhiTexture *textures,const char *alpha,
                      int ntextures,RhiTexture paint_atlas,RhiTexture vinyl,int headlights_on,
                      const unsigned char *geometry,long geometry_length,int headlight_flares,
                      int light_glow,int reflections,
                      const N2Scene *rims,const GpuMesh *rim_gpu,int rim_count,
                      RhiTexture rim_texture,int rim_mode,const FeShowroomLook *look) {
    UG2Params *p=r->program.p;p->uTex=0;p->uDecal=0;p->uSpec=0;p->uTextureAlpha=0;p->uSoft=0;
    p->uVista=0;p->uEnv=0;p->uCarModel=0;p->uPaintMask=0;p->uEnvCube=5;p->uEnvReady=reflections && r->environment.id?1:0;p->uFresnel=0;
    ug2_vec3(p->uEmissive,0,0,0);
    if(p->uEnvReady>0.5f)rhi_cmd_bind_texture(5,r->environment);
    const int mirrored=pass==PASS_MIRRORED;
    const float radians=(float)M_PI/180.0f;
    float vp[16],room_vp[16];
    float eye[3];memcpy(eye,camera->current.eye,sizeof eye);
    mat_mul(projection,view,vp);
    memcpy(room_vp,vp,sizeof room_vp);
    if(mirrored) {
        mirrored_view(room_vp,0,room_vp);
        mirrored_view(vp,.15f,vp);
        eye[2]=.3f-eye[2];
    }
    ug2_copy(p->uCamPos,eye,3);
    float identity[16];mat_trans(0,0,0,identity);ug2_copy(p->uModel,identity,16);
    ug2_copy(p->uMVP,room_vp,16);
    rhi_cmd_bind_pipeline(r->pipeline);
    /* Every turntable swings in with an arriving car; only then are the two
       others in sight (0x4a7494-0x4a75c4). */
    const int swings=camera->shop && !r->showroom && camera->arrival<FE_SHOWROOM_ARRIVAL;
    const int places=swings?3:1;
    float disc[3][16],disc_mvp[3][16];
    for(int k=0;k<places;k++) {
        float at[16];
        fe_showroom_disc_matrix(r->disc_center,k?0:fe_showroom_car_yaw(r->is_lot || camera->shop,camera->lot_yaw),at);
        fe_showroom_place_matrix(swings?camera->arrival:FE_SHOWROOM_ARRIVAL,k,at,disc[k]);
        mat_mul(room_vp,disc[k],disc_mvp[k]);
    }
    for(int i=0;i<r->scene.count;i++) {
        const N2Mesh *m=&r->scene.meshes[i];
        if(!strcmp(m->sname,"DISC02") || !strcmp(m->sname,"DISC03"))continue;
        if(!r->textures[i].id || m->texkey==0xb323bfb1u || m->texkey==0x17e5ebd2u)continue;
        /* Retail draws PLATFORMBASE only in its mirrored pass (0x4a770f). */
        const int base=!strcmp(m->sname,"PLATFORMBASE"), reflects=n2_world_reflective(m);
        if(!r->showroom && (mirrored?reflects:base))continue;
        const int turns=!r->showroom && !strcmp(m->sname,"DISC01");
        /* Shadows and light cards of the shops blend over the finished room. */
        if(!r->showroom && r->mode[i]>=N2_DRAW_BLEND)continue;
        /* The flat showroom subdisk uses the authored vertex colour
           directly in the world texture product. */
        const int painted_disc=m->texkey==0xeb977660u;
        p->uUseTex=1;
        if(!r->showroom) {
            /* Retail's room material: 2 x texture x vertex colour. */
            const float gain=m->vcol?2.f:1.f;
            ug2_vec3(p->uColor,gain,gain,gain);p->uVColor=m->vcol?2:0;
        } else {
            if(painted_disc)ug2_vec3(p->uColor,1,1,1);
            else if(!strcmp(m->sname,"DISC01"))ug2_vec3(p->uColor,1.0f,.95f,.85f);
            else ug2_vec3(p->uColor,.55f,.50f,.46f);
            p->uVColor=m->vcol?(painted_disc?2:1):0;
        }
        /* Floors and turntables carry a mask in alpha, not a cutout; testing
           it punches holes through them. */
        p->uAlphaTest=r->mode[i]!=N2_DRAW_OPAQUE;
        const int over=pass==PASS_OVER_MIRROR && reflects;
        if(over){p->uTextureAlpha=1;rhi_cmd_bind_pipeline(r->reflecting);}
        rhi_cmd_bind_texture(0,r->textures[i]);
        for(int k=0;k<(turns?places:1);k++) {
            ug2_copy(p->uModel,turns?disc[k]:identity,16);
            ug2_copy(p->uMVP,turns?disc_mvp[k]:room_vp,16);
            render_draw_gpumesh(r->gpu+i);
        }
        if(over){p->uTextureAlpha=0;rhi_cmd_bind_pipeline(r->pipeline);}
    }
    ug2_copy(p->uModel,identity,16);ug2_copy(p->uMVP,room_vp,16);
    /* Flare cards add light; drawing their dark RGB as opaque makes black cones. */
    rhi_cmd_bind_pipeline(r->additive);p->uTextureAlpha=1;p->uVColor=0;p->uAlphaTest=0;
    ug2_vec3(p->uColor,1,1,1);
    for(int i=0;i<r->scene.count;i++)if(r->scene.meshes[i].texkey==0x17e5ebd2u && r->textures[i].id) {
        rhi_cmd_bind_texture(0,r->textures[i]);render_draw_gpumesh(r->gpu+i);
    }
    if(!r->showroom)for(int i=0;i<r->scene.count;i++) {
        const N2Mesh *m=&r->scene.meshes[i];
        if(r->mode[i]<N2_DRAW_BLEND || strcmp(m->sname,"BACKDROP") || !r->textures[i].id || m->texkey==0x17e5ebd2u)continue;
        const float gain=m->vcol?2.f:1.f;
        ug2_vec3(p->uColor,gain,gain,gain);p->uVColor=m->vcol?2:0;
        rhi_cmd_bind_pipeline(r->mode[i]==N2_DRAW_ADD?r->additive:r->contact);
        rhi_cmd_bind_texture(0,r->textures[i]);render_draw_gpumesh(r->gpu+i);
    }
    p->uVColor=0;
    p->uTextureAlpha=0;rhi_cmd_bind_pipeline(r->pipeline);
    if(car && gpu && car->count) {
        float model[16],mvp[16],wheel_model[16],wheel_mvp[16];
        const float *pos=r->disc_center;const float up[3]={0,0,1};
        /* Geometry-based placement is a fallback when no fitted record exists.
           The normal fitted rest pose is applied below. */
        const int custom_rims=rims && rim_gpu && rim_count>0 && rims->count==rim_count;
        float face_angle=look->spinner_degrees?wheel_spinner_room(look->spinner_degrees,look->spinner_hold):0;
        const N2Scene *wheel_scene=custom_rims?rims:car;
        /* bounds[2] is the shell's lowest point in body space, which is what the
           world pass calls the body floor; bounds[4] is a lateral half-width. */
        float body_bottom=isfinite(bounds[2])?bounds[2]:0.f;
        float body_ride=fe_showroom_body_ride(wheel_ride,body_bottom,0.02f);
        float lowest=fe_showroom_tyre_lowest(wheel_scene,custom_rims?-1:stock_wheel,wheel);
        FeShowroomStance stance=fe_showroom_stance(body_ride,wheel_ride,body_bottom,lowest);
        float heading=fe_showroom_car_yaw(r->is_lot || camera->shop,camera->lot_yaw)*radians;
        float car_pos[3]={pos[0],pos[1],pos[2]};
        if(camera->shop && !r->showroom){
            float arrival[2];
            fe_showroom_arrival(camera->arrival,hypotf(pos[0],pos[1]),arrival);
            car_pos[0]+=arrival[0];
            car_pos[1]+=arrival[1];
        }
        float body_height=stance.body;
        float parked[4][16];
        const int captured_pose=(stock_rsx_preview || eclipse_preview) &&
            !r->is_lot && !custom_rims && stock_wheel>=0;
        if (r->is_lot || (camera->shop && !captured_pose)) {
            /* 0x4a6fc3 applies the front steer before the hub translation. */
            memcpy(parked, wheel, sizeof parked);
            for (int k = 0; k < 2; k++)
                fe_showroom_steer_wheel(wheel[k],camera->lot_steer*radians,parked[k]);
            wheel = (const float (*)[16])parked;
        } else if(captured_pose){
            /* Direct GarageMain body transform. Its wheel translations are the outer faces with the
               front wheels steered 30 degrees, which the car record already gives. */
            car_pos[0]=eclipse_preview?.01207781f:-.011558056f;
            car_pos[1]=eclipse_preview?5.4445904f:5.4203216f;
            if(eclipse_preview){
                /* The retail slot transform supplies absolute scene heights. */
                car_pos[2]=0;
                body_height=.3084f;
                stance.wheels=.4784f;
            }else if(!look->fitted_valid){
                body_height=stance.wheels-.12f;
            }
            float front_steer=camera->shop?camera->lot_steer*radians:.523567f;
            for(int k=0;k<4;k++){
                if(k<2)fe_showroom_steer_wheel(wheel[k],front_steer,parked[k]);
                else memcpy(parked[k],wheel[k],sizeof parked[k]);
                if(eclipse_preview)parked[k][14]=k<2?.01f:0;
            }
            wheel=(const float (*)[16])parked;
        }
        if (look->fitted_valid) {
            /* The rest pose is in absolute scene coordinates. The wheels use
               their fitted mounts relative to the level body, not tyre contact. */
            body_height=fe_showroom_fitted_body_z(look->fitted_radius,look->fitted_mount_z);
            stance.wheels=body_height;
            car_pos[2]=0;
            if(wheel!=(const float (*)[16])parked)memcpy(parked,wheel,sizeof parked);
            for(int k=0;k<4;k++)parked[k][14]=look->fitted_mount_z[k];
            wheel=(const float (*)[16])parked;
        }
        if(!r->started){
            r->started=1;
            fprintf(stderr,"showroom: body %.3f wheel %.3f disc %.3f tyre %.3f %s\n",
                    body_height,stance.wheels,pos[2],lowest,
                    look->fitted_valid?"fitted pose":
                    captured_pose?"captured pose":"geometry fallback");
        }
        float body_up[3]={0,0,1},raised[4][16];
        if(look->hydraulics || r->hydraulics.level ||
           r->hydraulics.corner[0] || r->hydraulics.corner[1] ||
           r->hydraulics.corner[2] || r->hydraulics.corner[3]) {
            float lift[4];
            body_height+=showroom_hydraulics_step(&r->hydraulics,look->hydraulics,
                                                  look->suspension,mirrored?0:frame_seconds,lift);
            showroom_hydraulic_up(&r->hydraulics,wheel,heading,body_up);
            memcpy(raised,wheel,sizeof raised);
            for(int i=0;i<4;i++)raised[i][14]+=lift[i];
            wheel=(const float (*)[16])raised;
        }
        mat_car(car_pos,heading,body_up,0.f,model);
        model[14]+=body_height;
        r->car_height=model[14];
        mat_mul(vp,model,mvp);
        float panel_model[CAR_PANEL_COUNT][16],panel_mvp[CAR_PANEL_COUNT][16];
        for(int i=0;i<CAR_PANEL_COUNT;i++)if(look->moving_panels&(1u<<i)) {
            mat_mul(model,look->panel[i],panel_model[i]);
            mat_mul(vp,panel_model[i],panel_mvp[i]);
        }
        int mesh_panel[car->count];
        for(int i=0;i<car->count;i++)
            mesh_panel[i]=moving_panel(look,geometry,geometry_length,car->meshes+i);
        mat_car(car_pos,heading,up,stance.wheels,wheel_model);mat_mul(vp,wheel_model,wheel_mvp);
        /* Soft contact under the body and each tyre; world sun projection is
           inappropriate for the stationary, overhead-lit front-end scene. */
        if(!mirrored) {
        float plane[16];mat_car(car_pos,heading,up,pos[2]-car_pos[2]+.008f,plane);
        rhi_cmd_bind_pipeline(r->contact);p->uSoft=1;
        float bw=fmaxf(.5f,bounds[4]-bounds[1]);
        float bl=fmaxf(1.f,bounds[3]-bounds[0]);
        contact_quad(r,p,vp,plane,(bounds[0]+bounds[3])*.5f,
                     (bounds[1]+bounds[4])*.5f,bl*.92f,bw*.95f,.62f);
        for(int k=0;k<4;k++)contact_quad(r,p,vp,plane,wheel[k][12],wheel[k][13],.45f,.30f,.85f);
        p->uSoft=0;
        if(look->neon_enabled && geometry) {
            /* The three angular frequencies share this period. */
            r->neon_time=fmodf(r->neon_time+frame_seconds,20.f*(float)M_PI);
            draw_neon_floor(r,look,vp,plane,bounds);
        }
        }
        p->uVista=1;rhi_cmd_bind_pipeline(r->pipeline);
        ug2_copy(p->uModel,model,16);
        for(int i=0;i<car->count;i++) {
            const N2Mesh *m=&car->meshes[i];int c=gpu[i].cat;
            if(m->car_mount==N2_MOUNT_WHEEL && (custom_rims || stock_wheel<0 || m->tierid!=car->meshes[stock_wheel].tierid))continue;
            float aux_rim_tint=p->uRimTint, aux_vista=p->uVista;
            int brake=m->car_mount==N2_MOUNT_FRONT_BRAKE || m->car_mount==N2_MOUNT_REAR_BRAKE;
            const CdPaint *aux=car_aux_paint_select(&look->aux,gpu[i].car_material,brake,
                                                    m->car_part==N2_PART_ENGINE+1);
            if(n2_lamp_clear_cover(c,gpu[i].car_material))continue;
            if(r->light_set && (c==N2_CAR_GLASS || (r->window.id && gpu[i].car_material==N2_MAT_WINDOWMASK)))continue;   /* blended pass below */
            RhiTexture tex={0};int has_alpha=0;
            for(int j=0;j<ntextures;j++)if(keys[j]==gpu[i].texkey){tex=textures[j];has_alpha=alpha[j];break;}
            /* In shops, textured stock decals are drawn over the body below.
               Keep the existing showroom and mirrored passes unchanged. */
            if(!r->showroom && !mirrored && m->car_mount!=N2_MOUNT_WHEEL && tex.id &&
               n2_car_blended_decal(c,gpu[i].car_material))continue;
            int body=c==N2_CAR_BODY || c==N2_CAR_MISC;
            int dark=n2_car_dark_trim(gpu[i].car_material), metal=n2_car_metal_trim(gpu[i].car_material);
            const CdPaint *part_paint=m->car_part && m->car_part<=N2_PART_COUNT ?
                look->part[m->car_part-1] : NULL;
            if(m->car_part==FE_SHOWROOM_MIRROR_PART ||
               (look->mirror_paint && geometry && fe_showroom_stock_mirror(geometry,geometry_length,m)))
                part_paint=look->mirror_paint;
            int stock_rim=m->car_mount==N2_MOUNT_WHEEL && n2_car_rim_metal(gpu[i].car_material);
            if(stock_rim)part_paint=look->rim;
            int atlas_paint = !tex.id && !part_paint && paint_atlas.id &&
                              gpu[i].car_material == N2_MAT_CARSKIN;
            if(atlas_paint)tex=paint_atlas;
            p->uPaintMask=atlas_paint;
            if(body && !tex.id && !dark && !metal && vinyl.id){tex=vinyl;has_alpha=1;}
            p->uUseTex=tex.id?1:0;p->uVColor=0;p->uAlphaTest=0;
            /* Disc and caliper are flat cutout pictures, as in render_wheel_mesh. */
            if(brake && tex.id)p->uAlphaTest=(gpu[i].draw_mode?gpu[i].draw_mode==N2_DRAW_CUTOUT:has_alpha)?1:0;
            p->uDecal=body && tex.id && has_alpha && !dark && !metal;
            p->uSpec=body && !dark ? .65f : 0;
            p->uEnv=c==N2_CAR_GLASS?1.5f:metal?1.0f:(body && !dark)?.62f:
                    (c==N2_CAR_LIGHT || c==N2_CAR_BRAKELIGHT)?.85f:0;
            int emitter=c==N2_CAR_LIGHT && headlights_on && n2_headlight_emitter(car,i);
            if(emitter)ug2_vec3(p->uEmissive,.65f,.61f,.54f);
            else ug2_vec3(p->uEmissive,0,0,0);
            if(tex.id)rhi_cmd_bind_texture(0,tex);
            if(atlas_paint)ug2_vec3(p->uColor,1,1,1);
            else if(body && dark)ug2_vec3(p->uColor,.045f,.047f,.05f);
            else if(body && metal)ug2_vec3(p->uColor,.45f,.46f,.48f);
            else if(body)ug2_vec3(p->uColor,paint[0],paint[1],paint[2]);
            else if(c==N2_CAR_GLASS)ug2_vec3(p->uColor,.04f,.05f,.06f);
            else if(emitter)ug2_vec3(p->uColor,.10f,.098f,.09f);
            else ug2_vec3(p->uColor,.35f,.35f,.35f);
            /* The paint replacement at 0x6231a8 targets CARSKIN. Other
               ranges keep their own light material and diffuse texture. */
            uint32_t mat=gpu[i].car_material;
            int painted=mat==N2_MAT_CARSKIN;
            if(!painted && !stock_rim)part_paint=NULL;
            if(aux)part_paint=aux;
            if(part_paint){
                ug2_vec3(p->uColor,part_paint->rgb[0]/255.f,part_paint->rgb[1]/255.f,part_paint->rgb[2]/255.f);
                p->uDecal=0;
                p->uAlpha=part_paint->gloss/255.f;
                if(part_paint->material && (!stock_rim || cl_find_material(&r->light,part_paint->material)))
                    mat=part_paint->material;
                painted=1;
            }
            /* The synthetic paint base carries GLOSS, just like the atlas fill at 0x61204f.
               A separate decal texture supplies RGB coverage only. */
            if(!part_paint){
                p->uAlpha=painted?paint_alpha:1;
                if(painted && paint_material)mat=paint_material;
            }
            if(r->light_set && cl_find_material(&r->light,mat) && !painted){
                p->uDecal=0;
                ug2_vec3(p->uColor,1,1,1);
            }
            if(brake || m->car_mount==N2_MOUNT_WHEEL) {
                if(stock_rim && part_paint)p->uVista=0; /* modulate the texture in the fallback shader too */
                int first=brake && m->car_mount==N2_MOUNT_REAR_BRAKE?2:0;
                int end=brake?first+2:4;
                for(int k=first;k<end;k++){
                    float wm[16],world[16],hub[16];
                    if(brake)brake_transform(wheel[k],look->wheel_brake,hub);else memcpy(hub,wheel[k],sizeof hub);
                    mat_mul(wheel_mvp,hub,wm);
                    mat_mul(wheel_model,hub,world);ug2_copy(p->uMVP,wm,16);
                    ug2_copy(p->uModel,world,16);car_light_setup(r,p,view,world,eye,mat,gpu[i].car_material_flags);
                    if(aux){car_aux_paint_apply(p,aux); if(p->uCarModel<.5f)p->uVista=0;}
                    render_draw_gpumesh(gpu+i);
                }
            } else {
                int panel=mesh_panel[i];
                const float *world=panel<0?model:panel_model[panel];
                ug2_copy(p->uModel,world,16);
                ug2_copy(p->uMVP,panel<0?mvp:panel_mvp[panel],16);
                car_light_setup(r,p,view,world,eye,mat,gpu[i].car_material_flags);
                cl_audio_light_scale(p,m->car_audio_lit,look->trunk_open);
                if(aux){car_aux_paint_apply(p,aux); if(p->uCarModel<.5f)p->uVista=0;}
                render_draw_gpumesh(gpu+i);
            }
            p->uCarModel=0;
            if(aux)p->uRimTint=aux_rim_tint;
            p->uVista=aux_vista;
        }
        ug2_vec3(p->uEmissive,0,0,0);
        p->uPaintMask=0;
        if(custom_rims) {
            float saved_vista=p->uVista;
            p->uVColor=0;p->uDecal=0;p->uSpec=.35f;p->uAlpha=1;
            float face[4][16];
            if(look->spinner_texture.id)
                for(int k=0;k<4;k++)wheel_spinner_matrix(face[k],wheel[k],k&1,1,0,face_angle);
            for(int i=0;i<rim_count;i++) {
                int spinning=look->spinner_texture.id && i>=look->spinner_first;
                RhiTexture texture=spinning?look->spinner_texture:rim_texture;
                p->uAlphaTest=(spinning?look->spinner_mode:rim_mode)==N2_DRAW_CUTOUT;
                p->uUseTex=texture.id?1:0;
                if(texture.id)rhi_cmd_bind_texture(0,texture);
                uint32_t material=rim_gpu[i].car_material;
                const CdPaint *rim_paint=spinning?look->spinner_paint:look->rim;
                p->uVista=saved_vista;
                p->uAlpha=1;
                ug2_vec3(p->uColor,1,1,1);
                if(rim_paint && (spinning || n2_car_rim_metal(material))){
                    if(!spinning){p->uVista=0;p->uAlpha=rim_paint->gloss/255.f;}
                    ug2_vec3(p->uColor,rim_paint->rgb[0]/255.f,rim_paint->rgb[1]/255.f,rim_paint->rgb[2]/255.f);
                    if(rim_paint->material && (spinning || cl_find_material(&r->light,rim_paint->material)))
                        material=rim_paint->material;
                }
                for(int k=0;k<4;k++) {
                    const float *hub=spinning?face[k]:wheel[k];
                    float wm[16],world[16];mat_mul(wheel_mvp,hub,wm);
                    mat_mul(wheel_model,hub,world);ug2_copy(p->uMVP,wm,16);
                    ug2_copy(p->uModel,world,16);
                    p->uEnv=n2_car_metal_trim(material)?1.0f:0;
                    car_light_setup(r,p,view,world,eye,material,rim_gpu[i].car_material_flags);
                    render_draw_gpumesh(rim_gpu+i);p->uCarModel=0;
                }
            }
            p->uVista=saved_vista;
            p->uAlpha=1;
        }
        if(!r->showroom && !mirrored) {
            UG2Params before_decals=*p;
            RhiStateSnapshot before_decal_state;
            rhi_cmd_save_state(&before_decal_state);
            rhi_cmd_bind_pipeline(r->contact);
            p->uSoft=0;p->uUseTex=1;p->uTextureAlpha=1;p->uAlpha=1;
            p->uDecal=0;p->uAlphaTest=0;p->uVColor=0;p->uPaintMask=0;
            p->uSpec=0;p->uEnv=0;p->uFresnel=0;
            ug2_vec3(p->uColor,1,1,1);ug2_vec3(p->uEmissive,0,0,0);
            for(int i=0;i<car->count;i++) {
                const N2Mesh *m=&car->meshes[i];
                if(!n2_car_blended_decal(gpu[i].cat,gpu[i].car_material))continue;
                if(m->car_mount==N2_MOUNT_WHEEL)continue;
                if(m->car_mount==N2_MOUNT_FRONT_BRAKE || m->car_mount==N2_MOUNT_REAR_BRAKE)continue;
                RhiTexture tex={0};
                for(int j=0;j<ntextures;j++)if(keys[j]==gpu[i].texkey){tex=textures[j];break;}
                if(!tex.id)continue;
                rhi_cmd_bind_texture(0,tex);
                int panel=mesh_panel[i];
                const float *world=panel<0?model:panel_model[panel];
                ug2_copy(p->uModel,world,16);
                ug2_copy(p->uMVP,panel<0?mvp:panel_mvp[panel],16);
                car_light_setup(r,p,view,world,eye,gpu[i].car_material,gpu[i].car_material_flags);
                cl_audio_light_scale(p,m->car_audio_lit,look->trunk_open);
                render_draw_gpumesh(gpu+i);p->uCarModel=0;
            }
            *p=before_decals;
            rhi_cmd_restore_state(&before_decal_state);
        }
        if(mirrored)return;   /* its glass, neon and decals are too faint to see */
        if(look->neon_enabled && geometry)
            draw_neon_strips(r,look,car,geometry,geometry_length,model,view,vp,eye,camera->current.fov);
        p->uVista=1;
        /* Clear lamp covers are blended after their housings and bulbs, as in
           the normal car pass; opaque covers would hide the illuminated lens. */
        int order[car->count];
        int count=render_car_glass_order_panels(car,mvp,mesh_panel,
            (const float (*)[16])panel_mvp,order);
        if(r->light_set && r->window.id)for(int i=0;i<car->count;i++)
            if(gpu[i].car_material==N2_MAT_WINDOWMASK && gpu[i].cat!=N2_CAR_GLASS)
                order[count++]=i;
        rhi_cmd_bind_pipeline(r->contact);p->uSoft=0;p->uUseTex=0;p->uDecal=0;
        p->uVColor=0;p->uSpec=.7f;p->uEnv=.9f;p->uFresnel=1;p->uAlpha=.22f;
        ug2_vec3(p->uColor,.30f,.32f,.34f);ug2_copy(p->uModel,model,16);ug2_copy(p->uMVP,mvp,16);
        if(r->light_set) {
            /* Retail: windows and clear covers are alpha blended with the same car shader; alpha is
               texture alpha times the material's facing-ramped diffuse alpha (CAR-FX.md, oD0.a). */
            float keep_ta=p->uTextureAlpha;p->uFresnel=0;p->uAlpha=1;p->uTextureAlpha=1;p->uSpec=0;p->uEnv=0;
            ug2_vec3(p->uColor,1,1,1);
            for(int j=0;j<count;j++) {
                int i=order[j],c=gpu[i].cat;
                const int window=c==N2_CAR_GLASS || (r->window.id && gpu[i].car_material==N2_MAT_WINDOWMASK);
                if(!window && !n2_lamp_clear_cover(c,gpu[i].car_material))continue;
                RhiTexture tex={0};int mode=N2_DRAW_BLEND;
                for(int k=0;k<ntextures;k++)if(keys[k]==gpu[i].texkey){
                    tex=textures[k];if(look->modes)mode=look->modes[k];break;}
                /* The sheet's own blend byte: lamp covers add their light, panes cover. */
                rhi_cmd_bind_pipeline(mode==N2_DRAW_ADD && r->lamp_cover.id?r->lamp_cover:
                                      r->glass.id?r->glass:r->contact);
                if(r->window.id && (gpu[i].car_material==N2_MAT_WINDOWMASK ||
                   (!tex.id && gpu[i].car_material==N2_MAT_WINDSHIELD)))tex=r->window;
                p->uUseTex=tex.id?1:0;if(tex.id)rhi_cmd_bind_texture(0,tex);
                uint32_t mat=gpu[i].car_material;
                if(mat==N2_MAT_WINDSHIELD && look->glass && cl_find_material(&r->light,look->glass))
                    mat=look->glass;
                if(!cl_find_material(&r->light,mat))mat=c==N2_CAR_GLASS?CL_HASH_WINDSHIELD:CL_HASH_DEFAULT;
                int panel=mesh_panel[i];
                const float *world=panel<0?model:panel_model[panel];
                ug2_copy(p->uModel,world,16);
                ug2_copy(p->uMVP,panel<0?mvp:panel_mvp[panel],16);
                car_light_setup(r,p,view,world,eye,mat,gpu[i].car_material_flags);
                render_draw_gpumesh(gpu+i);p->uCarModel=0;
            }
            p->uTextureAlpha=keep_ta;p->uUseTex=0;
        } else for(int j=0;j<count;j++) {
            int i=order[j];
            if(n2_lamp_clear_cover(gpu[i].cat,gpu[i].car_material))render_draw_gpumesh(gpu+i);
        }
        if(look->ndecal) {
            rhi_cmd_bind_pipeline(r->contact);
            p->uSoft=2;p->uAlpha=1;
            ug2_vec3(p->uColor,1,1,1);
            ug2_copy(p->uMVP,mvp,16);
            for(int i=0;i<look->ndecal;i++) {
                const GpuMesh *decal=look->decals+i;
                int panel=look->decal_scene?moving_panel(look,geometry,geometry_length,
                    look->decal_scene->meshes+i):-1;
                ug2_copy(p->uMVP,panel<0?mvp:panel_mvp[panel],16);
                for(int j=0;j<look->ntextures;j++)if(look->decal_keys[j]==decal->texkey){
                    rhi_cmd_bind_texture(0,look->decal_textures[j]);
                    render_draw_gpumesh(decal);
                    break;
                }
            }
            p->uSoft=0;
        }
        p->uFresnel=0;
        if(light_glow && (headlight_flares || look->bulb_preview) && geometry)
            draw_lamp_flares(r,car,look,geometry,geometry_length,width,model,view,projection,vp,eye);
    }
}

int fe_showroom_draw(FeShowroom *r,int width,int height,
                     const FeShowroomCamera *camera,float frame_seconds,
                     const N2Scene *car,const GpuMesh *gpu,int stock_wheel,int stock_rsx_preview,
                     int eclipse_preview,
                     const float wheel[4][16],float wheel_ride,const float bounds[6],const float paint[3],uint32_t paint_material,float paint_alpha,
                     const uint32_t *keys,const RhiTexture *textures,const char *alpha,
                     int ntextures,RhiTexture paint_atlas,RhiTexture vinyl,RhiTexture restore_environment,int headlights_on,
                     const unsigned char *geometry,long geometry_length,int headlight_flares,
                     int light_glow,int reflections,
                     const N2Scene *rims,const GpuMesh *rim_gpu,int rim_count,
                     RhiTexture rim_texture,int rim_mode,const FeShowroomLook *look) {
    if(!r || width<=0 || height<=0)return 0;
    RhiStateSnapshot saved;rhi_cmd_save_state(&saved);
    rhi_cmd_set_viewport(0,0,width,height);
    rhi_cmd_clear_main((const float[4]){.005f,.005f,.006f,1},1);
    float projection[16],view[16];
    const FeShowroomPose *pose = &camera->current;
    const float *eye = pose->eye, *target = pose->target;
    const float direction[3]={target[0]-eye[0],target[1]-eye[1],target[2]-eye[2]};
    const float aspect=(float)width/height;
    const float radians=(float)M_PI/180.0f;
    /* Stock PC angle scaling at 0x5c7f79 and the existing WidescreenFix
     * projection for the shared menu showroom. */
    const float pc_x = pose->fov * radians * 1.1f;
    const float pc_y = pc_x / (aspect * .86956525f);
    const float wide_x = 2.0f * atanf(1.0f / 3.1534307f) * (pose->fov / 32.0f);
    const float wide_y = 2.0f * atanf(1.0f / 3.8433506f) * (pose->fov / 32.0f);
    const float mix = pose->projection_mix;
    const float scale_x = (pose->fov == 32.0f ? 3.1534307f : 1.0f / tanf(wide_x * .5f)) *
        (4.0f/3.0f) / aspect;
    mat_persp(pc_y,aspect,.5f,15000.0f,projection);
    projection[0] = (1.0f - mix) * scale_x + mix / tanf(pc_x * .5f);
    const float scale_y = pose->fov == 32.0f ? 3.8433506f : 1.0f / tanf(wide_y * .5f);
    projection[5] = (1.0f - mix) * scale_y + mix * projection[5];
    mat_lookat(eye,direction,view);
    /* The lot's frame has no such pass (retail capture). */
    const int mirror=look->floor_reflections && !r->showroom && !r->is_lot && r->reflecting.id;
    if(mirror)
        draw_pass(r,PASS_MIRRORED,width,projection,view,camera,frame_seconds,car,gpu,stock_wheel,stock_rsx_preview,
                  eclipse_preview,wheel,wheel_ride,bounds,paint,paint_material,paint_alpha,keys,textures,alpha,
                  ntextures,paint_atlas,vinyl,headlights_on,geometry,geometry_length,headlight_flares,
                  light_glow,reflections,rims,rim_gpu,rim_count,rim_texture,rim_mode,look);
    draw_pass(r,mirror?PASS_OVER_MIRROR:PASS_PLAIN,width,projection,view,camera,frame_seconds,car,gpu,stock_wheel,stock_rsx_preview,
                  eclipse_preview,wheel,wheel_ride,bounds,paint,paint_material,paint_alpha,keys,textures,alpha,
                  ntextures,paint_atlas,vinyl,headlights_on,geometry,geometry_length,headlight_flares,
                  light_glow,reflections,rims,rim_gpu,rim_count,rim_texture,rim_mode,look);
    UG2Params *p=r->program.p;
    if(light_glow && r->car_effects) draw_showroom_glow(r,width,height);
    else room_shared.glow_streak_valid=0;
    /* Cube bindings are not included in the RHI snapshot. Restore the
       gameplay probe explicitly so the next world pass keeps its own cube. */
    if(p->uEnvReady>0.5f && restore_environment.id)rhi_cmd_bind_texture(5,restore_environment);
    rhi_cmd_restore_state(&saved);return 1;
}

FeShowroom *fe_showroom_slot_set(FeShowroomSlot *slot, const char *root, const char *file) {
    if(file && !strcmp(slot->file,file))return slot->room;   /* a missing file is not retried */
    fe_showroom_free(slot->room);
    slot->room=NULL;slot->file[0]=0;
    if(file) {
        snprintf(slot->file,sizeof slot->file,"%s",file);
        slot->room=fe_showroom_load_platform(root,file);
        if(!slot->room)fprintf(stderr,"showroom: no room %s\n",file);
    }
    return slot->room;
}

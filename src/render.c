/* render.c — OpenUG2 Renderer module implementation. Everything here was
 * extracted verbatim from the original monolithic main.c; the parsing logic
 * (nfsu2.h) is untouched ground truth. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <limits.h>
#include <stddef.h>   /* offsetof */
#include <zlib.h>   /* screenshot PNG (dev only) */

#include "render.h"
#include "tex_override.h"
#include "car_lamp_flares.h"
#include "street_flares.h"
#include "street_flare_math.h"
#include "generated_shaders.h"   /* src/shaders/: make-embedded byte arrays */
#include <stdlib.h>

/* The world and car pipelines of a shader, for helpers that only get the
 * RProg (pipelines_of, below). */
typedef struct { uint32_t shader; UG2WorldPipelines world; UG2CarPipelines car;
                 UG2EffectPipelines effect; UG2OverlayPipelines overlay; } ShaderPipelines;
static const ShaderPipelines *pipelines_of(const RProg *r);
static RhiPipelineDesc car_pipeline(const RProg *r, RhiCullMode cull, int depth_write,
                                    int blend, RhiBlendFactor dst);
static RhiPipelineDesc world_pipeline_desc(RhiShader shader);   /* below */
static void pipelines_forget(RhiShader shader);                  /* below */

/* World glows use world coordinates, never the preceding car/smoke matrix.
   Additive fog fades to black so sprite rectangles cannot add fog colour. */
int render_world_glows(const RProg *r,const N2Batch *batches,int count,
                        const float mvp[16]) {
    float fog[3];ug2_copy(fog, r->p->uFogColor, 3);
    render_model(r,NULL);
    ug2_copy(r->p->uMVP, mvp, 16);
    r->p->uAlpha = 1;r->p->uSoft = 0;
    ug2_vec3(r->p->uFogColor, 0, 0, 0);
    RhiStateSnapshot saved; rhi_cmd_save_state(&saved);
    rhi_cmd_bind_pipeline(pipelines_of(r)->world.add);   /* additive, depth tested, no write */
    int draws=0;
    float saved_vcolor=r->p->uVColor;
    for(int i=0;i<count;i++) {
        const N2Batch *b=&batches[i];
        if(b->unresolved || b->scenery_hidden&SCV_MAIN)continue; /* no texture-backed flare mask available */
        r->p->uUnlit = b->tex.id?0:1;
        r->p->uUseTex = b->tex.id?1:0;
        r->p->uEmissiveTex = b->tex.id?1:0;
        r->p->uVColor = 4.0f;   /* authored vertex colour and alpha tint the sheet; ignoring them drew every neon white and every lamp cone a hard-edged slab */
        ug2_vec3(r->p->uColor, 1, b->tex.id?1:.85f, b->tex.id?1:.5f);
        /* Glow UVs overshoot 0..1: repeat tiled the sheet into stray squares. Clamp for this
           draw only; the texture's sampler is restored so non-glow users of the key are unchanged. */
        RhiSampler keep={0};
        if(b->tex.id){
            const RhiSamplerDesc *cur=rhi_sampler_desc(rhi_texture_sampler(b->tex));
            if(cur && (cur->wrap_u!=RHI_WRAP_CLAMP || cur->wrap_v!=RHI_WRAP_CLAMP)){
                RhiSamplerDesc d=*cur; d.wrap_u=d.wrap_v=RHI_WRAP_CLAMP;
                keep=rhi_texture_sampler(b->tex);
                rhi_texture_set_sampler(b->tex,rhi_sampler_create(&d));
            }
        }
        rhi_cmd_bind_texture(0,b->tex);
        draws+=render_draw_batch_view(b,SCV_MAIN);
        if(keep.id)rhi_texture_set_sampler(b->tex,keep);
    }
    ug2_copy(r->p->uFogColor, fog, 3);
    r->p->uEmissiveTex = 0;r->p->uUnlit = 0;r->p->uVColor = saved_vcolor;
    rhi_cmd_restore_state(&saved);
    return draws;
}

/* District flares, all in one draw: each sprite's corners, colour and strength are
 * written to a streamed buffer, so 700+ city lights cost one call instead of one
 * each (2 ms of CPU on an Intel HD 520). The sprite maths is unchanged. */
static GpuMesh g_flares;
static int g_flare_cap;
static int flare_mesh_reserve(int count) {
    if (count <= g_flare_cap) return 1;
    int cap = g_flare_cap ? g_flare_cap : 256;
    while (cap < count) cap *= 2;
    if (cap > 16383) cap = 16383;   /* 16-bit indices: four vertices a sprite */
    if (count > cap) return 0;
    uint16_t *index = (uint16_t *)malloc((size_t)cap * 6 * sizeof *index);
    float *normal = (float *)malloc((size_t)cap * 4 * 3 * sizeof *normal);
    if (!index || !normal) { free(index); free(normal); return 0; }
    for (int i = 0; i < cap; i++) {
        uint16_t v = (uint16_t)(i * 4);
        uint16_t q[6] = { v, (uint16_t)(v+1), (uint16_t)(v+2), v, (uint16_t)(v+2), (uint16_t)(v+3) };
        memcpy(index + i * 6, q, sizeof q);
        for (int k = 0; k < 4; k++) { float *n = normal + (i * 4 + k) * 3; n[0] = 0; n[1] = 0; n[2] = 1; }
    }
    rhi_buffer_destroy(g_flares.vbo); rhi_buffer_destroy(g_flares.nbo);
    rhi_buffer_destroy(g_flares.cbo); rhi_buffer_destroy(g_flares.ibo);
    g_flares.vbo = rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX, RHI_UPDATE_STREAM, (size_t)cap*4*5*sizeof(float), NULL});
    g_flares.cbo = rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX, RHI_UPDATE_STREAM, (size_t)cap*4*4, NULL});
    g_flares.nbo = rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX, RHI_UPDATE_STATIC, (size_t)cap*4*3*sizeof(float), normal});
    g_flares.ibo = rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_INDEX, RHI_UPDATE_STATIC, (size_t)cap*6*sizeof(uint16_t), index});
    free(index); free(normal);
    g_flare_cap = g_flares.vbo.id && g_flares.cbo.id && g_flares.nbo.id && g_flares.ibo.id ? cap : 0;
    return g_flare_cap >= count;
}

/* After upstream OpenUG2's render_sprites (93a1aa2a); shares the flares' streamed quads. */
int render_sprites(const RProg *r,const RenderSprite *s,const RenderSpriteBatch *batches,int count,
                   const float mvp[16]) {
    static float vertex[RENDER_SPRITES_MAX*20];
    static unsigned char colour[RENDER_SPRITES_MAX*16];
    int n = 0, draws = 0;
    for (int b = 0; b < count; b++) if (batches[b].first + batches[b].count > n) n = batches[b].first + batches[b].count;
    if (n <= 0 || n > RENDER_SPRITES_MAX || !flare_mesh_reserve(n)) return 0;
    for (int i = 0; i < n; i++) render_sprite_quad(&s[i], vertex + i * 20, colour + i * 16);
    rhi_buffer_replace(g_flares.vbo, (size_t)n * 20 * sizeof(float), vertex);
    rhi_buffer_replace(g_flares.cbo, (size_t)n * 16, colour);
    UG2Params saved = *r->p;
    RhiStateSnapshot state; rhi_cmd_save_state(&state);
    render_model(r, NULL);
    ug2_copy(r->p->uMVP, mvp, 16);
    r->p->uUnlit = 0; r->p->uUseTex = 1; r->p->uSoft = 0; r->p->uVista = 0; r->p->uAlphaTest = 0;
    r->p->uEmissiveTex = 3; r->p->uVColor = 0; r->p->uAlpha = 1; r->p->uFogDensity = 0;
    ug2_vec3(r->p->uColor, 1, 1, 1);
    for (int b = 0; b < count; b++) {
        if (!batches[b].texture.id || batches[b].count <= 0) continue;
        rhi_cmd_bind_pipeline(batches[b].additive ? pipelines_of(r)->car.halo : pipelines_of(r)->car.glass);
        rhi_cmd_bind_texture(0, batches[b].texture);
        rhi_cmd_bind_vertex_buffer(0, g_flares.vbo, 0);
        rhi_cmd_bind_vertex_buffer(1, g_flares.nbo, 0);
        rhi_cmd_bind_vertex_buffer(2, g_flares.cbo, 0);
        rhi_cmd_bind_index_buffer(g_flares.ibo);
        rhi_cmd_draw_indexed((uint32_t)batches[b].count * 6, (uint32_t)batches[b].first * 6);
        draws++;
    }
    *r->p = saved;
    rhi_cmd_restore_state(&state);
    return draws;
}

int render_district_lights(const RProg *r, GpuMesh *quad, RhiTexture texture,
                           const N2LightSrc *lights, int nlights,
                           const float cam[3], const float look[3],
                           const float MVP[16], float viewdist,
                           float halo, float gain) {
    RProg rp = *r;
    int draws = 0;
    float *const scalar_loc[] = {&rp.p->uUnlit, &rp.p->uEmissiveTex, &rp.p->uUseTex,
                                &rp.p->uSoft, &rp.p->uAlpha};
    float scalars[5], color[3], fog_color[3], saved_mvp[16];
    for (int i=0; i<5; i++) scalars[i] = *scalar_loc[i];
    ug2_copy(color, rp.p->uColor, 3);
    ug2_copy(fog_color, rp.p->uFogColor, 3);
    ug2_copy(saved_mvp, rp.p->uMVP, 16);
    RhiStateSnapshot saved; rhi_cmd_save_state(&saved);
    float ll = sqrtf(look[0]*look[0] + look[1]*look[1] + look[2]*look[2]);
    if (ll < 1e-4f) ll = 1.0f;
    float ld[3] = {look[0]/ll, look[1]/ll, look[2]/ll};
    float rt[3] = {ld[1], -ld[0], 0};
    float rl = sqrtf(rt[0]*rt[0] + rt[1]*rt[1]);
    if (rl < 1e-4f) rl = 1.0f;
    rt[0] /= rl; rt[1] /= rl;
    float up[3] = {rt[1]*ld[2], -rt[0]*ld[2],
                   rt[0]*ld[1] - rt[1]*ld[0]};
    rhi_cmd_bind_pipeline(pipelines_of(r)->car.halo);   /* additive, depth tested, no write */
    rp.p->uUnlit = 0.0f; rp.p->uEmissiveTex = 1.0f;
    rp.p->uUseTex = 1.0f; rp.p->uSoft = 0.0f;
    /* Additive emission fades toward zero, not fog RGB: black sprite edges
       must add nothing even at long distance. The sky path is unaffected. */
    ug2_vec3(rp.p->uFogColor, 0.0f, 0.0f, 0.0f);
    rhi_cmd_bind_texture(0,texture);
    float maxd2 = viewdist * viewdist;
    int batched = flare_mesh_reserve(nlights);
    static float *vertex; static unsigned char *colour; static int stash;
    if (batched && stash < nlights) {
        float *v = (float *)realloc(vertex, (size_t)nlights * 4 * 5 * sizeof(float));
        unsigned char *c = (unsigned char *)realloc(colour, (size_t)nlights * 4 * 4);
        if (v) vertex = v;
        if (c) colour = c;
        batched = v && c;
        if (batched) stash = nlights;
    }
    float saved_vcolor = rp.p->uVColor;
    for (int i = 0; i < nlights; i++) {
        const N2LightSrc *light = &lights[i];
        float dx = light->pos[0]-cam[0], dy = light->pos[1]-cam[1],
              dz = light->pos[2]-cam[2];
        float d2 = dx*dx + dy*dy + dz*dz;
        if (d2 > maxd2) continue;
        float d = sqrtf(d2); if (d < 0.5f) d = 0.5f;
        /* r_in (10 m on the shipped records) is the light's influence radius,
           NOT a sprite size. Drawing the quad that large buries it in its own
           lamp post and intersects the ground and nearby walls, and the depth
           test then slices it into hard-edged polygons -- the "solid shapes"
           dotted around the night city. A flare is a camera-facing halo: keep
           it at a near-constant angular size, bounded by the authored radius. */
        float s = d * 0.070f * halo;
        float smax = (light->r_in > 1.0f ? light->r_in : 10.0f) * 0.35f * halo;
        if (s > smax) s = smax;
        if (s < 0.45f) s = 0.45f;
        /* Keep the halo at its authored fixture. Scaling this depth bias with
           sprite size pulled distant lights metres through nearby buildings. */
        float ox = -ld[0]*0.02f, oy = -ld[1]*0.02f, oz = -ld[2]*0.02f;
        /* Fade over the last quarter of the view range instead of popping. */
        float fade = (viewdist - d) / (viewdist * 0.25f);
        if (fade > 1.0f) fade = 1.0f; else if (fade < 0.0f) fade = 0.0f;
        float M[16] = {
            rt[0]*s,rt[1]*s,rt[2]*s,0,
            up[0]*s,up[1]*s,up[2]*s,0,
            0,0,1,0,
            light->pos[0]+ox-(rt[0]+up[0])*s*0.5f,
            light->pos[1]+oy-(rt[1]+up[1])*s*0.5f,
            light->pos[2]+oz-(rt[2]+up[2])*s*0.5f,1
        };
        float rgb[3] = { (float)( light->rgba        & 0xffu) / 255.0f,
                         (float)((light->rgba >> 8)  & 0xffu) / 255.0f,
                         (float)((light->rgba >> 16) & 0xffu) / 255.0f };
        float strength = (float)((light->rgba >> 24) & 0xffu) / 255.0f * gain * fade;
        if (strength > 1.0f) strength = 1.0f;
        if (batched) {
            if (strength <= 0.002f) continue;
            static const float corner[4][2] = { {0,0}, {1,0}, {1,1}, {0,1} };
            for (int k = 0; k < 4; k++) {
                float *p = vertex + (draws * 4 + k) * 5;
                for (int a = 0; a < 3; a++)
                    p[a] = M[12+a] + M[a]*corner[k][0] + M[4+a]*corner[k][1];
                p[3] = corner[k][0]; p[4] = corner[k][1];
                unsigned char *c = colour + (draws * 4 + k) * 4;
                for (int a = 0; a < 3; a++) c[a] = (unsigned char)(rgb[a] * 255.0f + .5f);
                c[3] = (unsigned char)(strength * 255.0f + .5f);
            }
            draws++;
            continue;
        }
        float LMVP[16]; mat_mul(MVP, M, LMVP);
        ug2_copy(rp.p->uMVP, LMVP, 16);
        ug2_vec3(rp.p->uColor, (float)( light->rgba        & 0xffu) / 255.0f, (float)((light->rgba >> 8)  & 0xffu) / 255.0f, (float)((light->rgba >> 16) & 0xffu) / 255.0f);
        float a = (float)((light->rgba >> 24) & 0xffu) / 255.0f * gain * fade;
        if (a > 1.0f) a = 1.0f;
        if (a <= 0.002f) continue;
        rp.p->uAlpha = a;
        render_draw_gpumesh(quad); draws++;
    }
    if (batched && draws > 0) {
        rhi_buffer_replace(g_flares.vbo, (size_t)draws * 4 * 5 * sizeof(float), vertex);
        rhi_buffer_replace(g_flares.cbo, (size_t)draws * 4 * 4, colour);
        g_flares.nidx = draws * 6;
        render_model(&rp, NULL);
        ug2_copy(rp.p->uMVP, MVP, 16);
        ug2_vec3(rp.p->uColor, 1.0f, 1.0f, 1.0f);
        rp.p->uAlpha = 1.0f; rp.p->uVColor = 3.0f;
        render_draw_gpumesh(&g_flares);
    }
    rp.p->uVColor = saved_vcolor;
    for (int i=0; i<5; i++) *scalar_loc[i] = scalars[i];
    ug2_copy(rp.p->uColor, color, 3);
    ug2_copy(rp.p->uFogColor, fog_color, 3);
    ug2_copy(rp.p->uMVP, saved_mvp, 16);
    rhi_cmd_restore_state(&saved);
    return draws;
}

int render_horizon_glow(const RProg *r, const HorizonGlow *glow, int count, const float eye[3], const float look[3],
                        const float mvp[16], const float projection[16], int width, int height) {
    enum { SIDE = HORIZON_GRID - 1, QUADS = SIDE * SIDE };
    static RhiTexture white; static float vertex[QUADS*20]; static unsigned char colour[QUADS*16];
    HorizonSpot spot[HORIZON_GLOWS];
    if (width <= 0 || height <= 0) return 0;
    int spots = horizon_glow_spots(glow, count, eye, look, mvp, width, height, spot), quads = 0;
    if (!spots) return 0;
    unsigned char at[HORIZON_GRID][HORIZON_GRID][4];
    float z[HORIZON_GRID];
    for (int j = 0; j < HORIZON_GRID; j++) {
        /* Convert the original 0.5..15000 m depth to the active projection. */
        const float away = .5f / (1 - horizon_row_depth(j) * (1 - .5f/15000));
        z[j] = fminf((projection[14] - projection[10] * away) / away, .99999f);
        int y = horizon_grid_sample(height, SIDE - j);
        for (int i = 0; i < HORIZON_GRID; i++)
            horizon_glow_at(spot, spots, horizon_grid_sample(width, i), y, .1f * j, at[j][i]);
    }
    for (int j = 0; j < SIDE; j++) for (int i = 0; i < SIDE; i++) {
        static const int corner[4][2] = {{0,0}, {1,0}, {1,1}, {0,1}};
        int seen = 0;
        for (int k = 0; k < 4; k++) seen |= at[j+corner[k][1]][i+corner[k][0]][3];
        if (!seen) continue;
        for (int k = 0; k < 4; k++) {
            int x = i + corner[k][0], y = j + corner[k][1]; float *p = vertex + (quads*4 + k) * 5;
            p[0] = 2.0f * (float)x / SIDE - 1; p[1] = 2.0f * (float)y / SIDE - 1; p[2] = z[y]; p[3] = p[4] = .5f;
            memcpy(colour + (quads*4 + k) * 4, at[y][x], 4);
        }
        quads++;
    }
    if (!quads || !flare_mesh_reserve(quads)) return 0;
    if (!white.id) { unsigned char one[3] = {255,255,255}; N2Tex t = {.w = 1, .h = 1, .rgb = one}; white = upload_tex(&t); }
    if (!white.id) return 0;
    rhi_buffer_replace(g_flares.vbo, (size_t)quads * 20 * sizeof(float), vertex);
    rhi_buffer_replace(g_flares.cbo, (size_t)quads * 16, colour);
    UG2Params saved = *r->p;
    RhiStateSnapshot state; rhi_cmd_save_state(&state);
    render_model(r, NULL);
    static const float identity[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    ug2_copy(r->p->uMVP, identity, 16);
    r->p->uUnlit = 0; r->p->uUseTex = 1; r->p->uSoft = 0; r->p->uVista = 0; r->p->uAlphaTest = 0;
    r->p->uEmissiveTex = 1; r->p->uVColor = 3; r->p->uAlpha = 1; r->p->uFogDensity = 0;
    ug2_vec3(r->p->uColor, 1, 1, 1); ug2_vec3(r->p->uFogColor, 0, 0, 0);
    rhi_cmd_bind_pipeline(pipelines_of(r)->car.halo);   /* additive, depth tested, no write */
    rhi_cmd_bind_texture(0, white);
    g_flares.nidx = quads * 6;
    render_draw_gpumesh(&g_flares);
    *r->p = saved;
    rhi_cmd_restore_state(&state);
    return 1;
}

/* One frame's deferred flares. The shared parameters are those of the first. */
#define FLARE_MAX 2048
static struct { float mvp[16], model[16], color[3], alpha; RhiTexture texture; } g_deferred[FLARE_MAX];
static UG2Params g_deferred_base;
static int g_deferred_count, g_defer;

void render_flares_begin(int on) { g_defer = on; g_deferred_count = 0; }
int render_flare_count(void) { return g_deferred_count; }

int render_flare_defer(const RProg *r, RhiTexture texture) {
    if (!g_defer || g_deferred_count >= FLARE_MAX) return 0;
    if (!g_deferred_count) g_deferred_base = *r->p;
    int n = g_deferred_count++;
    ug2_copy(g_deferred[n].mvp, r->p->uMVP, 16);
    ug2_copy(g_deferred[n].model, r->p->uModel, 16);
    ug2_copy(g_deferred[n].color, r->p->uColor, 3);
    g_deferred[n].alpha = r->p->uAlpha;
    g_deferred[n].texture = texture;
    return 1;
}

void render_flares_draw(const RProg *r, GpuMesh *quad, RhiPipeline halo) {
    if (!g_deferred_count) return;
    UG2Params saved = *r->p;
    *r->p = g_deferred_base;
    rhi_cmd_bind_pipeline(halo);
    for (int i = 0; i < g_deferred_count; i++) {
        ug2_copy(r->p->uMVP, g_deferred[i].mvp, 16);
        ug2_copy(r->p->uModel, g_deferred[i].model, 16);
        ug2_copy(r->p->uColor, g_deferred[i].color, 3);
        r->p->uAlpha = g_deferred[i].alpha;
        rhi_cmd_bind_texture(0, g_deferred[i].texture);
        render_draw_gpumesh(quad);
    }
    *r->p = saved;
}

/* Track flares (0x135102) through the retail builder 0x490920 in mode 0 with
 * the type 9 layer at 0x7f3b90: size 30..30 x depth scale (0.001..0.1), RGB
 * 110/100/75, doubled alpha 110, facing power 1, eye offset 4, texture index 2
 * (HEADLIGHTGLOW). Omnidirectional: the facing axis is the eye direction.
 * Matches the retail 6x6 head quads (alpha 0xdc) pulled 4 units toward the
 * camera in the night capture. The mode 2 streak quad is not drawn yet. */
static int render_street_flares_view(const RProg *r, GpuMesh *quad, RhiTexture texture,
                         const N2StreetFlare *flares, int nflares,
                         const float cam[3], const float look[3],
                         const float MVP[16], int width, int environment,
                         const float *view_right, const float *view_down) {
    static const CarLampLayer street = {0x3394fe62u, 30, 30, {110,100,75}, 110, 1.0f, 4.0f, .001f, .1f};
    RProg rp = *r;
    int draws = 0;
    float *const scalar_loc[] = {&rp.p->uUnlit, &rp.p->uEmissiveTex, &rp.p->uUseTex,
                                &rp.p->uSoft, &rp.p->uAlpha};
    float scalars[5], color[3], fog_color[3], saved_mvp[16];
    for (int i=0; i<5; i++) scalars[i] = *scalar_loc[i];
    ug2_copy(color, rp.p->uColor, 3);
    ug2_copy(fog_color, rp.p->uFogColor, 3);
    ug2_copy(saved_mvp, rp.p->uMVP, 16);
    RhiStateSnapshot saved; rhi_cmd_save_state(&saved);
    float ll = sqrtf(look[0]*look[0] + look[1]*look[1] + look[2]*look[2]);
    if (ll < 1e-4f) ll = 1.0f;
    float ld[3] = {look[0]/ll, look[1]/ll, look[2]/ll};
    float rt[3] = {ld[1], -ld[0], 0};
    float rl = sqrtf(rt[0]*rt[0] + rt[1]*rt[1]);
    if (rl < 1e-4f) rl = 1.0f;
    rt[0] /= rl; rt[1] /= rl;
    float down[3] = {-(rt[1]*ld[2]), rt[0]*ld[2], -(rt[0]*ld[1] - rt[1]*ld[0])};
    if (view_right && view_down) { memcpy(rt, view_right, sizeof rt); memcpy(down, view_down, sizeof down); }
    const float flare_depth = 256.0f / tanf(16.0f * (float)M_PI / 180.0f);
    rhi_cmd_bind_pipeline(pipelines_of(r)->car.halo);   /* additive, depth tested, no write */
    rp.p->uUnlit = 0.0f; rp.p->uEmissiveTex = 1.0f;
    rp.p->uUseTex = 1.0f; rp.p->uSoft = 0.0f;
    ug2_vec3(rp.p->uFogColor, 0.0f, 0.0f, 0.0f);
    rhi_cmd_bind_texture(0, texture);
    for (int i = 0; i < nflares; i++) {
        const N2StreetFlare *f = &flares[i];
        int mode = street_flare_mode(environment, f->type);
        if (mode < 0) continue;
        if (mode == 1) {
            N2Batch box = {0};
            for (int a=0; a<3; a++) { box.bbox_min[a]=f->pos[a]-2; box.bbox_max[a]=f->pos[a]+2; }
            if (!render_batch_in_view(&box, MVP)) continue;
        }
        float te[3] = {cam[0]-f->pos[0], cam[1]-f->pos[1], cam[2]-f->pos[2]};
        float d2 = te[0]*te[0] + te[1]*te[1] + te[2]*te[2];
        if (d2 >= (mode == 1 ? 4000.0f : 40000.0f) || d2 <= 1e-6f) continue;
        float vdepth = -(te[0]*ld[0] + te[1]*ld[1] + te[2]*ld[2]);
        if (vdepth <= 0.0f) continue;
        float d = sqrtf(d2), axis[3] = {te[0]/d, te[1]/d, te[2]/d};
        float cw = MVP[3]*f->pos[0]+MVP[7]*f->pos[1]+MVP[11]*f->pos[2]+MVP[15];
        float cz = MVP[2]*f->pos[0]+MVP[6]*f->pos[1]+MVP[10]*f->pos[2]+MVP[14];
        float ndc = cw > 1e-6f ? cz/cw*.5f+.5f : 0.0f;
        CarLampQuad q;
        if (!car_lamp_layer_quad_mode(&street, 1.0f, f->pos, axis, cam, rt, down, vdepth,
                                 ndc, width, flare_depth, mode, &q)) continue;
        float M[16] = {q.edge_u[0],q.edge_u[1],q.edge_u[2],0,
                       q.edge_v[0],q.edge_v[1],q.edge_v[2],0, 0,0,1,0,
                       q.origin[0],q.origin[1],q.origin[2],1};
        float LMVP[16]; mat_mul(MVP, M, LMVP);
        ug2_copy(rp.p->uMVP, LMVP, 16);
        ug2_vec3(rp.p->uColor, q.rgb[0], q.rgb[1], q.rgb[2]);
        rp.p->uAlpha = q.alpha;
        /* Main view only: captures and the mirror draw their own. */
        if (environment || !render_flare_defer(&rp, texture)) render_draw_gpumesh(quad);
        draws++;
    }
    for (int i=0; i<5; i++) *scalar_loc[i] = scalars[i];
    ug2_copy(rp.p->uColor, color, 3);
    ug2_copy(rp.p->uFogColor, fog_color, 3);
    ug2_copy(rp.p->uMVP, saved_mvp, 16);
    rhi_cmd_restore_state(&saved);
    return draws;
}

int render_street_flares(const RProg *r, GpuMesh *quad, RhiTexture texture,
                         const N2StreetFlare *flares, int nflares,
                         const float cam[3], const float look[3],
                         const float MVP[16], int width) {
    return render_street_flares_view(r, quad, texture, flares, nflares, cam, look,
                                     MVP, width, 0, NULL, NULL);
}

void render_wet_lights(const RProg *r,const N2LightSrc *lights,int count,
                       const float cam[3],float gain,int quality) {
    float pos[8][4]={{0}},color[8][4]={{0}},dist[8];
    for(int i=0;i<8;i++)dist[i]=3600;
    int cap=quality<=0?0:quality==1?4:8;
    for(int i=0;cap>0 && gain>0 && i<count;i++) {
        const N2LightSrc *l=&lights[i];
        if(!(l->rgba>>24))continue;
        float d=0;for(int a=0;a<3;a++){float v=l->pos[a]-cam[a];d+=v*v;}
        int k=0;while(k<cap && d>=dist[k])k++;
        if(k==cap)continue;
        for(int j=cap-1;j>k;j--){dist[j]=dist[j-1];memcpy(pos[j],pos[j-1],sizeof pos[j]);memcpy(color[j],color[j-1],sizeof color[j]);}
        dist[k]=d;
        memcpy(pos[k],l->pos,3*sizeof(float));pos[k][3]=fminf(l->r_out,60);
        for(int a=0;a<3;a++)color[k][a]=((l->rgba>>(8*a))&255)/255.0f;
        color[k][3]=(l->rgba>>24)/255.0f*gain*fminf(1,(60-sqrtf(d))/10);
    }
    ug2_copy(r->p->uWetLightPos[0], &pos[0][0], 4*8);
    ug2_copy(r->p->uWetLightColor[0], &color[0][0], 4*8);
}

void free_road_reflections(RoadReflections *s) {
    if(!s)return;
    rhi_texture_destroy(s->color);rhi_texture_destroy(s->depth);
    memset(s,0,sizeof *s);
}

static int road_reflection_receiver(const N2Batch *b,const float cam[3]) {
    if(!b->wettable || b->unresolved || b->drawmode>N2_DRAW_CUTOUT)return 0;
    float d=0;
    for(int a=0;a<3;a++) {
        float v=fmaxf(b->bbox_min[a]-cam[a],fmaxf(0,cam[a]-b->bbox_max[a]));d+=v*v;
    }
    return d<80*80;
}

int render_road_reflections(const RProg *r,RoadReflections *s,
                           const N2Batch *batches,int count,const float cam[3],
                           const float mvp[16],const float projection[16],
                           float wetness,int quality) {
    if(wetness<=0 || quality<=0 || count<=0)return 0;
    if(s->failed)return -1;
#ifdef N2_GLES
    /* ES2 does not guarantee depth-buffer copies; keep the wet sky/lamp
       fallback. Add an offscreen depth-texture target for a GLES backend.
       The GL-only inputs below are therefore unread on this target. */
    (void)r;(void)batches;(void)cam;(void)mvp;(void)projection;
    s->failed=1;return -1;
#else
    int nearby=0;
    for(int i=0;i<count;i++)nearby+=road_reflection_receiver(&batches[i],cam);
    if(!nearby)return 0;
    int32_t viewport[4];
    rhi_viewport(viewport);
    if(viewport[2]<=0 || viewport[3]<=0)return 0;
    RhiStateSnapshot saved_state; rhi_cmd_save_state(&saved_state);
    /* Copies of the frame drawn so far: colour (linear) on unit 3, depth
       (nearest, the main target's precision) on unit 4. */
    RhiTexture *textures[]={&s->color,&s->depth};
    int ok=1;
    for(int i=0;i<2 && ok;i++) if(!textures[i]->id) {
        *textures[i]=rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,
            i?RHI_FORMAT_DEPTH:RHI_FORMAT_RGBA8,viewport[2],viewport[3],
            RHI_TEXTURE_SAMPLED|RHI_TEXTURE_COPY_DST});
        RhiFilter f=i?RHI_FILTER_NEAREST:RHI_FILTER_LINEAR;
        ok=textures[i]->id && rhi_texture_set_sampler(*textures[i],rhi_sampler_create(
            &(RhiSamplerDesc){f,f,RHI_MIP_NONE,RHI_WRAP_CLAMP,RHI_WRAP_CLAMP,1.0f}))==RHI_OK;
    }
    for(int i=0;i<2 && ok;i++) {
        rhi_cmd_bind_texture(3+(uint32_t)i,*textures[i]);
        ok=rhi_cmd_copy_main_to_texture(*textures[i],viewport[0],viewport[1],viewport[2],viewport[3])==RHI_OK;
    }
    if(!ok) {
        free_road_reflections(s);s->failed=1;
        rhi_cmd_restore_state(&saved_state);return -1;
    }
    s->width=viewport[2];s->height=viewport[3];
    float *const loc[]={&r->p->uUnlit,&r->p->uVista,&r->p->uEmissiveTex,&r->p->uUVCheck,&r->p->uFlipN,
        &r->p->uFresnel,&r->p->uAlphaTest,&r->p->uWetness,&r->p->uRoadReflection};
    float saved[9],matrix[16],model[16],params[4];
    for(int i=0;i<9;i++)saved[i] = *loc[i];
    ug2_copy(matrix, r->p->uMVP, 16);ug2_copy(model, r->p->uModel, 16);
    ug2_copy(params, r->p->uReflectionParams, 4);
    rhi_cmd_bind_pipeline(pipelines_of(r)->world.reflect);
    for(int i=0;i<7;i++)*loc[i] = 0;
    r->p->uWetness = wetness;r->p->uRoadReflection = 1;
    ug2_vec4(r->p->uReflectionParams, projection[10], projection[14], quality==1?16:32, 0);
    ug2_copy(r->p->uMVP, mvp, 16);render_model(r,NULL);
    int draws=0;
    for(int i=0;i<count;i++) {
        const N2Batch *b=&batches[i];if(!road_reflection_receiver(b,cam))continue;
        rhi_cmd_bind_texture(0,b->tex);
        r->p->uAlphaTest = b->drawmode==N2_DRAW_CUTOUT?1:0;
        render_draw_batch(b);draws++;
    }
    for(int i=0;i<9;i++)*loc[i] = saved[i];
    ug2_copy(r->p->uMVP, matrix, 16);ug2_copy(r->p->uModel, model, 16);
    ug2_copy(r->p->uReflectionParams, params, 4);
    rhi_cmd_restore_state(&saved_state);
    return draws;
#endif
}

/* ---- retail road reflection (docs/parity/ROAD-REFLECTION.md) ---- */
static int road_reflection_log_frame(const RoadReflectionTarget *s) {
    static int on=-1; if(on<0){const char *e=getenv("OPENUG2_LOG_ROADREFL");on=e&&*e&&*e!='0';}
    return on && (s->frames<=3 || s->frames%600==0);
}
/* Reads the target while its pass is bound: mean RGBA, optional one-time PNG. */
static void road_reflection_readback(RoadReflectionTarget *s) {
    const char *dump=getenv("OPENUG2_DUMP_ROADREFL");
    int want_dump=dump && *dump && !s->dumped;
    s->have_mean=0;
    if(!road_reflection_log_frame(s) && !want_dump)return;
    enum{W=ROAD_REFLECTION_W,H=ROAD_REFLECTION_H};
    unsigned char *px=malloc((size_t)W*H*4);if(!px)return;
    RhiTexture target=s->color[0];
    if(rhi_read_pass_rgba8(target,W,H,px)!=RHI_OK) { free(px); return; }
    double sum[4]={0,0,0,0};
    for(size_t i=0;i<(size_t)W*H;i++)for(int c=0;c<4;c++)sum[c]+=px[i*4+c];
    for(int c=0;c<4;c++)s->mean[c]=sum[c]/((double)W*H*255.0);
    s->have_mean=1;
    if(want_dump) {
        unsigned char *rgb=malloc((size_t)W*H*3);
        if(rgb){
            for(int y=0;y<H;y++)for(int x=0;x<W;x++)for(int c=0;c<3;c++)
                rgb[((size_t)y*W+x)*3+c]=px[((size_t)(H-1-y)*W+x)*4+c];
            write_png(dump,W,H,rgb);free(rgb);
            fprintf(stderr,"roadrefl: target written to %s\n",dump);
        }
        s->dumped=1;
    }
    free(px);
}
void free_road_reflection_target(RoadReflectionTarget *s) {
    if(!s)return;
    for(int i=0;i<2;i++)rhi_texture_destroy(s->color[i]);
    rhi_texture_destroy(s->depth);rhi_buffer_destroy(s->quad);
    pipelines_forget(s->capture.shader);
    rhi_shader_destroy(s->capture.shader);
    memset(s,0,sizeof *s);
}

static int road_reflection_setup(RoadReflectionTarget *s) {
    s->capture=render_program();
    if(!s->capture.shader.id)return 0;
    /* 0x5ba060: two 320x240 A8R8G8B8 render-target textures (0x870894, 0x87089c) and a
       320x240 depth surface (0x8708a0). Linear, clamped: the road samples it projected. */
    const RhiSampler linear=rhi_sampler_create(&(RhiSamplerDesc){RHI_FILTER_LINEAR,RHI_FILTER_LINEAR,
        RHI_MIP_NONE,RHI_WRAP_CLAMP,RHI_WRAP_CLAMP,1.0f});
    for(int i=0;i<2;i++) {
        s->color[i]=rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,RHI_FORMAT_RGBA8,
            ROAD_REFLECTION_W,ROAD_REFLECTION_H,RHI_TEXTURE_SAMPLED|RHI_TEXTURE_COLOR_TARGET});
        if(!s->color[i].id || rhi_texture_upload(s->color[i],0,0,NULL,0)!=RHI_OK ||
           rhi_texture_set_sampler(s->color[i],linear)!=RHI_OK)return 0;
    }
    s->depth=rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,RHI_FORMAT_D16,
        ROAD_REFLECTION_W,ROAD_REFLECTION_H,RHI_TEXTURE_DEPTH_TARGET});
    /* Captured states (frame 2600): CULL_NONE everywhere; world opaque with z write,
       sky SRCALPHA/ONE without z write, blended world SRCALPHA/INVSRCALPHA. */
    RhiPipelineDesc d=world_pipeline_desc(s->capture.shader);
    s->opaque=rhi_pipeline_create(&d);
    d.depth_write=0;d.blend=1;d.src_rgb=d.src_alpha=RHI_BLEND_SRC_ALPHA;
    d.dst_rgb=d.dst_alpha=RHI_BLEND_ONE;
    s->add=rhi_pipeline_create(&d);
    d.dst_rgb=d.dst_alpha=RHI_BLEND_ONE_MINUS_SRC_ALPHA;
    s->blend=rhi_pipeline_create(&d);
    d=world_pipeline_desc(s->capture.shader);
    d.depth_test=0;d.depth_write=0;
    s->blur=rhi_pipeline_create(&d);
    const BatchedVertex quad[6]={
        {{-1,-1,0},{0,0},{0,0,1},{255,255,255,255}},{{1,-1,0},{1,0},{0,0,1},{255,255,255,255}},
        {{1,1,0},{1,1},{0,0,1},{255,255,255,255}},{{-1,-1,0},{0,0},{0,0,1},{255,255,255,255}},
        {{1,1,0},{1,1},{0,0,1},{255,255,255,255}},{{-1,1,0},{0,1},{0,0,1},{255,255,255,255}}};
    s->quad=rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX,RHI_UPDATE_STATIC,sizeof quad,quad});
    return s->depth.id && s->opaque.id && s->add.id && s->blend.id && s->blur.id && s->quad.id;
}

int render_road_reflection_target(const RProg *r,RoadReflectionTarget *s,
                                  const N2Batch *world,int count,const N2Batch *sky,int nsky,
                                  const float mvp[16],float plane_z,int level,
                                  RoadReflectionModels models,void *models_ctx) {
    (void)r;s->ready=0;
    if(level<=0 || s->failed)return 0;
    s->frames++;s->n_sky=s->n_world=s->n_car=0;
    RhiStateSnapshot saved; rhi_cmd_save_state(&saved);
    int draws=0;
    if(!s->capture.shader.id && !road_reflection_setup(s)) {
        free_road_reflection_target(s);s->failed=1;draws=-1;goto restore;
    }
    /* Clear colour 0xff000000 and depth 1 (frame 2600 call 49975097). */
    if(rhi_cmd_begin_pass(&(RhiPassDesc){{s->color[0],0},{s->depth,0},RHI_LOAD_CLEAR,RHI_LOAD_CLEAR,
                                         {0,0,0,1},1.0f})!=RHI_OK) {
        free_road_reflection_target(s);s->failed=1;draws=-1;goto restore;
    }
    {
        const RProg *cr=&s->capture;
        /* Mirror about z = plane_z: the captured reflection matrices equal the main ones with
           the world z column negated (frames 2005/2200/2600/3000, VS c10..c13 of the car). */
        const float mirror[16]={1,0,0,0, 0,1,0,0, 0,0,-1,0, 0,0,2*plane_z,1};
        float matrix[16];mat_mul(mvp,mirror,matrix);
        /* level > 1 (0x5cab54): the scenery and the car are drawn into the view (frame 2600
           calls 49975332.., 11 draws of the car); at level 1 only lamps reach it. */
        if(level>1 && models){int n=models(models_ctx,mirror);if(n>0){draws+=n;s->n_car=n;}}
        ug2_copy(cr->p->uMVP,matrix,16);render_model(cr,NULL);
        /* PS e41a79a8 in the target: 2 x texture x vertex colour, alpha texture x vertex
           alpha, FOGENABLE FALSE. The UG2 shader's uEmissiveTex 3 path is that equation. */
        cr->p->uEmissiveTex=3;cr->p->uVColor=0;cr->p->uAlpha=1;cr->p->uFogDensity=0;
        ug2_vec3(cr->p->uColor,1,1,1);cr->p->uUseTex=1;cr->p->uRoadReflection=0;
        /* The scenery is queued only above level 1 (0x5cab54, 0x5cab60). */
        if(level<2)count=nsky=0;
        for(int i=0;i<nsky;i++)if(sky[i].tex.id) {
            rhi_cmd_bind_pipeline(s->add);rhi_cmd_bind_texture(0,sky[i].tex);
            render_draw_batch(sky+i);draws++;s->n_sky++;
        }
        for(int pass=0;pass<2;pass++)for(int i=0;i<count;i++) {
            const N2Batch *b=world+i;
            /* The road is not drawn into the target: no adbbd645/a4393c19 texture occurs
               among the target's draws (frames 2600, 3000). */
            if(b->unresolved || b->wettable || !b->tex.id || b->scenery_hidden&SCV_REFLECTION)continue;
            int blended=b->drawmode==N2_DRAW_BLEND || b->drawmode==N2_DRAW_ADD;
            if(blended!=pass || !render_batch_in_view(b,matrix))continue;
            rhi_cmd_bind_pipeline(b->drawmode==N2_DRAW_ADD?s->add:b->drawmode==N2_DRAW_BLEND?s->blend:s->opaque);
            rhi_cmd_bind_texture(0,b->tex);draws+=render_draw_batch_view(b,SCV_REFLECTION);s->n_world++;
        }
        if(level<3)road_reflection_readback(s);
        rhi_cmd_end_pass();
        if(level>=3) {
            /* 0x5c7e40: A -> B with taps (weight, dx, dy) at 0x7ff1cc, then B -> A with the
               table at 0x7ff19c: offsets +-1 and +-3 texels, weights 1/3 and 1/6 (PS 5493f31c). */
            const float step[2][2]={{1.0f/ROAD_REFLECTION_W,0},{0,1.0f/ROAD_REFLECTION_H}};
            const float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
            ug2_copy(cr->p->uMVP,identity,16);
            cr->p->uEmissiveTex=0;cr->p->uRoadReflection=3;
            for(int p=0;p<2;p++) {
                if(rhi_cmd_begin_pass(&(RhiPassDesc){{s->color[1-p],0},{{0},0},RHI_LOAD_DISCARD,
                                                     RHI_LOAD_DISCARD,{0,0,0,1},1.0f})!=RHI_OK) {
                    free_road_reflection_target(s);s->failed=1;draws=-1;goto restore;
                }
                ug2_vec4(cr->p->uReflectionParams,step[p][0],step[p][1],0,0);
                rhi_cmd_bind_pipeline(s->blur);rhi_cmd_bind_texture(0,s->color[p]);
                rhi_cmd_bind_vertex_buffer(0,s->quad,0);rhi_cmd_draw(6,0);draws++;
                if(p==1)road_reflection_readback(s);
                rhi_cmd_end_pass();
            }
            cr->p->uRoadReflection=0;
        }
        s->ready=1;
    }
restore:
    rhi_cmd_restore_state(&saved);
    return draws;
}

/* 0x5cac4a-0x5cacaa: additive flares after world/blur, still in target A.
   The reflected positions are already in the quads: do not mirror the VP again. */
int render_road_reflection_lamps(RoadReflectionTarget *s, const CarLampQuad *lamps,
                                  int count, RhiTexture texture, const GpuMesh *quad,
                                  const float mvp[16]) {
    if (!s->ready || s->failed || count <= 0 || !texture.id) return 0;
    if (!s->lamps.id) {
        RhiPipelineDesc d=car_pipeline(&s->capture,RHI_CULL_NONE,0,1,RHI_BLEND_ONE);
        d.depth_test=0;
        s->lamps=rhi_pipeline_create(&d);
        if (!s->lamps.id) return 0;
    }
    RhiStateSnapshot saved; rhi_cmd_save_state(&saved);
    if (rhi_cmd_begin_pass(&(RhiPassDesc){{s->color[0],0},{{0},0},RHI_LOAD_KEEP,
                                           RHI_LOAD_KEEP,{0,0,0,1},1.0f})!=RHI_OK) {
        rhi_cmd_restore_state(&saved); return 0;
    }
    const RProg *r=&s->capture;
    render_model(r,NULL);
    r->p->uRoadReflection=0; r->p->uEmissiveTex=1; r->p->uUseTex=1;
    r->p->uVColor=0; r->p->uUnlit=0; r->p->uSoft=0;
    ug2_vec3(r->p->uFogColor,0,0,0);
    rhi_cmd_bind_pipeline(s->lamps); rhi_cmd_bind_texture(0,texture);
    for (int i=0; i<count; i++) {
        const CarLampQuad *q=lamps+i;
        float m[16]={q->edge_u[0],q->edge_u[1],q->edge_u[2],0,
                     q->edge_v[0],q->edge_v[1],q->edge_v[2],0, 0,0,1,0,
                     q->origin[0],q->origin[1],q->origin[2],1};
        mat_mul(mvp,m,r->p->uMVP);
        ug2_copy(r->p->uColor,q->rgb,3); r->p->uAlpha=q->alpha;
        render_draw_gpumesh(quad);
    }
    rhi_cmd_end_pass(); rhi_cmd_restore_state(&saved);
    return count;
}

int render_road_reflection_apply(const RProg *r,RoadReflectionTarget *s,
                                 const N2Batch *batches,int count,const float mvp[16]) {
    if(!s->ready || s->failed)return 0;
    int32_t viewport[4];rhi_viewport(viewport);
    if(viewport[2]<=0 || viewport[3]<=0)return 0;
    if(!s->apply.id || s->apply_shader!=r->shader.id) {
        /* Retail adds the term inside the road shader before fog; here a second road pass
           adds it (SRC_ALPHA, ONE) with alpha = texture alpha x vertex alpha x fog. */
        RhiPipelineDesc d=world_pipeline_desc(r->shader);
        d.depth_write=0;d.depth_compare=RHI_COMPARE_EQUAL;d.blend=1;
        d.src_rgb=d.src_alpha=RHI_BLEND_SRC_ALPHA;d.dst_rgb=d.dst_alpha=RHI_BLEND_ONE;
        s->apply=rhi_pipeline_create(&d);s->apply_shader=r->shader.id;
        if(!s->apply.id)return -1;
    }
    RhiStateSnapshot saved_state; rhi_cmd_save_state(&saved_state);
    float *const loc[]={&r->p->uUnlit,&r->p->uVista,&r->p->uEmissiveTex,&r->p->uUVCheck,&r->p->uFlipN,
        &r->p->uFresnel,&r->p->uAlphaTest,&r->p->uRoadReflection,&r->p->uCarModel};
    float saved[9],matrix[16],model[16],params[4];
    for(int i=0;i<9;i++)saved[i] = *loc[i];
    ug2_copy(matrix,r->p->uMVP,16);ug2_copy(model,r->p->uModel,16);
    ug2_copy(params,r->p->uReflectionParams,4);
    for(int i=0;i<9;i++)*loc[i]=0;
    r->p->uRoadReflection=2;
    /* VS f18a832e: oT1 = ((x+w)/2, (w-y)/2, z, w) projected, i.e. the fragment's own
       position on the screen: uv = (gl_FragCoord - viewport origin) / viewport size. */
    ug2_vec4(r->p->uReflectionParams,1.0f/(float)viewport[2],1.0f/(float)viewport[3],
             -(float)viewport[0]/(float)viewport[2],-(float)viewport[1]/(float)viewport[3]);
    ug2_copy(r->p->uMVP,mvp,16);render_model(r,NULL);
    rhi_cmd_bind_pipeline(s->apply);
    rhi_cmd_bind_texture(3,s->color[0]);
    int draws=0,road=0,road_view=0;
    for(int i=0;i<count;i++) {
        const N2Batch *b=&batches[i];
        if(b->wettable){road++;if(render_batch_in_view(b,mvp))road_view++;}
        if(!b->wettable || b->unresolved || b->drawmode>N2_DRAW_CUTOUT || b->scenery_hidden&SCV_MAIN ||
           !render_batch_in_view(b,mvp))continue;
        rhi_cmd_bind_texture(0,b->tex);
        r->p->uAlphaTest=b->drawmode==N2_DRAW_CUTOUT?1:0;
        draws+=render_draw_batch_view(b,SCV_MAIN);
    }
    if(road_reflection_log_frame(s)) {
        fprintf(stderr,"roadrefl: frame %d target sky=%d world=%d car=%d | road batches %d, in view %d, "
                "applied %d (of %d world batches)",s->frames,s->n_sky,s->n_world,s->n_car,road,road_view,draws,count);
        if(s->have_mean)fprintf(stderr," | target mean rgba %.3f %.3f %.3f %.3f",
                                s->mean[0],s->mean[1],s->mean[2],s->mean[3]);
        fprintf(stderr,"\n");
    }
    for(int i=0;i<9;i++)*loc[i]=saved[i];
    ug2_copy(r->p->uMVP,matrix,16);ug2_copy(r->p->uModel,model,16);
    ug2_copy(r->p->uReflectionParams,params,4);
    rhi_cmd_restore_state(&saved_state);
    return draws;
}

void render_camera_ease(float eye[3],const float previous[3],const float desired[3],
                        float stiffness,float ticks) {
    if(!isfinite(ticks) || ticks<=0)return;
    if(stiffness>=1){memcpy(eye,desired,3*sizeof *eye);return;}
    double x=-log1p(-fmax(.02,stiffness))*ticks;
    double blend=-expm1(-x);
    /* Integrate the moving target too: endpoint-only easing makes following
       distance change with FPS, most visibly at high vehicle speeds. */
    double travel=x<1e-5?x*.5-x*x/6:1-blend/x;
    for(int c=0;c<3;c++)eye[c]+=(float)(blend*(previous[c]-eye[c])+
                                             travel*(desired[c]-previous[c]));
}

void render_free_camera(float eye[3],float yaw,float pitch,const float move[3],float speed,float look[3]) {
    look[0]=cosf(yaw)*cosf(pitch);look[1]=sinf(yaw)*cosf(pitch);look[2]=sinf(pitch);
    float delta[3]={look[0]*move[0]+sinf(yaw)*move[1],
                    look[1]*move[0]-cosf(yaw)*move[1],look[2]*move[0]+move[2]};
    float length=sqrtf(delta[0]*delta[0]+delta[1]*delta[1]+delta[2]*delta[2]);
    if(!isfinite(length) || !isfinite(speed))return;
    float step=fmaxf(0,speed)/fmaxf(1,length);
    for(int a=0;a<3;a++)eye[a]+=step*delta[a];
}

float car_shadow_quad(const float model[16],const float box[4],float lift,
                      CarShadowGround ground,void *ctx,float ground_z,float out[16][3]) {
    float h=fminf(1,fmaxf(0,(CAR_SHADOW_ORIGIN_HEIGHT+lift)/3));
    float scale=1.05f*(1+.75f*h);
    for(int j=0;j<4;j++)for(int i=0;i<4;i++) {
        float x=scale*(box[0]+(box[1]-box[0])*i/3),y=scale*(box[2]+(box[3]-box[2])*j/3);
        float *p=out[j*4+i],z;
        for(int a=0;a<2;a++)p[a]=model[a]*x+model[4+a]*y+model[12+a];
        if(!ground(ctx,p[0],p[1],&z))z=ground_z;
        p[2]=z+.04f+((i==1||i==2)&&(j==1||j==2)?.08f:0);
    }
    int alpha=(int)(228*(1-h)*fabsf(model[10]));
    return (alpha>254?254:alpha)/255.0f;
}

void free_car_shadow(CarShadow *s) {
    rhi_texture_destroy(s->tex);
    rhi_buffer_destroy(s->vbo);
    memset(s,0,sizeof *s);
}

void car_shadow_load_data(CarShadow *s,const char *car,const unsigned char *geometry,long geometry_len,
                          const unsigned char *textures,long textures_len) {
    if(!strncmp(s->car,car,sizeof s->car-1))return;
    free_car_shadow(s);
    snprintf(s->car,sizeof s->car,"%s",car);
    float box[4]={1e30f,-1e30f,1e30f,-1e30f};
    if(geometry && n2_car_header_box(geometry,0,geometry_len,box))memcpy(s->box,box,sizeof box);
    uint32_t key=0xFFFFFFFFu;
    char name[64];snprintf(name,sizeof name,"%s_SHADOWIG",car);
    for(const char *p=name;*p;p++)key=key*33+(unsigned char)toupper((unsigned char)*p);
    N2Tex tex={0};
    if(textures && n2_load_car_tex_by_key(textures,textures_len,key,&tex)) {
        s->tex=upload_tex(&tex);
        if(s->tex.id)render_texture_clamp(s->tex);
    }
    free(tex.rgb);free(tex.alpha);free(tex.dxt);
    if(!s->tex.id)fprintf(stderr,"car shadow: %s not found, using the soft footprint\n",name);
}

void car_shadow_load(CarShadow *s,const char *dataroot,const char *car) {
    if(!strncmp(s->car,car,sizeof s->car-1))return;
    char path[1024];long geometry_len=0,textures_len=0;
    snprintf(path,sizeof path,"%s/CARS/%s/GEOMETRY.BIN",dataroot,car);
    unsigned char *geometry=n2_read_file(path,&geometry_len);
    snprintf(path,sizeof path,"%s/CARS/%s/TEXTURES.BIN",dataroot,car);
    unsigned char *textures=n2_read_file(path,&textures_len);
    if(textures && textures_len==0) {
        free(textures);snprintf(path,sizeof path,"%s/CARS/TEXTURES.BIN",dataroot);
        textures=n2_read_file(path,&textures_len);
    }
    car_shadow_load_data(s,car,geometry,geometry_len,textures,textures_len);
    free(geometry);free(textures);
}

int render_car_shadow(const RProg *r,CarShadow *s,const float fallback_bb[6],const float model[16],
                      const float mvp[16],float lift,CarShadowGround ground,void *ctx,
                      float ground_z,int quality) {
    if(quality<=0)return 0;
    float box[4];memcpy(box,s->box,sizeof box);
    if(box[1]<=box[0]) {
        box[0]=fallback_bb[0];box[1]=fallback_bb[3];box[2]=fallback_bb[1];box[3]=fallback_bb[4];
    }
    float grid[16][3],alpha=car_shadow_quad(model,box,lift,ground,ctx,ground_z,grid);
    float data[54*5];int n=0;
    for(int j=0;j<3;j++)for(int i=0;i<3;i++) {
        static const int corner[6][2]={{0,0},{1,0},{1,1},{0,0},{1,1},{0,1}};
        for(int k=0;k<6;k++) {
            int u=i+corner[k][0],v=j+corner[k][1];
            memcpy(data+n,grid[v*4+u],3*sizeof(float));
            data[n+3]=u/3.0f;data[n+4]=v/3.0f;n+=5;
        }
    }
    if(!s->vbo.id)s->vbo=rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX,RHI_UPDATE_STREAM,0,NULL});
    if(!s->vbo.id)return 0;
    float *const loc[]={&r->p->uUnlit,&r->p->uEmissiveTex,&r->p->uUseTex,&r->p->uSoft,&r->p->uAlpha,
        &r->p->uVista,&r->p->uUVCheck,&r->p->uVColor,&r->p->uRoadReflection,&r->p->uCarModel,&r->p->uAlphaTest};
    enum { N=sizeof loc/sizeof *loc };
    float saved[N],matrix[16],color[3],fog[3];
    for(int i=0;i<N;i++){saved[i]=*loc[i];*loc[i]=0;}
    ug2_copy(matrix,r->p->uMVP,16);ug2_copy(color,r->p->uColor,3);ug2_copy(fog,r->p->uFogColor,3);
    RhiStateSnapshot state; rhi_cmd_save_state(&state);
    /* black output: the fog mix of black with a black fog colour stays black */
    ug2_vec3(r->p->uColor,0,0,0);ug2_vec3(r->p->uFogColor,0,0,0);
    ug2_copy(r->p->uMVP,mvp,16);render_model(r,NULL);
    r->p->uAlpha=alpha;
    if(s->tex.id)r->p->uEmissiveTex=r->p->uUseTex=1;
    else {r->p->uUnlit=1;r->p->uSoft=2;}
    rhi_buffer_replace(s->vbo,sizeof data,data);
    rhi_cmd_bind_pipeline(pipelines_of(r)->effect.car_shadow);
    if(s->tex.id)rhi_cmd_bind_texture(0,s->tex);
    rhi_cmd_bind_vertex_buffer(0,s->vbo,0);
    rhi_cmd_draw(54,0);
    for(int i=0;i<N;i++)*loc[i]=saved[i];
    ug2_copy(r->p->uMVP,matrix,16);ug2_copy(r->p->uColor,color,3);ug2_copy(r->p->uFogColor,fog,3);
    rhi_cmd_restore_state(&state);
    return 1;
}

void free_car_environment(CarEnvironment *s) {
    rhi_texture_destroy(s->depth);
    for(int t=0;t<2;t++)rhi_texture_destroy(s->cube[t]);
    pipelines_forget(s->capture.shader);
    rhi_shader_destroy(s->capture.shader);
    memset(s,0,sizeof *s);
}

/* New world around the car: the old picture is not shown again, the cubes, the
   shader and its pipelines stay (compiling them again costs a frame). */
void reset_car_environment(CarEnvironment *s) {
    s->ready=s->covered=s->face=s->failed=0;
    s->flares=NULL;s->nflares=0;   /* belonged to the old world */
}

int render_car_environment(const RProg *r,CarEnvironment *s,const N2Batch *world,int count,
                           const N2Batch *sky,int nsky,const float pos[3],int quality) {
    return render_car_environment_rate(r,s,world,count,sky,nsky,pos,
                                       quality>=2,quality<=0?0:quality==1?2:3);
}

int render_car_environment_rate(const RProg *r,CarEnvironment *s,const N2Batch *world,int count,
                                const N2Batch *sky,int nsky,const float pos[3],int detail,int rate) {
    r->p->uEnvReady = 0;
    if(rate<=0 || count<=0 || s->failed)return 0;
    int size=detail||s->retail?128:64,draws=0;
    /* Rate 3 captures a face every frame, 2 every other frame, 1 every third. */
    int interval=rate>=3?1:4-rate;
    if(interval>1 && s->size==size && s->ready && (++s->ticks%interval)!=0) {
        r->p->uEnvReady = 1;ug2_copy(r->p->uEnvOrigin, s->published, 3);return 0;
    }
    RhiStateSnapshot saved; rhi_cmd_save_state(&saved);
    if(s->size!=size) {
        {int keep=s->retail;float axes[9];memcpy(axes,s->axes,sizeof axes); const N2StreetFlare *flares=s->flares; int nflares=s->nflares; GpuMesh *quad=s->flare_quad; RhiTexture tex=s->flare_texture; free_car_environment(s); s->flares=flares; s->nflares=nflares; s->flare_quad=quad; s->flare_texture=tex; s->retail=keep;memcpy(s->axes,axes,sizeof axes);}s->size=size;s->capture=render_program();
        if(!s->capture.shader.id){free_car_environment(s);s->failed=1;draws=-1;goto restore;}
        const RhiSampler linear=rhi_sampler_create(&(RhiSamplerDesc){RHI_FILTER_LINEAR,RHI_FILTER_LINEAR,
            RHI_MIP_NONE,RHI_WRAP_CLAMP,RHI_WRAP_CLAMP,1.0f});
        int ok=1;
        for(int t=0;t<2 && ok;t++) {
            s->cube[t]=rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_CUBE,RHI_FORMAT_RGBA8,size,size,
                RHI_TEXTURE_SAMPLED|RHI_TEXTURE_COLOR_TARGET});
            ok=s->cube[t].id!=0;
            for(int face=0;face<6 && ok;face++)ok=rhi_texture_upload(s->cube[t],face,0,NULL,0)==RHI_OK;
            ok=ok && rhi_texture_set_sampler(s->cube[t],linear)==RHI_OK;
        }
        s->depth=rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,RHI_FORMAT_D16,size,size,RHI_TEXTURE_DEPTH_TARGET});
        /* depth LESS, two-sided: sky blends without depth write, the world is
           opaque or additive */
        RhiPipelineDesc d=world_pipeline_desc(s->capture.shader);
        d.depth_compare=RHI_COMPARE_LESS;
        s->opaque=rhi_pipeline_create(&d);
        d.depth_write=0;d.blend=1;d.src_rgb=d.src_alpha=RHI_BLEND_SRC_ALPHA;
        d.dst_rgb=d.dst_alpha=RHI_BLEND_ONE_MINUS_SRC_ALPHA;
        s->sky=rhi_pipeline_create(&d);
        d.dst_rgb=d.dst_alpha=RHI_BLEND_ONE;
        s->add=rhi_pipeline_create(&d);
        if(!ok || !s->depth.id || !s->opaque.id || !s->sky.id || !s->add.id) {
            free_car_environment(s);s->failed=1;draws=-1;goto restore;
        }
    }
    if(s->face==0 || s->retail)memcpy(s->origin,pos,sizeof s->origin);
    rhi_cmd_bind_pipeline(s->opaque);
    /* the face clears to what the main view clears to (the fog colour) */
    const float *fog_rgb=r->p->uFogColor;
    /* Retail clears every face to opaque black (Clear colour 0xff000000, e.g. call 49980145). */
    static const float black[3]={0,0,0};
    const float *clear_rgb=s->retail?black:fog_rgb;
    if(rhi_cmd_begin_pass(&(RhiPassDesc){{s->cube[s->retail?s->front:1-s->front],s->face},{s->depth,0},
                                         RHI_LOAD_CLEAR,RHI_LOAD_CLEAR,
                                         {clear_rgb[0],clear_rgb[1],clear_rgb[2],1},1.0f})!=RHI_OK) {
        free_car_environment(s);s->failed=1;draws=-1;goto restore;
    }
    rhi_cmd_bind_texture(5,s->cube[s->front]);
    const RProg *cr=&s->capture;float ambient,diffuse,fog,fc[3],sun[3];
    ug2_copy(&ambient, &r->p->uAmbient, 1);ug2_copy(&diffuse, &r->p->uDiffuse, 1);
    ug2_copy(&fog, &r->p->uFogDensity, 1);ug2_copy(fc, r->p->uFogColor, 3);
    ug2_copy(sun, r->p->uLight, 3);
    cr->p->uAmbient = ambient;cr->p->uDiffuse = diffuse;
    cr->p->uTrackFogStart = r->p->uTrackFogStart;
    cr->p->uTrackFogFloor = r->p->uTrackFogFloor;
    ug2_copy(cr->p->uFogColor, fc, 3);ug2_copy(cr->p->uLight, sun, 3);
    ug2_copy(cr->p->uCamPos, s->origin, 3);cr->p->uVColor = 1;render_model(cr,NULL);
    static const float directions[6][3]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    static const float ups[6][3]={{0,-1,0},{0,-1,0},{0,0,1},{0,0,-1},{0,-1,0},{0,-1,0}};
    const float *f=directions[s->face],*up=ups[s->face];
    float fw[3],uw[3];
    {   /* retail: the cube is built in the camera's right/down/forward basis */
        const float *a=s->axes;
        int basis=s->retail && (a[0]!=0||a[1]!=0||a[2]!=0);
        for(int k=0;k<3;k++) {
            fw[k]=basis?f[0]*a[k]+f[1]*a[3+k]+f[2]*a[6+k]:f[k];
            uw[k]=basis?up[0]*a[k]+up[1]*a[3+k]+up[2]*a[6+k]:up[k];
        }
        f=fw;up=uw;
    }
    float right[3]={f[1]*up[2]-f[2]*up[1],f[2]*up[0]-f[0]*up[2],f[0]*up[1]-f[1]*up[0]};
    float vertical[3]={right[1]*f[2]-right[2]*f[1],right[2]*f[0]-right[0]*f[2],right[0]*f[1]-right[1]*f[0]};
    float view[16]={0},p[16],matrix[16];view[15]=1;
    for(int a=0;a<3;a++) {
        view[a*4]=right[a];view[a*4+1]=vertical[a];view[a*4+2]=-f[a];
        view[12]-=right[a]*s->origin[a];view[13]-=vertical[a]*s->origin[a];view[14]+=f[a]*s->origin[a];
    }
    mat_persp(1.570796327f,1,.15f,30000,p);mat_mul(p,view,matrix);
    ug2_copy(cr->p->uMVP, matrix, 16);
    cr->p->uEmissiveTex = 1;cr->p->uFogDensity = 0;
    /* Retail draws no sky into the cube: only world geometry, fog off,
       projection near 0.5 / far 64 (solved from every face's c0-c3). */
    if(s->retail)nsky=0;
    for(int i=0;i<nsky;i++)if(sky[i].tex.id) {
        rhi_cmd_bind_pipeline(s->sky);
        cr->p->uUseTex = 1;rhi_cmd_bind_texture(0,sky[i].tex);render_draw_batch(sky+i);draws++;
    }
    rhi_cmd_bind_pipeline(s->opaque);cr->p->uEmissiveTex = 0;
    cr->p->uFogDensity = s->retail?0:fog;
    if(s->retail)mat_persp(1.570796327f,1,.5f,64,p);
    else mat_persp(1.570796327f,1,.15f,350,p);
    mat_mul(p,view,matrix);
    ug2_copy(cr->p->uMVP, matrix, 16);
    for(int i=0;i<count;i++) {
        const N2Batch *b=world+i;
        if(b->unresolved || b->drawmode==N2_DRAW_BLEND || b->scenery_hidden&SCV_CUBE || !render_batch_in_view(b,matrix))continue;
        cr->p->uUseTex = b->tex.id?1:0;ug2_vec3(cr->p->uColor, .28f, .29f, .31f);
        cr->p->uAlphaTest = b->drawmode==N2_DRAW_CUTOUT?1:0;
        cr->p->uTextureAlpha = b->drawmode==N2_DRAW_ADD?1:0;
        rhi_cmd_bind_pipeline(b->drawmode==N2_DRAW_ADD?s->add:s->opaque);
        rhi_cmd_bind_texture(0,b->tex);draws+=render_draw_batch_view(b,SCV_CUBE);
    }
    if (s->flares && s->nflares && s->flare_quad && s->flare_texture.id) {
        float down[3]={-vertical[0],-vertical[1],-vertical[2]};
        cr->p->uAlphaTest=0; cr->p->uTextureAlpha=0;
        draws+=render_street_flares_view(cr,s->flare_quad,s->flare_texture,s->flares,
                    s->nflares,s->origin,f,matrix,size,1,right,down);
    }
    rhi_cmd_end_pass();
    if(s->retail){s->covered|=1<<s->face;if(s->covered==63)s->ready=1;memcpy(s->published,s->origin,sizeof s->published);}
    else if(++s->face==6){s->face=0;s->front=1-s->front;s->ready=1;memcpy(s->published,s->origin,sizeof s->published);}
restore:
    /* The published cube is this helper's output (unit 5 for the car shader);
       cube bindings are not part of the snapshot, so it survives the restore. */
    if(s->cube[s->front].id)rhi_cmd_bind_texture(5,s->cube[s->front]);
    rhi_cmd_restore_state(&saved);
    r->p->uEnvReady = s->ready?1:0;ug2_copy(r->p->uEnvOrigin, s->published, 3);
    return draws;
}

int render_car_environment_retail(const RProg *r,CarEnvironment *s,const N2Batch *world,int count,
                                  const N2Batch *sky,int nsky,const float pos[3],int quality,unsigned frame) {
    /* 0x7fee90: cycle per quality; 0x7feea0: 6-int face masks, row = frame%cycle + 2*(3q-3). */
    static const unsigned char mask[13][6]={
        {1,0,0,0,0,0},{0,1,0,0,0,0},{0,0,1,0,0,0},{0,0,0,1,0,0},{0,0,0,0,1,0},{0,0,0,0,0,1},
        {1,1,0,0,1,0},{1,0,1,0,1,0},{1,0,0,1,1,0},{1,0,0,0,1,1},{0},{0},{1,1,1,1,1,1}};
    static const int cycle[4]={0,6,4,1};
    if(!s->retail){float axes[9];memcpy(axes,s->axes,sizeof axes); const N2StreetFlare *flares=s->flares; int nflares=s->nflares; GpuMesh *quad=s->flare_quad; RhiTexture tex=s->flare_texture; free_car_environment(s); s->flares=flares; s->nflares=nflares; s->flare_quad=quad; s->flare_texture=tex; s->retail=1;s->covered=0;memcpy(s->axes,axes,sizeof axes);}
    if(quality<1){r->p->uEnvReady=0;return 0;}
    if(quality>3)quality=3;
    int row=(int)(frame%(unsigned)cycle[quality])+2*(3*quality-3),draws=0;
    for(int f=0;f<6;f++)if(mask[row][f]) {
        s->face=f;int d=render_car_environment_rate(r,s,world,count,sky,nsky,pos,1,3);
        if(d<0)return d;
        draws+=d;
    }
    if(!draws){r->p->uEnvReady=s->ready?1:0;ug2_copy(r->p->uEnvOrigin,s->published,3);}
    return draws;
}

/* Stateless lens droplets: no gameplay RNG, simulation steps or per-drop draws. */
static uint32_t rain_hash(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15;
    x *= 0x846ca68bu; return x ^ (x >> 16);
}
static float rain_unit(uint32_t x) { return (rain_hash(x) & 0xffffffu)/16777216.0f; }

/* One camera cover query, sampled by the caller at 4 Hz. No per-drop world scan. */
int render_rain_exposed(const N2Scene *scene,const float (*bounds)[4],const float cam[3]) {
    for(int mi=0;scene && mi<scene->count;mi++) {
        const N2Mesh *m=&scene->meshes[mi];
        if(m->cat==N2_SKY || m->cat==N2_GLOW)continue;
        if(bounds && (cam[0]<bounds[mi][0] || cam[0]>bounds[mi][2] ||
                      cam[1]<bounds[mi][1] || cam[1]>bounds[mi][3]))continue;
        for(int t=0;t+2<m->nidx;t+=3) {
            const float *a=m->verts+5*m->idx[t],*b=m->verts+5*m->idx[t+1],*c=m->verts+5*m->idx[t+2];
            if(fmaxf(a[2],fmaxf(b[2],c[2]))<=cam[2]+.1f)continue;
            float d=(b[1]-c[1])*(a[0]-c[0])+(c[0]-b[0])*(a[1]-c[1]);
            if(fabsf(d)<1e-7f)continue;
            float u=((b[1]-c[1])*(cam[0]-c[0])+(c[0]-b[0])*(cam[1]-c[1]))/d;
            float v=((c[1]-a[1])*(cam[0]-c[0])+(a[0]-c[0])*(cam[1]-c[1]))/d;
            if(u>=0 && v>=0 && u+v<=1 && u*a[2]+v*b[2]+(1-u-v)*c[2]>cam[2]+.1f)return 0;
        }
    }
    return 1;
}

int render_rain_vertices(float time,float intensity,int quality,float aspect,RainVertex *out) {
    if(!out || !isfinite(time) || time<0 || !isfinite(intensity) || intensity<=0 ||
       !isfinite(aspect) || aspect<=0)return 0;
    if(intensity>1)intensity=1;
    if(quality<0){ quality=0; } if(quality>2)quality=2;
    int n=0,count=12<<quality;
    static const unsigned char corner[6][2]={{0,0},{1,0},{1,1},{0,0},{1,1},{0,1}};
    for(int i=0;i<count;i++) {
        uint32_t seed=rain_hash((uint32_t)i+71);
        if(rain_unit(seed+1)>intensity)continue;
        float life=3+rain_unit(seed+2)*4,phase=time/life+rain_unit(seed+3);
        float age=phase-floorf(phase);
        seed=rain_hash(seed+(uint32_t)floorf(phase));
        float cx=rain_unit(seed+4)*1.9f-.95f;
        float cy=rain_unit(seed+5)*1.9f-.8f-age*age*.28f;
        float h=.022f+rain_unit(seed+6)*.04f,w=h/(aspect*(1+age*.8f));
        float fade=fminf(1,age*10)*fminf(1,(1-age)*5);
        for(int q=0;q<6;q++) {
            RainVertex *o=&out[n++];float u=corner[q][0],v=corner[q][1];
            o->pos[0]=cx+(u-.5f)*w;o->pos[1]=cy+(v-.5f)*h;o->pos[2]=0;
            o->uv[0]=u;o->uv[1]=v;o->fade=fade;
        }
    }
    return n;
}

int render_rain(const RProg *r,RhiBuffer *vbo,float time,float intensity,int quality,float aspect) {
    if(intensity<=0)return 0;
    RainVertex vertices[RAIN_MAX_DROPS*6];
    int n=render_rain_vertices(time,intensity,quality,aspect,vertices);
    if(!n)return 0;
    if(!vbo->id)*vbo=rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX, RHI_UPDATE_STREAM, 0, NULL});
    if(!vbo->id)return 0;
    float *const loc[]={&r->p->uUnlit,&r->p->uEmissiveTex,&r->p->uUseTex,&r->p->uSoft,&r->p->uAlpha,&r->p->uVista,&r->p->uUVCheck};
    float saved[7],matrix[16];
    for(int i=0;i<7;i++)saved[i] = *loc[i];
    ug2_copy(matrix, r->p->uMVP, 16);
    RhiStateSnapshot saved_state; rhi_cmd_save_state(&saved_state);
    rhi_cmd_bind_pipeline(pipelines_of(r)->effect.rain);
    r->p->uUnlit = 1;r->p->uEmissiveTex = 0;r->p->uUseTex = 0;
    r->p->uVista = 0;r->p->uUVCheck = 0;
    r->p->uSoft = 3;r->p->uAlpha = .8f*fminf(intensity,1);
    const float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    ug2_copy(r->p->uMVP, identity, 16);
    rhi_buffer_replace(*vbo,(size_t)n*sizeof *vertices,vertices);
    /* No normal input is consumed by the unlit rain branch: the layout leaves
       it without an array, so a preceding small mesh buffer cannot be indexed
       beyond its allocation. */
    rhi_cmd_bind_vertex_buffer(0,*vbo,0);
    rhi_cmd_draw((uint32_t)n,0);
    for(int i=0;i<7;i++)*loc[i] = saved[i];
    ug2_copy(r->p->uMVP, matrix, 16);
    rhi_cmd_restore_state(&saved_state);
    return 1;
}

int render_collision_walls(const RProg *r,RhiBuffer *vbo,const float *faces,int count,
                          const float color[3],const float mvp[16],int through) {
    if(!faces || count<=0 || count>WALL_DEBUG_MAX_FACES)return 0;
    if(!vbo->id)*vbo=rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX, RHI_UPDATE_STREAM, 0, NULL});
    if(!vbo->id)return 0;
    static float edges[WALL_DEBUG_MAX_FACES*18];
    for(int t=0;t<count;t++)for(int e=0;e<3;e++) {
        memcpy(edges+t*18+e*6,faces+t*9+e*3,3*sizeof(float));
        memcpy(edges+t*18+e*6+3,faces+t*9+(e+1)%3*3,3*sizeof(float));
    }
    float *const loc[]={&r->p->uUnlit,&r->p->uEmissiveTex,&r->p->uUseTex,&r->p->uSoft,&r->p->uAlpha,&r->p->uVista,&r->p->uUVCheck};
    float saved[7],matrix[16],old_color[3];
    for(int i=0;i<7;i++)saved[i] = *loc[i];
    ug2_copy(matrix, r->p->uMVP, 16);ug2_copy(old_color, r->p->uColor, 3);
    RhiStateSnapshot saved_state; rhi_cmd_save_state(&saved_state);
    const UG2EffectPipelines *ep = &pipelines_of(r)->effect;
    r->p->uUnlit = 1;r->p->uEmissiveTex = 0;r->p->uUseTex = 0;
    r->p->uSoft = 0;r->p->uVista = 0;r->p->uUVCheck = 0;
    ug2_copy(r->p->uColor, color, 3);ug2_copy(r->p->uMVP, mvp, 16);
    rhi_buffer_replace(*vbo,(size_t)count*27*sizeof(float),NULL);
    rhi_buffer_update(*vbo,0,(size_t)count*9*sizeof(float),faces);
    rhi_buffer_update(*vbo,(size_t)count*9*sizeof(float),(size_t)count*18*sizeof(float),edges);
    rhi_cmd_bind_vertex_buffer(0,*vbo,0);
    r->p->uAlpha = .10f;rhi_cmd_bind_pipeline(ep->walls[!through][0]);rhi_cmd_draw((uint32_t)count*3,0);
    r->p->uAlpha = .85f;rhi_cmd_bind_pipeline(ep->walls[!through][1]);rhi_cmd_draw((uint32_t)count*6,(uint32_t)count*3);
    for(int i=0;i<7;i++)*loc[i] = saved[i];
    ug2_copy(r->p->uMVP, matrix, 16);ug2_copy(r->p->uColor, old_color, 3);
    rhi_cmd_restore_state(&saved_state);
    return 2;
}

/* The UG2 uber shader, headlight shadow and frontend sources live in
 * src/shaders/ and are embedded by make (generated_shaders.h). */

/* ---- tiny 4x4 matrix (column-major) ---- */
void mat_mul(const float *a, const float *b, float *o) {
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) {
        float s = 0; for (int k = 0; k < 4; k++) s += a[k*4+j]*b[i*4+k]; o[i*4+j] = s;
    }
}
void mat_persp(float f, float ar, float n, float fa, float *m) {
    float t = 1.0f/tanf(f/2);
    memset(m, 0, 16*sizeof(float));
    m[0]=t/ar; m[5]=t; m[10]=(fa+n)/(n-fa); m[11]=-1; m[14]=2*fa*n/(n-fa);
}
static void vnorm(float *v){ float l=sqrtf(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]); if(l<1e-6f)l=1;
    v[0]/=l; v[1]/=l; v[2]/=l; }
void mat_trans(float x,float y,float z,float *m){
    float r[16]={1,0,0,0,0,1,0,0,0,0,1,0,x,y,z,1}; memcpy(m,r,sizeof r); }
void mat_rotz(float a, float *m){ float c=cosf(a),s=sinf(a);
    float r[16]={c,s,0,0, -s,c,0,0, 0,0,1,0, 0,0,0,1}; memcpy(m,r,sizeof r); }
/* Car model matrix: local +X = forward (heading), +Z = up (the ground normal),
   translated to pos + rideh along up. Forward is projected onto the plane
   perpendicular to up so the chassis banks with the road instead of staying
   level. up must be unit; a flat up=(0,0,1) reproduces mat_trans*mat_rotz. */
void mat_car(const float *pos, float heading, const float *up, float rideh, float *m){
    float f[3]={cosf(heading),sinf(heading),0};
    float d=f[0]*up[0]+f[1]*up[1]+f[2]*up[2];
    f[0]-=d*up[0]; f[1]-=d*up[1]; f[2]-=d*up[2]; vnorm(f);   /* forward in the plane */
    float l[3]={up[1]*f[2]-up[2]*f[1], up[2]*f[0]-up[0]*f[2], up[0]*f[1]-up[1]*f[0]}; /* left = up x fwd */
    float r[16]={ f[0],f[1],f[2],0,  l[0],l[1],l[2],0,  up[0],up[1],up[2],0,
        pos[0]+up[0]*rideh, pos[1]+up[1]*rideh, pos[2]+up[2]*rideh, 1 };
    memcpy(m,r,sizeof r);
}
void mat_car_footprint(const float pos[3],float heading,const float up[3],
                       const float bb[6],float length_scale,float width_scale,
                       float lift,float m[16]) {
    mat_car(pos,heading,up,lift,m);
    float sx=fmaxf(.5f,bb[3]-bb[0])*length_scale;
    float sy=fmaxf(.5f,bb[4]-bb[1])*width_scale;
    float x=(bb[0]+bb[3]-sx)*.5f,y=(bb[1]+bb[4]-sy)*.5f;
    for(int a=0;a<3;a++) {
        m[12+a]+=m[a]*x+m[4+a]*y;
        m[a]*=sx;m[4+a]*=sy;
    }
}

/* right-handed lookAt, column-major, up = world +Z */
void mat_lookat(const float *eye, const float *fwd, float *m) {
    float f[3]={fwd[0],fwd[1],fwd[2]}; vnorm(f);
    float up[3]={0,0,1};
    float s[3]={ f[1]*up[2]-f[2]*up[1], f[2]*up[0]-f[0]*up[2], f[0]*up[1]-f[1]*up[0] }; vnorm(s);
    float u[3]={ s[1]*f[2]-s[2]*f[1], s[2]*f[0]-s[0]*f[2], s[0]*f[1]-s[1]*f[0] };
    float r[16]={ s[0],u[0],-f[0],0,  s[1],u[1],-f[1],0,  s[2],u[2],-f[2],0,
        -(s[0]*eye[0]+s[1]*eye[1]+s[2]*eye[2]),
        -(u[0]*eye[0]+u[1]*eye[1]+u[2]*eye[2]),
          f[0]*eye[0]+f[1]*eye[1]+f[2]*eye[2], 1 };
    memcpy(m, r, sizeof r);
}

/* minimal PNG writer (dev screenshot). rgb is top-left origin, w*h*3. */
static void png_chunk(FILE *f, const char *tag, const unsigned char *d, uLong n) {
    unsigned char len[4] = { n>>24, n>>16, n>>8, n };
    fwrite(len, 1, 4, f);
    uLong crc = crc32(0, (const Bytef*)tag, 4);
    if (n) crc = crc32(crc, d, n);   /* crc32(crc, NULL, 0) returns 0, not crc */
    fwrite(tag, 1, 4, f); if (n) fwrite(d, 1, n, f);   /* IEND has d == NULL: fwrite(NULL, ...) is undefined even for 0 bytes */
    unsigned char c[4] = { crc>>24, crc>>16, crc>>8, crc };
    fwrite(c, 1, 4, f);
}
void write_png(const char *path, int w, int h, const unsigned char *rgb) {
    /* raw scanlines with filter byte 0 */
    uLong raw_n = (uLong)h * (1 + w*3);
    unsigned char *raw = malloc(raw_n);
    for (int y = 0; y < h; y++) {
        raw[y*(1+w*3)] = 0;
        memcpy(raw + y*(1+w*3) + 1, rgb + (size_t)y*w*3, w*3);
    }
    uLong comp_n = compressBound(raw_n);
    unsigned char *comp = malloc(comp_n);
    compress2(comp, &comp_n, raw, raw_n, 9);
    FILE *f = fopen(path, "wb");
    if (f) {
        fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
        unsigned char ihdr[13] = { w>>24,w>>16,w>>8,w, h>>24,h>>16,h>>8,h, 8,2,0,0,0 };
        png_chunk(f, "IHDR", ihdr, 13);
        png_chunk(f, "IDAT", comp, comp_n);
        png_chunk(f, "IEND", NULL, 0);
        fclose(f);
    }
    free(raw); free(comp);
}

int render_read_rgb(int w, int h, unsigned char *rgb) {
    return rhi_read_pixels(0, 0, w, h, RHI_READ_RGB8, rgb, 0) == RHI_OK;
}

/* Prefix an embedded shader body (not NUL-terminated) with this build's GLSL
 * header; the game owns the preamble, the backend gets finished text. */
static char *shader_text(const char *header, const unsigned char *body, unsigned len) {
    size_t n = strlen(header);
    char *t = (char *)malloc(n + len + 1);
    if (!t) return NULL;
    memcpy(t, header, n); memcpy(t + n, body, len); t[n + len] = 0;
    return t;
}
RhiShader render_shader_create(const char *label,
                               const char *vs_header, const unsigned char *vs, unsigned vs_len,
                               const char *fs_header, const unsigned char *fs, unsigned fs_len,
                               const char *const *attributes, uint32_t count,
                               const RhiParamLayout *const *blocks, uint32_t block_count) {
    char *v = shader_text(vs_header, vs, vs_len), *f = shader_text(fs_header, fs, fs_len);
    RhiShader out = {0};
    if (v && f)
        out = rhi_shader_create(&(RhiShaderDesc){ v, f, attributes, count, label,
                                                  blocks, block_count });
    free(v); free(f);
    return out;
}

/* Colour maps plus a depth renderbuffer work without depth-texture extensions.
 * ponytail: fixed 512px world-only maps; add vehicle casters when their renderer
 * supports receiving world-space lights. Alpha-blended surfaces do not cast. */
/* Parameters of src/shaders/headlight_shadow.* (std140 order). */
struct HeadlightShadowParams { float uMVP[16]; float uCutout, uRange; };
static const RhiParamField headlight_shadow_fields[] = {
    {"uMVP", RHI_PARAM_MAT4, offsetof(HeadlightShadowParams, uMVP), 1},
    {"uCutout", RHI_PARAM_FLOAT, offsetof(HeadlightShadowParams, uCutout), 1},
    {"uRange", RHI_PARAM_FLOAT, offsetof(HeadlightShadowParams, uRange), 1},
};
static const RhiParamLayout headlight_shadow_layout = {
    headlight_shadow_fields, 3, (uint32_t)sizeof(HeadlightShadowParams), "HeadlightShadowParams"
};

void free_headlight_shadows(HeadlightShadows *s) {
    for(int h=0;h<2;h++)rhi_texture_destroy(s->map[h]);
    rhi_texture_destroy(s->depth);rhi_texture_destroy(s->white);
    rhi_shader_destroy(s->shader);
    memset(s,0,sizeof *s);
}
static int headlight_shadow_init(HeadlightShadows *s) {
    static const char *const attributes[] = { "aPos", "aUV" };
    static const RhiParamLayout *const blocks[] = { &headlight_shadow_layout };
    s->shader=render_shader_create("headlight shadow",
        GLSL_VS_HEADER, src_shaders_headlight_shadow_vert, src_shaders_headlight_shadow_vert_len,
        GLSL_FS_HEADER, src_shaders_headlight_shadow_frag, src_shaders_headlight_shadow_frag_len,
        attributes, 2, blocks, 1);
    s->params=(HeadlightShadowParams *)rhi_shader_params(s->shader,0);
    if(!s->params)return 0;
    const RhiSampler nearest=rhi_sampler_create(&(RhiSamplerDesc){RHI_FILTER_NEAREST,RHI_FILTER_NEAREST,
        RHI_MIP_NONE,RHI_WRAP_CLAMP,RHI_WRAP_CLAMP,1.0f});
    for(int h=0;h<2;h++) {
        s->map[h]=rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,RHI_FORMAT_RGBA8,512,512,
            RHI_TEXTURE_SAMPLED|RHI_TEXTURE_COLOR_TARGET});
        if(!s->map[h].id || rhi_texture_upload(s->map[h],0,0,NULL,0)!=RHI_OK ||
           rhi_texture_set_sampler(s->map[h],nearest)!=RHI_OK)return 0;
    }
    unsigned char white[]={255,255,255};N2Tex tex={.w=1,.h=1,.rgb=white};s->white=upload_tex(&tex);
    s->depth=rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,RHI_FORMAT_D16,512,512,RHI_TEXTURE_DEPTH_TARGET});
    /* casters: BatchedVertex, depth test LESS with write, no blend, two-sided */
    RhiPipelineDesc d=world_pipeline_desc(s->shader);
    d.depth_compare=RHI_COMPARE_LESS;
    s->pipeline=rhi_pipeline_create(&d);
    return s->white.id && s->depth.id && s->pipeline.id;
}
int render_batch_in_view(const N2Batch *b,const float m[16]) {
    for(int axis=0;axis<3;axis++)for(int sign=-1;sign<=1;sign+=2) {
        float plane[4];for(int a=0;a<4;a++)plane[a]=m[a*4+3]+sign*m[a*4+axis];
        float best=plane[3];
        for(int a=0;a<3;a++)best+=plane[a]*(plane[a]>=0?b->bbox_max[a]:b->bbox_min[a]);
        if(best<-.01f)return 0;
    }
    return 1;
}

int render_headlight_shadows(const RProg *r,HeadlightShadows *s,const N2Batch *batches,int count) {
    float gain;ug2_copy(&gain, &r->p->uHeadGain, 1);
    r->p->uHeadShadow = 0.0f;
    if(gain<=0 || s->failed)return s->failed?-1:0;
    float pos[2][4],forward[3],right[3],up[3],shape[4];
    /* Inputs come from the CPU uniform mirror of render_headlights' writes;
       the mirror keeps the 2-element uHeadPos array contiguous. */
    ug2_copy(pos[0], r->p->uHeadPos[0], 8);
    ug2_copy(forward, r->p->uHeadForward, 3);ug2_copy(right, r->p->uHeadRight, 3);
    ug2_copy(up, r->p->uHeadUp, 3);ug2_copy(shape, r->p->uHeadShape, 4);
    RhiStateSnapshot saved; rhi_cmd_save_state(&saved);
    int draws=0;float matrices[2][16];
    if(!s->shader.id && !headlight_shadow_init(s)) {
        free_headlight_shadows(s);s->failed=1;
        fprintf(stderr,"Headlight shadows unavailable; retaining unshadowed beams.\n");
        draws=-1;goto restore;
    }
    rhi_cmd_bind_pipeline(s->pipeline);
    s->params->uRange=shape[3];
    for(int h=0;h<2;h++) {
        float dir[3],vertical[3],view[16]={0},projection[16];
        for(int a=0;a<3;a++){dir[a]=forward[a]-up[a]*shape[2];vertical[a]=up[a]+forward[a]*shape[2];}
        vnorm(dir);vnorm(vertical);view[15]=1;
        for(int a=0;a<3;a++) {
            view[a*4]=right[a];view[a*4+1]=vertical[a];view[a*4+2]=-dir[a];
            view[12]-=right[a]*pos[h][a];view[13]-=vertical[a]*pos[h][a];view[14]+=dir[a]*pos[h][a];
        }
        mat_persp(2*atanf(shape[1]*1.15f),shape[0]/shape[1],.05f,shape[3],projection);
        mat_mul(projection,view,matrices[h]);
        /* far = white, depth 1 */
        if(rhi_cmd_begin_pass(&(RhiPassDesc){{s->map[h],0},{s->depth,0},RHI_LOAD_CLEAR,RHI_LOAD_CLEAR,
                                             {1,1,1,1},1.0f})!=RHI_OK) {
            free_headlight_shadows(s);s->failed=1;
            fprintf(stderr,"Headlight shadows unavailable; retaining unshadowed beams.\n");
            draws=-1;goto restore;
        }
        if(pos[h][3]>=.5f) {
            ug2_copy(s->params->uMVP,matrices[h],16);
            for(int i=0;i<count;i++) {
                const N2Batch *b=batches+i;
                if(b->drawmode!=N2_DRAW_OPAQUE && b->drawmode!=N2_DRAW_CUTOUT)continue;
                if(!render_batch_in_view(b,matrices[h]))continue;
                rhi_cmd_bind_texture(0,b->tex.id?b->tex:s->white);
                s->params->uCutout=b->tex.id && b->drawmode==N2_DRAW_CUTOUT?1.0f:0.0f;
                render_draw_batch(b);draws++;
            }
        }
        rhi_cmd_end_pass();
    }
restore:
    if(draws>=0) {
        ug2_copy(r->p->uHeadShadowMVP[0], matrices[0], 16*2);
        /* Units 1 and 2 are reserved for the two maps; ordinary textures use 0.
           The maps are this helper's output: they stay bound after the restore. */
        for(int h=0;h<2;h++)rhi_state_set_texture(&saved,1+(uint32_t)h,s->map[h]);
        r->p->uHeadShadowMap[0] = 1;r->p->uHeadShadowMap[1] = 2;
        r->p->uHeadShadow = 1.0f;
    }
    rhi_cmd_restore_state(&saved);
    return draws;
}

void render_headlights(const RProg *r, const float model[16], const float anchors[4][4],
                       int high, float pitch, float range, float gain) {
    float pos[2][4];
    for(int b=0;b<2;b++) {
        for(int a=0;a<3;a++)pos[b][a]=model[a]*anchors[b][0]+model[4+a]*anchors[b][1]+
                                    model[8+a]*anchors[b][2]+model[12+a];
        pos[b][3]=anchors[b][3];
    }
    ug2_copy(r->p->uHeadPos[0], &pos[0][0], 4*2);
    ug2_copy(r->p->uHeadForward, model, 3);
    ug2_copy(r->p->uHeadRight, model+4, 3);
    ug2_copy(r->p->uHeadUp, model+8, 3);
    ug2_vec4(r->p->uHeadShape, high?.20f:.38f, high?.095f:.12f, tanf(pitch*3.14159265f/180.0f), fmaxf(range,1.0f));
    r->p->uHeadLow = high?0.0f:1.0f;
    r->p->uHeadGain = fmaxf(gain,0.0f);
    r->p->uHeadShadow = 0.0f; /* maps must be refreshed for this pose */
}

/* Low-detail headlights in the original game's manner: the pool texture laid on
 * the road ahead of the car, additive. The caller samples the road height at the
 * grid corners from render_headlight_pool_frame, so the pool follows slopes while
 * only its own pixels are shaded; redrawing the nearby world cost more than the
 * per-pixel beams on dense city blocks. Pool size and offset come from render_pool. */
/* Matched by eye to a retail night capture: a cool white patch about two and a
 * half car widths across that fades out three car lengths ahead. */
RenderPool render_pool = { 15.0f, 10.0f, 1.6f, { 0.84f, 0.92f, 1.0f }, 0.55f };
/* Gameplay view 9: 0x5c2c9a..0x5c2ec5 and 0x5c7f96..0x5c8079.
 * The retail view uses world up, including for a banked car. */
void render_headlight_projector(const float position[3],const float model[16],
                                float origin[3],float fwd[3],float right[3],float shape[4]) {
    for(int i=0;i<3;i++) {
        origin[i]=position[i]+0.75f*model[8+i];
        fwd[i]=model[i];
    }
    fwd[2]-=0.1f;
    vnorm(fwd);
    /* The view builder crosses negative world up with forward. */
    right[0]=fwd[1]; right[1]=-fwd[0]; right[2]=0.0f;
    vnorm(right);
    /* Retail quantizes FOV to turn units, including each half-angle. */
    const float turn=6.283185307179586f/65536.0f;
    const float fov=floorf(2.5f*10430.3779296875f);
    shape[0]=1.0f/tanf(floorf(fov*0.5f)*turn);
    shape[1]=1.0f/tanf(floorf(fov*0.6002401113510132f*0.5f)*turn);
    shape[2]=1.0f; shape[3]=100.0f;
}
int render_headlight_footprint(const float origin[3],const float fwd[3],
                               const float right[3],const float shape[4],
                               float plane_z,float corners[4][3],float depth[4]) {
    float up[3]={right[1]*fwd[2]-right[2]*fwd[1],
                 right[2]*fwd[0]-right[0]*fwd[2],
                 right[0]*fwd[1]-right[1]*fwd[0]};
    if(fabsf(shape[0])<1e-8f || fabsf(shape[1])<1e-8f)return 0;
    for(int k=0;k<4;k++) {
        float u=(k&1)?0.5f:-0.5f, v=(k&2)?0.5f:-0.5f;
        float ray[3];
        for(int i=0;i<3;i++)ray[i]=fwd[i]+u*right[i]/shape[0]+v*up[i]/shape[1];
        if(fabsf(ray[2])<1e-8f)return 0;
        depth[k]=(plane_z-origin[2])/ray[2];
        for(int i=0;i<3;i++)corners[k][i]=origin[i]+depth[k]*ray[i];
    }
    return 1;
}
void render_headlight_pool_frame(const float model[16],int high,float origin[3],
                                 float fwd[3],float right[3],float size[2]) {
    fwd[0]=model[0];fwd[1]=model[1];fwd[2]=0;right[0]=model[4];right[1]=model[5];right[2]=0;
    float lf=sqrtf(fwd[0]*fwd[0]+fwd[1]*fwd[1]),lr=sqrtf(right[0]*right[0]+right[1]*right[1]);
    for(int i=0;i<2;i++){fwd[i]/=lf>1e-4f?lf:1;right[i]/=lr>1e-4f?lr:1;}
    const float lead=render_pool.lead;
    size[0]=render_pool.length*(high?1.4f:1.0f);size[1]=render_pool.width*(high?1.1f:1.0f);
    origin[0]=model[12]+fwd[0]*lead;origin[1]=model[13]+fwd[1]*lead;origin[2]=model[14];
}

/* Pool grid geometry for one frame: the corner positions and, beside them, the
 * normals the shader's facing fade reads (see the uVista>2.5 branch of ug2.frag).
 * A flat road yields exactly (0,0,1) everywhere, so the drawn light matches the
 * old static-up normals; a kerb, a slope or a wall top tilts them and fades out.
 * A cell whose four corners straddle a step taller than RENDER_POOL_STEP_Z
 * (the wall top over the road it runs down) drags every corner it touches below
 * the fade's lower bound, so the shared-vertex grid cannot leave that cell lit
 * through its neighbours. Shared here so the draw and the tools' test agree. */
void render_pool_grid(const float corners[RENDER_POOL_VERTS*3],float vertex[RENDER_POOL_VERTS*5],
                      float normal[RENDER_POOL_VERTS*3]) {
    enum { W = RENDER_POOL_COLS + 1 };
    for(int v=0;v<RENDER_POOL_VERTS;v++){
        vertex[v*5]=corners[v*3];vertex[v*5+1]=corners[v*3+1];vertex[v*5+2]=corners[v*3+2];
        vertex[v*5+3]=vertex[v*5+4]=0;
    }
    for(int v=0;v<RENDER_POOL_VERTS;v++)normal[v*3+2]=1.0f;
    for(int a=0;a<=RENDER_POOL_ROWS;a++)
        for(int b=0;b<=RENDER_POOL_COLS;b++) {
            /* one-sided at the grid border, centred inside: the cross product of
               the two diagonals of the cell diamond is up on a flat grid */
            int b0=b>0?b-1:b,b1=b<RENDER_POOL_COLS?b+1:b;
            int a0=a>0?a-1:a,a1=a<RENDER_POOL_ROWS?a+1:a;
            const float *p=corners+(a*W+b1)*3,*q=corners+(a*W+b0)*3;
            const float *l=corners+(a1*W+b)*3,*h=corners+(a0*W+b)*3;
            float ux=p[0]-q[0],uy=p[1]-q[1],uz=p[2]-q[2];
            float vx=l[0]-h[0],vy=l[1]-h[1],vz=l[2]-h[2];
            float nx=uy*vz-uz*vy,ny=uz*vx-ux*vz,nz=ux*vy-uy*vx;
            if(nz<0.0f){nx=-nx;ny=-ny;nz=-nz;}  /* terrain inverted: fade, never light */
            float len=sqrtf(nx*nx+ny*ny+nz*nz);
            float *n=normal+(a*W+b)*3;
            if(len<1e-6f){n[0]=n[1]=0.0f;n[2]=-1.0f;}   /* collapsed cell: no light */
            else{n[0]=nx/len;n[1]=ny/len;n[2]=nz/len;}
        }
    for(int a=0;a<RENDER_POOL_ROWS;a++)
        for(int b=0;b<RENDER_POOL_COLS;b++) {
            const float *c00=corners+(a*W+b)*3,*c01=corners+(a*W+b+1)*3;
            const float *c10=corners+((a+1)*W+b)*3,*c11=corners+((a+1)*W+b+1)*3;
            float lo=c00[2],hi=c00[2];
            const float *z[3]={c01,c10,c11};
            for(int k=0;k<3;k++) {
                if(z[k][2]<lo)lo=z[k][2];
                if(z[k][2]>hi)hi=z[k][2];
            }
            if(hi-lo<=RENDER_POOL_STEP_Z)continue;
            const int idx[4]={a*W+b,a*W+b+1,(a+1)*W+b,(a+1)*W+b+1};
            for(int k=0;k<4;k++){
                float *n=normal+idx[k]*3;
                if(n[2]>RENDER_POOL_FADE_Z){n[0]=0.0f;n[1]=0.0f;n[2]=RENDER_POOL_FADE_Z;}
            }
        }
}

int render_headlight_pool(const RProg *r,const float model[16],const float mvp[16],
                          RhiTexture texture,float gain,int high,const float *corners) {
    enum { NI = RENDER_POOL_ROWS * RENDER_POOL_COLS * 6 };
    static GpuMesh mesh;   /* one shared grid: no overlap, so additive light never doubles */
    if(!texture.id || gain<=0.0f || !corners)return 0;
    if(!mesh.vbo.id) {
        enum { W = RENDER_POOL_COLS + 1 };
        uint16_t index[NI];int n=0;
        for(int a=0;a<RENDER_POOL_ROWS;a++)
            for(int b=0;b<RENDER_POOL_COLS;b++) {
                uint16_t p=(uint16_t)(a*W+b),f=(uint16_t)(p+W);
                /* right before forward so the grid faces up through culling */
                index[n++]=p;index[n++]=(uint16_t)(p+1);index[n++]=(uint16_t)(f+1);
                index[n++]=p;index[n++]=(uint16_t)(f+1);index[n++]=f;
            }
        mesh.vbo=rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX,RHI_UPDATE_STREAM,RENDER_POOL_VERTS*5*sizeof(float),NULL});
        mesh.nbo=rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX,RHI_UPDATE_STREAM,RENDER_POOL_VERTS*3*sizeof(float),NULL});
        mesh.ibo=rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_INDEX,RHI_UPDATE_STATIC,sizeof index,index});
        mesh.nidx=NI;
        if(!mesh.vbo.id || !mesh.nbo.id || !mesh.ibo.id)return 0;
    }
    float vertex[RENDER_POOL_VERTS*5],normal[RENDER_POOL_VERTS*3];
    render_pool_grid(corners,vertex,normal);
    rhi_buffer_replace(mesh.vbo,sizeof vertex,vertex);
    rhi_buffer_replace(mesh.nbo,sizeof normal,normal);
    float origin[3],fwd[3],right[3],size[2];
    render_headlight_pool_frame(model,high,origin,fwd,right,size);
    float saved_head[2][4],saved_shape[4],saved_fwd[3],saved_right[3],saved_color[3];
    ug2_copy(saved_head[0],r->p->uHeadPos[0],8);ug2_copy(saved_shape,r->p->uHeadShape,4);
    ug2_copy(saved_fwd,r->p->uHeadForward,3);ug2_copy(saved_right,r->p->uHeadRight,3);
    ug2_copy(saved_color,r->p->uColor,3);
    RhiStateSnapshot saved;rhi_cmd_save_state(&saved);
    /* GpuMesh vertex layout: the car halo pipeline, additive, depth tested, no write */
    rhi_cmd_bind_pipeline(pipelines_of(r)->car.halo);
    render_model(r,NULL);ug2_copy(r->p->uMVP,mvp,16);
    float head[4]={origin[0],origin[1],origin[2],0};
    ug2_copy(r->p->uHeadPos[0],head,4);
    ug2_copy(r->p->uHeadForward,fwd,3);ug2_copy(r->p->uHeadRight,right,3);
    ug2_vec4(r->p->uHeadShape,size[0],size[1],RENDER_POOL_BAND,0.0f);
    gain*=render_pool.strength;
    ug2_vec3(r->p->uColor,gain*render_pool.tint[0],gain*render_pool.tint[1],gain*render_pool.tint[2]);
    r->p->uVista=3.0f;r->p->uUseTex=1.0f;r->p->uAlpha=1.0f;r->p->uHeadGain=0.0f;
    rhi_cmd_bind_texture(0,texture);
    render_draw_gpumesh(&mesh);
    r->p->uVista=0.0f;
    ug2_copy(r->p->uHeadPos[0],saved_head[0],8);ug2_copy(r->p->uHeadShape,saved_shape,4);
    ug2_copy(r->p->uHeadForward,saved_fwd,3);ug2_copy(r->p->uHeadRight,saved_right,3);
    ug2_copy(r->p->uColor,saved_color,3);
    rhi_cmd_restore_state(&saved);
    return 1;
}

void render_tail_lamp(const RProg *r,RhiTexture texture,int running,int braking,
                      int boost,float gain) {
    int on=running || braking,hot=braking || boost;
    float level=on?fmaxf(gain,0.0f):0.0f;
    r->p->uUnlit = 0.0f;
    ug2_vec3(r->p->uColor, .17f, .020f, .016f);
    ug2_vec3(r->p->uEmissive, (hot?1.00f:.62f)*level, (hot?.16f:.05f)*level, (hot?.10f:.04f)*level);
    r->p->uSpec = .26f;r->p->uEnv = .16f;
    r->p->uGloss = 20.0f;r->p->uClearcoat = 0.0f;
    r->p->uDecal = 0.0f;r->p->uUseTex = texture.id?1.0f:0.0f;
    if(texture.id)rhi_cmd_bind_texture(0,texture);
}

void render_model(const RProg *r,const float model[16]) {
    static const float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    ug2_copy(r->p->uModel, model?model:identity, 16);
}

static const RhiParamLayout *const ug2_blocks[] = { &ug2_params_layout };

RProg render_program(void) {
    static const char *const attributes[] = { "aPos", "aUV", "aNor", "aColor" };
    RProg r;
    r.shader = render_shader_create("ug2",
        GLSL_VS_HEADER, src_shaders_ug2_vert, src_shaders_ug2_vert_len,
        GLSL_FS_HEADER, src_shaders_ug2_frag, src_shaders_ug2_frag_len, attributes, 4,
        ug2_blocks, 1);
    r.prog = rhi_shader_native_program(r.shader);
    r.p = (UG2Params *)rhi_shader_params(r.shader, 0);
    if (!r.p) {   /* no usable shader: keep writes harmless, draws show nothing */
        static UG2Params unused;
        r.p = &unused;
    }
    render_model(&r,NULL);
    r.p->uReflectionColor = 3; r.p->uReflectionDepth = 4;
    r.p->uEnvCube = 5;r.p->uEnvReady = 0;
    r.p->uHeadShadowMap[0] = 0;r.p->uHeadShadowMap[1] = 0;
    r.p->uHeadShadow = 0.0f;
    r.p->uHeadGain = 0.0f;
    r.p->uAlpha = 1.0f; r.p->uSoft = 0.0f; r.p->uSpec = 0.0f;
    r.p->uDecal = 0.0f; r.p->uRimTint = 0.0f;
    ug2_vec3(r.p->uEmissive, 0.0f, 0.0f, 0.0f);
    ug2_vec3(r.p->uFogColor, 0.06f, 0.07f, 0.11f); r.p->uFogDensity = 0.0f;
    ug2_vec3(r.p->uCamPos, 0, 0, 0); r.p->uEnv = 0.0f;
    r.p->uUVCheck = 0.0f;
    r.p->uGloss = 20.0f;
    r.p->uFlipN = 0.0f;
    r.p->uAlphaTest = 0.0f;
    r.p->uTextureAlpha = 0.0f;
    r.p->uEmissiveTex = 0.0f;
    ug2_vec3(r.p->uLight, N2_SUN_X, N2_SUN_Y, N2_SUN_Z);
    return r;
}

/* Authored car normals preserve smoothing across material/UV seams. Generated
 * geometry and invalid source normals use area-weighted face accumulation;
 * nor must hold nverts*3 floats, zeroed by the caller. */
static void mesh_normals(const N2Mesh *m, float *nor) {
    for (int t = 0; t + 2 < m->nidx; t += 3) {
        int a=m->idx[t], b=m->idx[t+1], c=m->idx[t+2];
        float *pa=m->verts+a*5,*pb=m->verts+b*5,*pc=m->verts+c*5;
        float ux=pb[0]-pa[0],uy=pb[1]-pa[1],uz=pb[2]-pa[2];
        float vx=pc[0]-pa[0],vy=pc[1]-pa[1],vz=pc[2]-pa[2];
        float nx=uy*vz-uz*vy,ny=uz*vx-ux*vz,nz=ux*vy-uy*vx;
        int ii[3]={a,b,c};
        for(int e=0;e<3;e++){ nor[ii[e]*3]+=nx; nor[ii[e]*3+1]+=ny; nor[ii[e]*3+2]+=nz; }
    }
    for (int v=0;v<m->nverts;v++){ float*np=nor+v*3;
        if(m->authored_normals) {
            const float *source=m->verts+m->nverts*5+v*3;
            float len2=source[0]*source[0]+source[1]*source[1]+source[2]*source[2];
            if(isfinite(len2) && len2>1e-12f)memcpy(np,source,3*sizeof(float));
        }
        float l=sqrtf(np[0]*np[0]+np[1]*np[1]+np[2]*np[2]); if(l<1e-6f)l=1;
        np[0]/=l; np[1]/=l; np[2]/=l; }
}

void free_scene_gpu(GpuMesh *gm, int count) {
    if (!gm) return;
    for (int i = 0; i < count; i++) {
        rhi_buffer_destroy(gm[i].vbo);
        rhi_buffer_destroy(gm[i].nbo);
        rhi_buffer_destroy(gm[i].cbo);
        rhi_buffer_destroy(gm[i].ibo);
    }
    free(gm);
}

/* Upload meshes with per-vertex normals; any failure releases every buffer and
 * returns NULL. */
GpuMesh *upload_scene(N2Scene *s) {
    GpuMesh *gm = (GpuMesh *)calloc(s->count, sizeof(GpuMesh));
    if (!gm) return NULL;
    for (int i = 0; i < s->count; i++) {
        N2Mesh *m = &s->meshes[i];
        if (m->cat == N2_COLLISION) continue;
        N2Mesh rounded={0};
        if (n2_round_wheel_tyre(m,&rounded)) m=&rounded;
        float *nor = (float *)calloc(m->nverts * 3, sizeof(float));
        if (!nor) {
            free(rounded.verts); free(rounded.idx);
            free_scene_gpu(gm, s->count);
            return NULL;
        }
        mesh_normals(m, nor);
        gm[i].vbo = rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX, RHI_UPDATE_STATIC, m->nverts*5*sizeof(float), m->verts});
        gm[i].nbo = rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX, RHI_UPDATE_STATIC, m->nverts*3*sizeof(float), nor});
        if (m->vcol)
            gm[i].cbo = rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX, RHI_UPDATE_STATIC, (size_t)m->nverts*4, m->vcol});
        gm[i].ibo = rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_INDEX, RHI_UPDATE_STATIC, m->nidx*sizeof(uint16_t), m->idx});
        gm[i].nidx = m->nidx; gm[i].cat = m->cat; gm[i].texkey = m->texkey;
        gm[i].trim = m->trim; gm[i].draw_mode = m->draw_mode;
        gm[i].car_material = m->car_material;
        gm[i].car_material_flags = m->car_material_flags_valid ?
            m->car_material_flags : N2_CAR_MAT_GATES;
        free(nor);
        free(rounded.verts); free(rounded.idx);
        if (!gm[i].vbo.id || !gm[i].nbo.id || !gm[i].ibo.id || (m->vcol && !gm[i].cbo.id)) {
            free_scene_gpu(gm, s->count);
            return NULL;
        }
    }
    return gm;
}

/* ---- static-world batching ---- */

/* key holds the GL texture name so the batch order stays as it was; tex is
 * the handle the batch keeps. */
typedef struct { uint64_t key; int idx; unsigned char group; RhiTexture tex; } BSortEnt;
static int bsort_cmp(const void *a, const void *b) {
    const BSortEnt *aa = (const BSortEnt *)a, *bb = (const BSortEnt *)b;
    if (aa->key != bb->key) return aa->key < bb->key ? -1 : 1;
    if (aa->group != bb->group) return aa->group < bb->group ? -1 : 1;
    return aa->idx < bb->idx ? -1 : aa->idx > bb->idx;   /* scenery ranges count on this order */
}
static int btex_cmp(const void *a, const void *b) {   /* final texture order */
    /* native ids, not handles: keeps the order (and so the image) unchanged. */
    uint32_t ta = rhi_texture_native_id(((const N2Batch *)a)->tex),
             tb = rhi_texture_native_id(((const N2Batch *)b)->tex);
    return ta < tb ? -1 : ta > tb ? 1 : 0;
}

#define BATCH_CELL     256.0f   /* grid cell edge, metres */
#define BATCH_MAXVERTS 65535    /* u16 indices (GLES2: no u32 without ext) */

/* Milestone 75: the VBO layout world_pipeline_desc() hardcodes must equal the struct's
 * real layout. Compile-time (C99: negative array size, not C11 _Static_assert),
 * so a field reorder becomes a build error instead of scrambled attributes. */
typedef char n2_batchvertex_layout_check[
    (offsetof(BatchedVertex, pos)    ==  0 &&
     offsetof(BatchedVertex, uv)     == 12 &&
     offsetof(BatchedVertex, normal) == 20 &&
     offsetof(BatchedVertex, col)    == 32 &&
     sizeof(BatchedVertex)           == 36) ? 1 : -1];

/* Milestone 79: dump one batch's member list, in the exact order
 * upload_world_batches partitioned it -- this runs inside batch_emit, so the
 * (ent, i0, i1) run IS the production run; nothing is re-sorted or re-derived. */
static void batch_members_report(const N2Scene *s, const BSortEnt *ent, int i0, int i1,
                                 int bidx, RhiTexture tex, const N2Batch *bref) {
    (void)bref;
    printf("MILESTONE: 79\n");
    printf("batch index   %d\n", bidx);
    printf("texkey        %08x   gl_tex %u   nmesh %d\n",
           s->meshes[ent[i0].idx].texkey, (unsigned)rhi_texture_native_id(tex), i1 - i0);
    float mn[3] = {1e30f,1e30f,1e30f}, mx[3] = {-1e30f,-1e30f,-1e30f};
    for (int k = i0; k < i1; k++) {
        const N2Mesh *m = &s->meshes[ent[k].idx];
        for (int v = 0; v < m->nverts; v++)
            for (int c = 0; c < 3; c++) {
                float p = m->verts[v*5+c];
                if (p < mn[c]) { mn[c] = p; } if (p > mx[c]) mx[c] = p;
            }
    }
    printf("bounds        x[%.1f %.1f] y[%.1f %.1f] z[%.1f %.1f]\n",
           mn[0], mx[0], mn[1], mx[1], mn[2], mx[2]);
    printf("%5s  %-30s %-9s %-44s %8s\n",
           "mesh", "asset name", "class", "bounds x/y/z", "tris");
    for (int k = i0; k < i1; k++) {
        const N2Mesh *m = &s->meshes[ent[k].idx];
        float a[3] = {1e30f,1e30f,1e30f}, b[3] = {-1e30f,-1e30f,-1e30f};
        for (int v = 0; v < m->nverts; v++)
            for (int c = 0; c < 3; c++) {
                float p = m->verts[v*5+c];
                if (p < a[c]) { a[c] = p; } if (p > b[c]) b[c] = p;
            }
        char bb[64];
        snprintf(bb, sizeof bb, "[%.0f %.0f][%.0f %.0f][%.1f %.1f]",
                 a[0], b[0], a[1], b[1], a[2], b[2]);
        printf("%5d  %-30s %-9s %-44s %8d\n",
               ent[k].idx, m->sname[0] ? m->sname : "(unnamed)",
               n2_scen_name(m->scen), bb, m->nidx / 3);
    }
}

/* Verify one source mesh survived the merge into `bv`/`bi` byte-exactly. */
static void batch_audit_report(const N2Scene *s, const BSortEnt *ent, int i0, int i1,
                               const BatchedVertex *bv, const uint16_t *bi,
                               int bidx, const char *want) {
    int vo = 0, io = 0;
    for (int k = i0; k < i1; k++) {
        const N2Mesh *m = &s->meshes[ent[k].idx];
        if (strcmp(m->sname, want)) { vo += m->nverts; io += m->nidx; continue; }

        int bad_pos = 0, bad_idx = 0, first_bad = -1;
        for (int v = 0; v < m->nverts; v++) {
            const float *p = m->verts + v*5;
            const BatchedVertex *o = &bv[vo + v];
            if (memcmp(o->pos, p, 3*sizeof(float))) {
                bad_pos++; if (first_bad < 0) first_bad = v;
            }
        }
        for (int t = 0; t < m->nidx; t++)
            if (bi[io + t] != (uint16_t)(m->idx[t] + vo)) bad_idx++;

        printf("MILESTONE: 75\n");
        printf("mesh name                        %s\n", m->sname);
        printf("source mesh index                %d\n", ent[k].idx);
        printf("source vertex count / index count %d / %d\n", m->nverts, m->nidx);
        printf("source first 3 position vertices ");
        for (int v = 0; v < 3 && v < m->nverts; v++)
            printf("(%.4f %.4f %.4f) ", m->verts[v*5], m->verts[v*5+1], m->verts[v*5+2]);
        printf("\nsource first 3 indices           ");
        for (int t = 0; t < 3 && t < m->nidx; t++) printf("%u ", m->idx[t]);
        printf("\nselected batch index             %d\n", bidx);
        printf("batch source-mesh count          %d\n", i1 - i0);
        printf("batched vertex offset            %d\n", vo);
        printf("batched first 3 corresponding position vertices ");
        for (int v = 0; v < 3 && v < m->nverts; v++)
            printf("(%.4f %.4f %.4f) ", bv[vo+v].pos[0], bv[vo+v].pos[1], bv[vo+v].pos[2]);
        printf("\nbatched remapped first 3 indices ");
        for (int t = 0; t < 3 && t < m->nidx; t++) printf("%u ", bi[io + t]);
        printf("\nvertex layout   pos@%d uv@%d normal@%d col@%d stride %d\n",
               (int)offsetof(BatchedVertex, pos), (int)offsetof(BatchedVertex, uv),
               (int)offsetof(BatchedVertex, normal), (int)offsetof(BatchedVertex, col),
               (int)sizeof(BatchedVertex));
        /* M98: UVs travel in the same vertex, so verify them the same way and
           report the ranges the sampler will actually see. Diagnostic only. */
        { int bad_uv = 0;
          float su0=1e30f, sv0=1e30f, su1=-1e30f, sv1=-1e30f;
          float bu0=1e30f, bv0=1e30f, bu1=-1e30f, bv1=-1e30f;
          float x0=1e30f, y0=1e30f, z0=1e30f, x1=-1e30f, y1=-1e30f, z1=-1e30f;
          for (int v = 0; v < m->nverts; v++) {
              const float *p = m->verts + v*5;
              const BatchedVertex *o = &bv[vo + v];
              if (memcmp(o->uv, p + 3, 2*sizeof(float))) bad_uv++;
              if (p[3]<su0){ su0=p[3]; } if (p[3]>su1)su1=p[3];
              if (p[4]<sv0){ sv0=p[4]; } if (p[4]>sv1)sv1=p[4];
              if (o->uv[0]<bu0){ bu0=o->uv[0]; } if (o->uv[0]>bu1)bu1=o->uv[0];
              if (o->uv[1]<bv0){ bv0=o->uv[1]; } if (o->uv[1]>bv1)bv1=o->uv[1];
              if (p[0]<x0){ x0=p[0]; } if (p[0]>x1)x1=p[0];
              if (p[1]<y0){ y0=p[1]; } if (p[1]>y1)y1=p[1];
              if (p[2]<z0){ z0=p[2]; } if (p[2]>z1)z1=p[2];
          }
          printf("texkey                           %08x\n", m->texkey);
          printf("source UV  min/max               u[%.4f %.4f] v[%.4f %.4f]  span %.3f x %.3f\n",
                 su0, su1, sv0, sv1, su1-su0, sv1-sv0);
          printf("batched UV min/max               u[%.4f %.4f] v[%.4f %.4f]\n",
                 bu0, bu1, bv0, bv1);
          printf("world span                       X %.3f Y %.3f Z %.3f  (m)\n",
                 x1-x0, y1-y0, z1-z0);
          printf("texels per metre (u,v vs X,Y)    %.4f / %.4f  [UV span / world span]\n",
                 (x1-x0) > 1e-6f ? (su1-su0)/(x1-x0) : 0.0f,
                 (y1-y0) > 1e-6f ? (sv1-sv0)/(y1-y0) : 0.0f);
          printf("UVs mismatched                   %d/%d\n", bad_uv, m->nverts);
        }
        printf("positions mismatched %d/%d   indices mismatched %d/%d",
               bad_pos, m->nverts, bad_idx, m->nidx);
        if (first_bad >= 0) printf("   (first bad vertex %d)", first_bad);
        printf("\nmax remapped index %d vs batch vertex ceiling %d\n",
               (int)(m->idx[0] + vo), BATCH_MAXVERTS);
        printf("RESULT: %s\n", (bad_pos || bad_idx) ? "MISMATCH" : "MATCH");
        return;
    }
}

static int batch_mesh_vertices(const N2Mesh *m,BatchedVertex *out) {
    float *nor=calloc((size_t)m->nverts*3,sizeof *nor);if(!nor)return 0;
    mesh_normals(m, nor);          /* per source mesh: no cross-mesh smoothing */
    for (int v = 0; v < m->nverts; v++) {
        BatchedVertex *o = &out[v]; const float *p = m->verts + v*5;
        o->pos[0]=p[0]; o->pos[1]=p[1]; o->pos[2]=p[2];
        o->uv[0]=p[3];  o->uv[1]=p[4];
        o->normal[0]=nor[v*3]; o->normal[1]=nor[v*3+1]; o->normal[2]=nor[v*3+2];
        if (m->vcol) { o->col[0]=m->vcol[v*4]; o->col[1]=m->vcol[v*4+1];
                       o->col[2]=m->vcol[v*4+2]; o->col[3]=m->vcol[v*4+3]; }
        else { o->col[0]=o->col[1]=o->col[2]=o->col[3]=255; }  /* neutral */
    }
    free(nor);return 1;
}

/* Compute the size of a source run before allocating or adding it to a page. */
static int batch_counts(const N2Scene *s, const BSortEnt *ent, int i0, int i1,
                        int *nv, int *ni, int *has_props) {
    int v=0, n=0, prop=0;
    for (int k=i0;k<i1;k++) {
        const N2Mesh *m=&s->meshes[ent[k].idx];
        if (m->nverts<0 || m->nidx<0 || m->nverts>INT_MAX-v || m->nidx>INT_MAX-n)
            return 0;
        v+=m->nverts; n+=m->nidx; prop|=m->prop_id!=0;
    }
    *nv=v; *ni=n; if(has_props)*has_props=prop;
    return 1;
}

/* Fill a single batch into caller-owned arrays. Indices remain local to it. */
static int batch_fill(const N2Scene *s, const BSortEnt *ent, int i0, int i1,
                      RhiTexture tex, N2Batch *b, int bidx, const char *audit,
                      const unsigned char *mtexmode, BatchedVertex *bv, uint16_t *bi,
                      int ni) {
    float mn[3] = {1e30f,1e30f,1e30f}, mx[3] = {-1e30f,-1e30f,-1e30f};
    int vo = 0, io = 0;
    for (int k = i0; k < i1; k++) {
        const N2Mesh *m = &s->meshes[ent[k].idx];
        if(!batch_mesh_vertices(m,bv+vo))return 0;
        for(int v=0;v<m->nverts;v++)for(int c=0;c<3;c++) {
            float p=m->verts[v*5+c];
            mn[c]=fminf(mn[c],p);mx[c]=fmaxf(mx[c],p);
        }
        for (int t = 0; t < m->nidx; t++) bi[io + t] = (uint16_t)(m->idx[t] + vo);
        vo += m->nverts; io += m->nidx;
    }
    if (audit && audit[0] != '#') batch_audit_report(s, ent, i0, i1, bv, bi, bidx, audit);
    memset(b, 0, sizeof *b);
    for(int k=i0;k<i1;k++)b->nprops+=s->meshes[ent[k].idx].prop_id!=0;
    if(b->nprops) {
        b->props=calloc((size_t)b->nprops,sizeof *b->props);
        if(!b->props) {
            memset(b,0,sizeof *b);return 0;
        }
        int vertex=0,prop=0;
        for(int k=i0;k<i1;k++) {
            const N2Mesh *m=s->meshes+ent[k].idx;
            if(m->prop_id)b->props[prop++]=(PropBatchRange){ent[k].idx,vertex,m->prop_revision};
            vertex+=m->nverts;
        }
    }
    b->index_count = ni; b->tex = tex; b->nmesh = i1 - i0; b->emit_idx = bidx;
    b->wettable = n2_world_reflective(&s->meshes[ent[i0].idx]);
    b->texkey = s->meshes[ent[i0].idx].texkey;
    b->drawmode = mtexmode ? mtexmode[ent[i0].idx] : N2_DRAW_OPAQUE;
    int named = 0;
    for (int k = i0; k < i1; k++) {
        int sc = s->meshes[ent[k].idx].scen;
        if (sc >= 0 && sc < 8) b->scen_count[sc]++;
        if (s->meshes[ent[k].idx].texkey) named++;
    }
    /* Only a batch with no GL texture can be "missing art", and only when every
       member asked for one. Measured over five shipped bundles: 68 batches are
       wholly unresolved and NOT ONE mixes the two kinds, so this changes no
       shipped frame -- it removes the dependence on which member happened to
       sort first, which is what `texkey` reported. */
    b->unresolved = (unsigned char)(!tex.id && named == i1 - i0);
    for (int c = 0; c < 3; c++) { b->bbox_min[c] = mn[c]; b->bbox_max[c] = mx[c]; }
    return 1;
}

/* Merge meshes [i0,i1) into a dedicated uploaded batch. */
static int batch_emit(const N2Scene *s, const BSortEnt *ent, int i0, int i1,
                      RhiTexture tex, N2Batch *b, int bidx, const char *audit,
                      const unsigned char *mtexmode) {
    int nv,ni;
    if(!batch_counts(s,ent,i0,i1,&nv,&ni,NULL) ||
       (size_t)nv>SIZE_MAX/sizeof(BatchedVertex) || (size_t)ni>SIZE_MAX/sizeof(uint16_t))
        return 0;
    BatchedVertex *bv=malloc((size_t)nv*sizeof *bv);
    uint16_t *bi=malloc((size_t)ni*sizeof *bi);
    if(!bv || !bi){free(bv);free(bi);return 0;}
    if(!batch_fill(s,ent,i0,i1,tex,b,bidx,audit,mtexmode,bv,bi,ni)) {
        free(bv);free(bi);return 0;
    }
    b->vbo=rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX,RHI_UPDATE_STATIC,(size_t)nv*sizeof *bv,bv});
    b->ibo=rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_INDEX,RHI_UPDATE_STATIC,(size_t)ni*sizeof *bi,bi});
    free(bv);free(bi);
    if(!b->vbo.id || !b->ibo.id) {
        render_batch_release(b);
        return 0;
    }
    return 1;
}

struct WorldBatchUpload {
    const N2Scene *scene;
    const unsigned char *modes;
    const char *audit;
    BSortEnt *ent;
    N2Batch *batches;
    int *run0, *run1;
    int meshes, next, count;
};

void upload_world_batches_cancel(WorldBatchUpload **slot) {
    if (!slot || !*slot) return;
    WorldBatchUpload *j = *slot;
    render_batch_array_free(&j->batches, &j->count);
    free(j->ent); free(j->run0); free(j->run1); free(j);
    *slot = NULL;
}

WorldBatchUpload *upload_world_batches_begin(const N2Scene *s,
                          const float (*mbb)[4], const RhiTexture *mtex,
                          RhiTexture texTerr, const char *audit,
                          const unsigned char *mtexmode) {
    if (!s || s->count < 0 || (s->count && (!s->meshes || !mbb || !mtex)))
        return NULL;
    WorldBatchUpload *j = calloc(1, sizeof *j);
    if (!j) return NULL;
    int n = s->count;
    size_t cap = (size_t)(n ? n : 1);
    /* ponytail: at most one batch per source mesh; temporary upper-bound
     * arrays avoid reallocating partial GL owners. Compact if memory dominates. */
    j->ent = malloc(cap * sizeof *j->ent);
    j->batches = malloc(cap * sizeof *j->batches);
    j->run0 = malloc(cap * sizeof *j->run0);
    j->run1 = malloc(cap * sizeof *j->run1);
    if (!j->ent || !j->batches || !j->run0 || !j->run1) {
        upload_world_batches_cancel(&j); return NULL;
    }
    j->scene = s; j->modes = mtexmode; j->audit = audit;
    BSortEnt *ent = j->ent;
    /* world extent -> grid coords */
    float x0 = 1e30f, y0 = 1e30f;
    for (int i = 0; i < n; i++) {
        if (mbb[i][0] < x0) x0 = mbb[i][0];
        if (mbb[i][1] < y0) y0 = mbb[i][1];
    }
    /* sort meshes by (cell, resolved texture) — sky/glow meshes are pulled by
       upload_cat_batches instead: batching them in here would let an ordinary
       cell+texture run silently absorb a skybox shell or a neon sign, so
       they'd draw with the wrong depth/blend state at the wrong time. */
    int m = 0;
    for (int i = 0; i < n; i++) {
        const N2Mesh *mesh = &s->meshes[i];
        if (mesh->cat == N2_SKY || mesh->cat == N2_GLOW || mesh->cat == N2_COLLISION) continue;
        RhiTexture tex = mtex[i];
        if (!tex.id && mesh->cat == N2_TERRAIN) tex = texTerr;   /* fallback baked in */
        float cx = (mbb[i][0]+mbb[i][2])*0.5f, cy = (mbb[i][1]+mbb[i][3])*0.5f;
        uint64_t cell = (uint64_t)(uint32_t)((int)((cy-y0)/BATCH_CELL)*4096
                                           + (int)((cx-x0)/BATCH_CELL));
        ent[m].key = cell << 32 | rhi_texture_native_id(tex); ent[m].idx = i; ent[m].tex = tex;
        int mode = mtexmode ? mtexmode[i] : N2_DRAW_OPAQUE;
        /* Keep reflected solids separate even when other solids share their texture. */
        ent[m].group = (unsigned char)n2_world_batch_material_group(
            &s->meshes[i], mode) | (n2_world_reflective(mesh) ? 128 : 0);
        m++;
    }
    qsort(ent, (size_t)m, sizeof *ent, bsort_cmp);
    j->meshes = m;
    return j;
}

/* Keep the partition identical for dedicated and packed uploads. */
static int batch_run_end(const WorldBatchUpload *j, int begin) {
    const N2Scene *s=j->scene;
    const BSortEnt *ent=j->ent;
    int end=begin+1, verts=s->meshes[ent[begin].idx].nverts;
    if(verts<0)return -1;
    while(end<j->meshes && ent[end].key==ent[begin].key &&
          ent[end].group==ent[begin].group && verts<=BATCH_MAXVERTS &&
          s->meshes[ent[end].idx].nverts>=0 &&
          s->meshes[ent[end].idx].nverts<=BATCH_MAXVERTS-verts)
        verts+=s->meshes[ent[end++].idx].nverts;
    return end;
}

static int batch_finish(WorldBatchUpload **slot, N2Batch **out,
                        int *count, int *meshbatch) {
    WorldBatchUpload *j=*slot;
    const N2Scene *s=j->scene;
    BSortEnt *ent=j->ent;
    N2Batch *bat=j->batches;
    int *run0=j->run0, *run1=j->run1;
    const char *audit=j->audit;
    int nb = j->count;
    qsort(bat, (size_t)nb, sizeof *bat, btex_cmp);   /* minimise texture binds */
    /* mesh -> final batch, replayed from each batch's own emission run so it is
       the production partition rather than a second derivation (M133) */
    if (meshbatch) for (int k = 0; k < s->count; k++) meshbatch[k] = -1;
    if (meshbatch)
        for (int b = 0; b < nb; b++) {
            int e = bat[b].emit_idx;
            for (int k = run0[e]; k < run1[e]; k++) meshbatch[ent[k].idx] = b;
        }
    /* "#N" audits the batch the RENDERER calls N, i.e. wbatch[N] after this
       sort. Membership is replayed from that batch's own recorded emission run,
       so it is the production partition, not a second derivation. */
    if (audit && audit[0] == '#') {
        int want = atoi(audit + 1);
        if (want >= 0 && want < nb) {
            int e = bat[want].emit_idx;
            batch_members_report(s, ent, run0[e], run1[e], want, bat[want].tex, &bat[want]);
        } else fprintf(stderr, "batch audit: #%d out of range (0..%d)\n", want, nb-1);
    }
    *out = bat; *count = nb;
    j->batches = NULL; j->count = 0;
    upload_world_batches_cancel(slot);
    return 1;
}

int upload_world_batches_step(WorldBatchUpload **slot, int max_batches,
                             N2Batch **out, int *count, int *meshbatch) {
    if (!slot || !*slot || !out || !count) return -1;
    if (max_batches <= 0) return 0;
    WorldBatchUpload *j = *slot;
    const N2Scene *s = j->scene;
    BSortEnt *ent = j->ent;
    N2Batch *bat = j->batches;
    int *run0 = j->run0, *run1 = j->run1;
    const char *audit = j->audit;
    while (j->next < j->meshes && max_batches-- > 0) {
        int i0 = j->next, i = batch_run_end(j,i0);
        if(i<0) { upload_world_batches_cancel(slot); return -1; }
        if (!batch_emit(s, ent, i0, i, ent[i0].tex,
                        &bat[j->count], j->count, audit, j->modes)) {
            upload_world_batches_cancel(slot); return -1;
        }
        run0[j->count] = i0; run1[j->count] = i;
        j->count++; j->next = i;
    }
    if (j->next < j->meshes) return 0;
    return batch_finish(slot,out,count,meshbatch);
}

/* Keep each staging allocation within the previous maximum size of one
 * vertex array. The budget includes both vertex and index data. */
static int batch_fits_page(uint64_t vertices, uint64_t indices) {
    return vertices*sizeof(BatchedVertex) + indices*sizeof(uint16_t)
        <= (uint64_t)BATCH_MAXVERTS*sizeof(BatchedVertex);
}

/* No run in a shared page has mutable props. Until both uploads succeed
 * the caller owns no new buffers and can cancel the earlier pages.
 * Return 0 for staging pressure, -1 for a failed fill or driver error. */
static int batch_upload_page(WorldBatchUpload *j, int first, int group,
                             size_t tv, size_t ti) {
    const N2Scene *s = j->scene;
    const BSortEnt *ent = j->ent;
    BatchedVertex *bv = malloc(tv*sizeof *bv);
    uint16_t *bi = malloc(ti*sizeof *bi);
    unsigned *refs = malloc(sizeof *refs);
    size_t vo = 0, io = 0;
    RhiBuffer vbo = {0}, ibo = {0};
    if (!bv || !bi || !refs) {
        free(bv); free(bi); free(refs);
        return 0;
    }
    for (int q = 0; q < group; q++) {
        int k = first+q, v, n;
        int lo = j->run0[k], hi = j->run1[k];
        N2Batch *b = &j->batches[k];
        if (!batch_counts(s, ent, lo, hi, &v, &n, NULL) ||
            !batch_fill(s, ent, lo, hi, ent[lo].tex, b, k, j->audit,
                        j->modes, bv+vo, bi+io, n)) goto fail;
        b->vertex_offset = (uint32_t)(vo*sizeof *bv);
        b->first_index = (uint32_t)io;
        vo += (size_t)v;
        io += (size_t)n;
    }
    vbo = rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX, RHI_UPDATE_STATIC, tv*sizeof *bv, bv});
    if (!vbo.id) goto fail;
    ibo = rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_INDEX, RHI_UPDATE_STATIC, ti*sizeof *bi, bi});
    if (!ibo.id) goto fail;
    *refs = (unsigned)group;
    for (int q = 0; q < group; q++) {
        N2Batch *b = &j->batches[first+q];
        b->vbo = vbo;
        b->ibo = ibo;
        b->buffer_refs = refs;
    }
    free(bv); free(bi);
    return 1;
fail:
    rhi_buffer_destroy(vbo);
    rhi_buffer_destroy(ibo);
    free(bv); free(bi); free(refs);
    return -1;
}

/* Pack only consecutive static batches. Indices stay local to each draw. */
int upload_world_batches_packed_step(WorldBatchUpload **slot, int max_batches,
                                    N2Batch **out, int *count, int *meshbatch) {
    if (!slot || !*slot || !out || !count) return -1;
    if (max_batches <= 0) return 0;
    WorldBatchUpload *j = *slot;
    const N2Scene *s = j->scene;
    BSortEnt *ent = j->ent;
    int pos = j->next, limit = j->count;
    while (pos < j->meshes && limit - j->count < max_batches) {
        int end = batch_run_end(j, pos);
        if (end < 0) goto fail;
        j->run0[limit] = pos;
        j->run1[limit++] = end;
        pos = end;
    }
    while (j->count < limit) {
        int first = j->count, nv, ni, has_props;
        int a = j->run0[first], z = j->run1[first];
        if (!batch_counts(s, ent, a, z, &nv, &ni, &has_props)) goto fail;
        int end = first + 1;
        size_t tv = (size_t)nv, ti = (size_t)ni;
        if (!has_props && nv > 0 && ni > 0 && batch_fits_page(tv, ti)) {
            while (end < limit) {
                int v, n, prop;
                if (!batch_counts(s, ent, j->run0[end], j->run1[end], &v, &n, &prop))
                    goto fail;
                if (prop || v <= 0 || n <= 0 || !batch_fits_page(tv+(uint64_t)v, ti+(uint64_t)n))
                    break;
                tv += (size_t)v;
                ti += (size_t)n;
                end++;
            }
        }
        int packed = end > first+1 ? batch_upload_page(j, first, end-first, tv, ti) : 0;
        if (packed < 0) goto fail;
        if (packed) j->count = end;
        /* A contiguous staging allocation can fail where the original
         * per-draw arrays still fit. Keep checked driver failures fatal. */
        while (j->count < end) {
            int k = j->count;
            int lo = j->run0[k], hi = j->run1[k];
            if (!batch_emit(s, ent, lo, hi, ent[lo].tex, &j->batches[k],
                            k, j->audit, j->modes)) goto fail;
            j->count++;
        }
        j->next = j->run1[end-1];
    }
    if (j->next < j->meshes) return 0;
    return batch_finish(slot, out, count, meshbatch);
fail:
    upload_world_batches_cancel(slot);
    return -1;
}

int upload_world_batches(const N2Scene *s, const float (*mbb)[4],
                         const RhiTexture *mtex, RhiTexture texTerr, N2Batch **out,
                         const char *audit, int *meshbatch,
                         const unsigned char *mtexmode) {
    WorldBatchUpload *j = upload_world_batches_begin(s, mbb, mtex, texTerr,
                                                    audit, mtexmode);
    int count = 0;
    if (!j || upload_world_batches_step(&j, INT_MAX, out, &count, meshbatch) < 0) {
        upload_world_batches_cancel(&j); return -1;
    }
    return count;
}

/* Same merge as above but for exactly one category, grouped by texture only
 * (no spatial grid — a city has a handful of skybox/neon meshes, not tens of
 * thousands, so there's nothing for a cell split to buy here). */
int upload_cat_batches(const N2Scene *s, int cat, const RhiTexture *mtex, N2Batch **out,
                       const unsigned char *mtexmode) {
    return upload_cat_batches_map(s, cat, mtex, out, mtexmode, NULL);
}

int upload_cat_batches_map(const N2Scene *s, int cat, const RhiTexture *mtex, N2Batch **out,
                           const unsigned char *mtexmode, int *meshbatch) {
    int n = s->count;
    BSortEnt *ent = (BSortEnt *)malloc((size_t)(n ? n : 1) * sizeof *ent);
    if (!ent) return -1;
    int m = 0;
    for (int i = 0; i < n; i++)
        if (s->meshes[i].cat == cat) {
            ent[m].key = rhi_texture_native_id(mtex[i]); ent[m].idx = i; ent[m].tex = mtex[i];
            int mode = mtexmode ? mtexmode[i] : N2_DRAW_OPAQUE;
            ent[m].group = (unsigned char)n2_world_batch_material_group(
                &s->meshes[i], mode);
            m++;
        }
    qsort(ent, (size_t)m, sizeof *ent, bsort_cmp);
    int cap = 8, nb = 0;
    N2Batch *bat = (N2Batch *)malloc((size_t)cap * sizeof *bat);
    if (!bat) { free(ent); return -1; }
    int i0 = 0, verts = 0;
    for (int i = 0; i <= m; i++) {
        int flush = (i == m) || (i > i0 && (ent[i].key != ent[i0].key ||
                                            ent[i].group != ent[i0].group)) ||
                    (i > i0 && verts + s->meshes[ent[i].idx].nverts > BATCH_MAXVERTS);
        if (flush && i > i0) {
            if (nb == cap) {
                cap *= 2;
                N2Batch *grown = realloc(bat, (size_t)cap * sizeof *bat);
                if (!grown) goto fail;
                bat = grown;
            }
            if (!batch_emit(s, ent, i0, i, ent[i0].tex,
                            &bat[nb], nb, NULL, mtexmode)) goto fail;
            for (int k = i0; meshbatch && k < i; k++) meshbatch[ent[k].idx] = nb;
            nb++;
            i0 = i; verts = 0;
        }
        if (i < m) verts += s->meshes[ent[i].idx].nverts;
    }
    free(ent);
    *out = bat;
    return nb;
fail:
    free(ent); render_batch_array_free(&bat, &nb); return -1;
}

void render_batch_release(N2Batch *b) {
    if (!b) return;
    if (!b->buffer_refs || --*b->buffer_refs == 0) {
        rhi_buffer_destroy(b->vbo);
        rhi_buffer_destroy(b->ibo);
        free(b->buffer_refs);
    }
    free(b->props);
    memset(b,0,sizeof *b);
}

void render_batch_array_free(N2Batch **batches, int *count) {
    if (!batches) return;
    if (*batches) {
        int n = count && *count > 0 ? *count : 0;
        for (int i = 0; i < n; i++) render_batch_release(&(*batches)[i]);
        free(*batches);
    }
    *batches = NULL;
    if (count) *count = 0;
}

int render_world_prop_updates(const N2Scene *scene,N2Batch *batches,int count,
                             int (*update_mesh)(N2Mesh *)) {
    int changed=0;
    for(int k=0;k<count;k++)for(int j=0;j<batches[k].nprops;j++) {
        N2Batch *b=batches+k;PropBatchRange *range=b->props+j;
        if(range->mesh<0 || range->mesh>=scene->count)return -1;
        N2Mesh *m=scene->meshes+range->mesh;
        if(update_mesh)update_mesh(m);
        if(range->revision==m->prop_revision)continue;
        BatchedVertex *v=malloc((size_t)m->nverts*sizeof *v);
        if(!v)return -1;
        if(!batch_mesh_vertices(m,v)){free(v);return -1;}
        if(rhi_buffer_update(b->vbo,(size_t)range->vertex*sizeof *v,(size_t)m->nverts*sizeof *v,v)!=RHI_OK)
            {free(v);return -1;}
        for(int q=0;q<m->nverts;q++)for(int a=0;a<3;a++) {
            b->bbox_min[a]=fminf(b->bbox_min[a],v[q].pos[a]);
            b->bbox_max[a]=fmaxf(b->bbox_max[a],v[q].pos[a]);
        }
        free(v);range->revision=m->prop_revision;changed++;
    }
    return changed;
}

/* ---- world pipelines (sky, vista, world passes) ----
 * BatchedVertex: pos @0, uv @12, normal @20, RGBA8 prelight @32, stride 36.
 * All world passes test depth with LEQUAL and never cull. */
/* BatchedVertex over `shader`, depth test LEQUAL with write, no blend, two-sided. */
static RhiPipelineDesc world_pipeline_desc(RhiShader shader) {
    RhiPipelineDesc d;
    rhi_pipeline_desc_init(&d);
    d.shader = shader;
    d.vertex.attribs[0] = (RhiVertexAttrib){ 0, 0, 0,  RHI_VERTEX_FLOAT3 };
    d.vertex.attribs[1] = (RhiVertexAttrib){ 1, 0, 12, RHI_VERTEX_FLOAT2 };
    d.vertex.attribs[2] = (RhiVertexAttrib){ 2, 0, 20, RHI_VERTEX_FLOAT3 };
    d.vertex.attribs[3] = (RhiVertexAttrib){ 3, 0, 32, RHI_VERTEX_UNORM8X4 };
    d.vertex.attrib_count = 4;
    d.vertex.stride[0] = sizeof(BatchedVertex);
    d.depth_test = 1;
    d.depth_compare = RHI_COMPARE_LESS_EQUAL;
    return d;
}

static RhiPipelineDesc world_pipeline(const RProg *r, int depth_write, int blend,
                                      RhiBlendFactor dst) {
    RhiPipelineDesc d = world_pipeline_desc(r->shader);
    d.depth_write = (uint8_t)depth_write;
    d.blend = (uint8_t)blend;
    if (blend) {
        d.src_rgb = d.src_alpha = RHI_BLEND_SRC_ALPHA;
        d.dst_rgb = d.dst_alpha = dst;
    }
    return d;
}

void render_world_pipelines(const RProg *r, UG2WorldPipelines *p) {
    RhiPipelineDesc d;
    d = world_pipeline(r, 0, 0, RHI_BLEND_ZERO);
    p->sky_dome = rhi_pipeline_create(&d);
    p->overlay = p->sky_dome;   /* same state: depth test, no write, no blend */
    d = world_pipeline(r, 0, 1, RHI_BLEND_ONE_MINUS_SRC_ALPHA);
    p->sky_cap = rhi_pipeline_create(&d);
    p->vista = p->sky_cap;
    p->blend = p->sky_cap;
    d = world_pipeline(r, 1, 0, RHI_BLEND_ZERO);
    p->opaque = rhi_pipeline_create(&d);
    d = world_pipeline(r, 0, 1, RHI_BLEND_ONE);
    p->add = rhi_pipeline_create(&d);
    d = world_pipeline(r, 0, 1, RHI_BLEND_ONE_MINUS_SRC_ALPHA);
    d.depth_compare = RHI_COMPARE_EQUAL;   /* exactly the road surfaces already drawn */
    p->reflect = rhi_pipeline_create(&d);
}

/* ---- car pipelines ----
 * GpuMesh streams: 0 = position + uv (20 B), 1 = normal (12 B), 2 = optional
 * RGBA8 prelight. Colour comes first in the layout, the order the hand-written
 * draw set the attributes up in. All car passes test depth with LEQUAL. */
static RhiPipelineDesc car_pipeline(const RProg *r, RhiCullMode cull, int depth_write,
                                    int blend, RhiBlendFactor dst) {
    RhiPipelineDesc d;
    rhi_pipeline_desc_init(&d);
    d.shader = r->shader;
    d.vertex.attribs[0] = (RhiVertexAttrib){ 3, 2, 0,  RHI_VERTEX_UNORM8X4 };
    d.vertex.attribs[1] = (RhiVertexAttrib){ 0, 0, 0,  RHI_VERTEX_FLOAT3 };
    d.vertex.attribs[2] = (RhiVertexAttrib){ 1, 0, 12, RHI_VERTEX_FLOAT2 };
    d.vertex.attribs[3] = (RhiVertexAttrib){ 2, 1, 0,  RHI_VERTEX_FLOAT3 };
    d.vertex.attrib_count = 4;
    d.vertex.stride[0] = 5 * sizeof(float);
    d.vertex.stride[1] = 3 * sizeof(float);
    d.vertex.stride[2] = 4;
    d.cull = cull;
    d.depth_test = 1;
    d.depth_compare = RHI_COMPARE_LESS_EQUAL;
    d.depth_write = (uint8_t)depth_write;
    d.blend = (uint8_t)blend;
    if (blend) {
        d.src_rgb = d.src_alpha = RHI_BLEND_SRC_ALPHA;
        d.dst_rgb = d.dst_alpha = dst;
    }
    return d;
}

void render_car_pipelines(const RProg *r, UG2CarPipelines *p) {
    RhiPipelineDesc d;
    for (int c = RHI_CULL_NONE; c <= RHI_CULL_FRONT; c++) {
        d = car_pipeline(r, (RhiCullMode)c, 1, 0, RHI_BLEND_ZERO);
        p->opaque[c] = rhi_pipeline_create(&d);
    }
    d = car_pipeline(r, RHI_CULL_NONE, 0, 1, RHI_BLEND_ONE_MINUS_SRC_ALPHA);
    p->glass = rhi_pipeline_create(&d);
    d = car_pipeline(r, RHI_CULL_NONE, 1, 1, RHI_BLEND_ONE_MINUS_SRC_ALPHA);
    p->glass_depth = rhi_pipeline_create(&d);
    d = car_pipeline(r, RHI_CULL_NONE, 0, 1, RHI_BLEND_ONE);
    p->halo = rhi_pipeline_create(&d);
}

/* ---- tire-mark pass (SPEC TM-15) ---- */
void render_mark_begin(const RProg *r, RMarkSaved *saved) {
    saved->unlit = r->p->uUnlit; saved->use_tex = r->p->uUseTex; saved->alpha = r->p->uAlpha;
    saved->vcolor = r->p->uVColor; saved->vista = r->p->uVista;
    rhi_cmd_bind_pipeline(pipelines_of(r)->car.glass);   /* src alpha / 1-src alpha, depth <= no write, no cull, no bias */
    render_model(r, NULL);             /* vertices are world space: identity */
    r->p->uUnlit = 0.0f; r->p->uUseTex = 1.0f; r->p->uAlpha = 1.0f; r->p->uVColor = 0.0f;
    r->p->uVista = 2.0f;               /* mark law in the fragment shader */
}
void render_mark_end(const RProg *r, const RMarkSaved *saved) {
    r->p->uVista = saved->vista; r->p->uUnlit = saved->unlit; r->p->uUseTex = saved->use_tex;
    r->p->uAlpha = saved->alpha; r->p->uVColor = saved->vcolor;
}

/* ---- effect pipelines ----
 * Car shadow: position and uv. Collision walls: position only (12 B). Rain:
 * RainVertex (position, uv, fade). All blend with alpha and never cull or
 * write depth; the shadow and the walls test depth with LEQUAL. */
static RhiPipelineDesc effect_pipeline(const RProg *r, int depth_test, RhiPrimitive primitive) {
    RhiPipelineDesc d;
    rhi_pipeline_desc_init(&d);
    d.shader = r->shader;
    d.vertex.attribs[0] = (RhiVertexAttrib){ 0, 0, 0, RHI_VERTEX_FLOAT3 };
    d.vertex.attrib_count = 1;
    d.vertex.stride[0] = 3 * sizeof(float);
    d.primitive = primitive;
    d.depth_test = (uint8_t)depth_test;
    d.depth_compare = RHI_COMPARE_LESS_EQUAL;
    d.depth_write = 0;
    d.blend = 1;
    d.src_rgb = d.src_alpha = RHI_BLEND_SRC_ALPHA;
    d.dst_rgb = d.dst_alpha = RHI_BLEND_ONE_MINUS_SRC_ALPHA;
    return d;
}

void render_effect_pipelines(const RProg *r, UG2EffectPipelines *p) {
    RhiPipelineDesc d = effect_pipeline(r, 1, RHI_PRIMITIVE_TRIANGLES);
    d.vertex.attribs[1] = (RhiVertexAttrib){ 1, 0, 12, RHI_VERTEX_FLOAT2 };
    d.vertex.attrib_count = 2;
    d.vertex.stride[0] = 5 * sizeof(float);
    p->car_shadow = rhi_pipeline_create(&d);
    for (int depth = 0; depth < 2; depth++)
        for (int lines = 0; lines < 2; lines++) {
            d = effect_pipeline(r, depth, lines ? RHI_PRIMITIVE_LINES : RHI_PRIMITIVE_TRIANGLES);
            p->walls[depth][lines] = rhi_pipeline_create(&d);
        }
    d = effect_pipeline(r, 0, RHI_PRIMITIVE_TRIANGLES);
    d.vertex.attribs[1] = (RhiVertexAttrib){ 1, 0, 12, RHI_VERTEX_FLOAT2 };
    d.vertex.attribs[2] = (RhiVertexAttrib){ 3, 0, 20, RHI_VERTEX_FLOAT1 };
    d.vertex.attrib_count = 3;
    d.vertex.stride[0] = sizeof(RainVertex);
    p->rain = rhi_pipeline_create(&d);
}

/* Two shaders use helpers (main view and environment capture). */
static ShaderPipelines shader_pipelines[8];   /* shader 0 = free entry */
static const ShaderPipelines *pipelines_of(const RProg *r) {
    ShaderPipelines *cache = shader_pipelines;
    enum { N = sizeof shader_pipelines / sizeof *shader_pipelines };
    int slot = -1;
    for (int i = 0; i < N; i++) {
        if (cache[i].shader == r->shader.id) return &cache[i];
        if (slot < 0 && !cache[i].shader) slot = i;
    }
    /* Callers keep pointers to an entry, so a live one is never reused before
       its shader is gone (pipelines_forget). Entry 0 is the main shader. */
    if (slot < 0) { slot = N - 1; fprintf(stderr, "render: pipeline table full\n"); }
    cache[slot].shader = r->shader.id;
    render_world_pipelines(r, &cache[slot].world);
    render_car_pipelines(r, &cache[slot].car);
    render_effect_pipelines(r, &cache[slot].effect);
    RhiPipelineDesc d = car_pipeline(r, RHI_CULL_NONE, 1, 0, RHI_BLEND_ZERO);
    d.depth_test = 0;
    cache[slot].overlay.screen = rhi_pipeline_create(&d);
    d = car_pipeline(r, RHI_CULL_NONE, 0, 1, RHI_BLEND_ONE_MINUS_SRC_ALPHA);
    d.depth_test = 0;
    cache[slot].overlay.screen_blend = rhi_pipeline_create(&d);
    return &cache[slot];
}

/* The shader is about to be destroyed: its entry is free again. */
static void pipelines_forget(RhiShader shader) {
    for (size_t i = 0; i < sizeof shader_pipelines / sizeof *shader_pipelines; i++)
        if (shader.id && shader_pipelines[i].shader == shader.id) shader_pipelines[i].shader = 0;
}

const UG2OverlayPipelines *render_overlay_pipelines(const RProg *r) {
    return &pipelines_of(r)->overlay;
}

/* A GpuMesh through the bound car pipeline. */
void render_draw_gpumesh(const GpuMesh *g) {
    rhi_cmd_bind_vertex_buffer(0, g->vbo, 0);
    rhi_cmd_bind_vertex_buffer(1, g->nbo, 0);
    rhi_cmd_bind_vertex_buffer(2, g->cbo, 0);
    rhi_cmd_bind_index_buffer(g->ibo);
    rhi_cmd_draw_indexed((uint32_t)g->nidx, 0);
}

/* A world batch through the bound world pipeline. */
void render_draw_batch(const N2Batch *b) {
    rhi_cmd_bind_vertex_buffer(0, b->vbo, b->vertex_offset);
    rhi_cmd_bind_index_buffer(b->ibo);
    rhi_cmd_draw_indexed((uint32_t)b->index_count, b->first_index);
}

int render_draw_batch_view(const N2Batch *b, unsigned view) {
    if (!(b->scenery_partial & view)) { render_draw_batch(b); return 1; }
    int draws = 0;
    rhi_cmd_bind_vertex_buffer(0, b->vbo, b->vertex_offset);
    rhi_cmd_bind_index_buffer(b->ibo);
    for (int i = 0; i < b->nscenery;) {
        if (b->scenery[i].hidden & view) { i++; continue; }
        int first = b->scenery[i].first, end = first;
        for (; i < b->nscenery && !(b->scenery[i].hidden & view); i++) end = b->scenery[i].first + b->scenery[i].count;
        rhi_cmd_draw_indexed((uint32_t)(end - first), b->first_index + (uint32_t)first); draws++;
    }
    return draws;
}

/* Build a clean procedural wheel (short cylinder, axle along Y, disc in X-Z) —
 * the game's rim meshes are sparse spoke shells that read as spiky urchins when
 * drawn solid, so we substitute a simple tyre. Modelled at the origin like the
 * game wheel, so the same wheelT placement transforms apply. */
GpuMesh make_wheel(float R, float halfW) {
    const int N = 24;
    int nv = N*2 + 2, nt = N*4;         /* 2 rings + 2 hub centres; sides + 2 caps */
    N2Mesh m; memset(&m, 0, sizeof m);
    m.nverts = nv; m.verts = (float *)malloc(nv*5*sizeof(float));
    if (!m.verts) return (GpuMesh){0};
    for (int i = 0; i < N; i++) {
        float a = 2.0f*(float)M_PI*i/N, cx = R*cosf(a), cz = R*sinf(a);
        float u = cosf(a)*0.5f+0.5f, v = sinf(a)*0.5f+0.5f;
        float *p0 = m.verts + i*5;     p0[0]=cx; p0[1]= halfW; p0[2]=cz; p0[3]=u; p0[4]=v;
        float *p1 = m.verts + (N+i)*5; p1[0]=cx; p1[1]=-halfW; p1[2]=cz; p1[3]=u; p1[4]=v;
    }
    int c0 = 2*N, c1 = 2*N+1;
    float *h0=m.verts+c0*5; h0[0]=0;h0[1]= halfW;h0[2]=0;h0[3]=0.5f;h0[4]=0.5f;
    float *h1=m.verts+c1*5; h1[0]=0;h1[1]=-halfW;h1[2]=0;h1[3]=0.5f;h1[4]=0.5f;
    m.idx = (uint16_t *)malloc(nt*3*sizeof(uint16_t)); int k=0;
    if (!m.idx) { free(m.verts); return (GpuMesh){0}; }
    for (int i = 0; i < N; i++) {
        int j = (i+1)%N;
        m.idx[k++]=i;    m.idx[k++]=j;    m.idx[k++]=N+j;      /* tread quad */
        m.idx[k++]=i;    m.idx[k++]=N+j;  m.idx[k++]=N+i;
        m.idx[k++]=c0;   m.idx[k++]=j;    m.idx[k++]=i;         /* +Y face */
        m.idx[k++]=c1;   m.idx[k++]=N+i;  m.idx[k++]=N+j;       /* -Y face */
    }
    m.nidx = k; m.cat = N2_CAR_TIRE;
    N2Scene s; s.meshes = &m; s.count = 1; s.cap = 1;
    GpuMesh *g = upload_scene(&s); GpuMesh out = g ? *g : (GpuMesh){0};
    free(g); free(m.verts); free(m.idx);
    return out;
}

/* Procedural alloy-rim texture for the wheel caps: the cap UVs are radial
 * (centre 0.5,0.5, ring at uv-radius 0.5), so paint by relative radius —
 * bright hub disc, spoked metal mid, dark rubber edge. The tread quads
 * sample the outer ring = rubber. */
RhiTexture make_wheel_tex(void) {
    enum { S = 64 };
    static unsigned char px[S*S*3];
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
        float dx = (x+0.5f)/S - 0.5f, dy = (y+0.5f)/S - 0.5f;
        float r = sqrtf(dx*dx + dy*dy) * 2.0f;      /* 0 centre .. 1 ring */
        unsigned char v;
        if (r > 0.78f)      v = 14;                                  /* rubber */
        else if (r > 0.30f) {                                        /* spokes */
            float spoke = 0.5f + 0.5f*cosf(5.0f*atan2f(dy, dx));
            v = (unsigned char)(38 + 70.0f*spoke*spoke);
        } else               v = r < 0.10f ? 150 : 105;              /* hub */
        unsigned char *o = px + (y*S + x)*3;
        o[0] = v; o[1] = v; o[2] = (unsigned char)(v + v/16);        /* cool metal */
    }
    N2Tex t = { S, S, px, NULL, NULL, 0, 0, 0, 0,0,0,0 };
    RhiTexture id = upload_tex(&t);
    /* radial, single-sample cap texture (no tiling intended) — clamp so a
       filter footprint near u/v=0 or 1 can't wrap and bleed in colour from
       the opposite edge, same reasoning as the car atlas/vinyl clamps. */
    render_texture_clamp(id);
    return id;
}

/* unit-quad buffers for the 2D HUD / billboards (drawn in NDC via uMVP) */
GpuMesh make_quad(void) {
    GpuMesh quad; memset(&quad, 0, sizeof quad);
    float qv[] = {0,0,0,0,0, 1,0,0,1,0, 1,1,0,1,1, 0,1,0,0,1};
    float qn[] = {0,0,1, 0,0,1, 0,0,1, 0,0,1};
    uint16_t qi[] = {0,1,2, 0,2,3};
    quad.vbo = rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX, RHI_UPDATE_STATIC, sizeof qv, qv});
    quad.nbo = rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX, RHI_UPDATE_STATIC, sizeof qn, qn});
    quad.ibo = rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_INDEX, RHI_UPDATE_STATIC, sizeof qi, qi});
    quad.nidx = 6;
    return quad;
}

void render_wheel_mesh(const RProg *r, GpuMesh *mesh, RhiTexture texture, int mode) {
    float *const loc[]={&r->p->uUseTex,&r->p->uAlphaTest,&r->p->uTextureAlpha,&r->p->uAlpha,&r->p->uDecal,
                       &r->p->uRimTint,&r->p->uSpec,&r->p->uEnv,&r->p->uClearcoat,&r->p->uVColor};
    float saved[10];for(int i=0;i<10;i++)saved[i] = *loc[i];
    RhiStateSnapshot saved_state; rhi_cmd_save_state(&saved_state);
    unsigned char amode = mesh->draw_mode ? mesh->draw_mode : (unsigned char)mode;
    int cut=texture.id && amode==N2_DRAW_CUTOUT, translucent=texture.id && amode==N2_DRAW_BLEND;
    /* The wheel INTERIOR slice is the inboard barrel/backing. Its atlas
       rectangle also contains transparent texels from the tread strip, so
       alpha discard breaks the generated round backing into black facets.
       Keep its authored RGB (usually black) but make the backing continuous;
       TIRE and RIM retain their authored cutout textures. */
    /* Prelit traffic wheels use a cutout quad for the visible wheel face. */
    int backing=mesh->car_material==N2_MAT_INTERIOR || mesh->car_material==N2_MAT_INTERIOR_NAMED;
    if (backing && !mesh->cbo.id) cut = 0;
    r->p->uVColor = mesh->cbo.id?2.0f:0.0f;
    rhi_cmd_bind_texture(0,texture);
    r->p->uUseTex = texture.id?1.0f:0.0f;
    r->p->uAlphaTest = cut?1.0f:0.0f;
    r->p->uTextureAlpha = translucent?1.0f:0.0f;
    /* Untextured car materials get their gloss from the caller. */
    if (r->p->uCarModel<.5f || texture.id) r->p->uAlpha = 1.0f;
    r->p->uDecal = 0.0f;
    uint32_t material=mesh->car_material;
    if (!texture.id || !n2_car_rim_metal(material))
        r->p->uRimTint = 0.0f;
    if (material==N2_MAT_RUBBER || backing || material==N2_MAT_DULLPLASTIC) {
        r->p->uSpec = 0.0f;r->p->uEnv = 0.0f;
        r->p->uClearcoat = 0.0f;
    }
    /* two-sided, depth tested; translucent slices blend without depth write */
    const UG2CarPipelines *cp = &pipelines_of(r)->car;
    rhi_cmd_bind_pipeline(translucent ? cp->glass : cp->opaque[RHI_CULL_NONE]);
    render_draw_gpumesh(mesh);
    for(int i=0;i<10;i++)*loc[i] = saved[i];
    rhi_cmd_restore_state(&saved_state);
}

/* A split material slice shares its vertex pool with other surfaces. Only
 * indexed vertices describe the centre that should determine its draw depth. */
static void mesh_indexed_center(const N2Mesh *m,float center[3]) {
    float lo[3]={1e30f,1e30f,1e30f},hi[3]={-1e30f,-1e30f,-1e30f};
    for(int j=0;j<m->nidx;j++)for(int a=0;a<3;a++) {
        float v=m->verts[m->idx[j]*5+a];
        if(v<lo[a]){ lo[a]=v; }if(v>hi[a])hi[a]=v;
    }
    for(int a=0;a<3;a++)center[a]=(lo[a]+hi[a])*.5f;
}

void render_wheel_order(const N2Scene *scene, const float mvp[4][16], int *order) {
    if(!scene || scene->count<=0 || !order)return;
    int n=scene->count;float depth[4*n];
    for(int i=0;i<n;i++) {
        float center[3];mesh_indexed_center(scene->meshes+i,center);
        for(int k=0;k<4;k++) {
            int at=k*n+i;order[at]=at;depth[at]=mvp[k][15];
            for(int a=0;a<3;a++)depth[at]+=mvp[k][a*4+3]*center[a];
        }
    }
    /* ponytail: source-slice centres give painter order, not per-triangle
       transparency. Intersecting translucent surfaces still need finer sorting. */
    n2_sort_back_to_front(order,4*n,depth);
}

int render_car_glass_order_panels(const N2Scene *scene,const float mvp[16],const int *panel,
                                  const float panel_mvp[][16],int *order) {
    if(!scene || scene->count<=0 || !order)return 0;
    float depth[scene->count];int n=0;
    for(int i=0;i<scene->count;i++) {
        const N2Mesh *m=scene->meshes+i;
        if(m->car_mount!=N2_MOUNT_BODY || (m->cat!=N2_CAR_GLASS &&
           !n2_lamp_clear_cover(m->cat,m->car_material)))continue;
        float center[3];mesh_indexed_center(m,center);
        const float *matrix=panel && panel[i]>=0?panel_mvp[panel[i]]:mvp;
        order[n++]=i;depth[i]=matrix[15];
        for(int a=0;a<3;a++)depth[i]+=matrix[a*4+3]*center[a];
    }
    /* ponytail: pane centres, as for wheels; intersecting panes need finer sorting. */
    n2_sort_back_to_front(order,n,depth);return n;
}

int render_car_glass_order(const N2Scene *scene,const float mvp[16],int *order) {
    return render_car_glass_order_panels(scene,mvp,NULL,NULL,order);
}

/* S3TC capability flag (rhi_caps()->tex_bc1..3; the formats live in rhi_gl.c). */
int g_tex_s3tc = 0;
int   g_tex_aniso_max = 1;
float g_tex_aniso     = 1.0f;
static int g_tex_filter = 2;

/* Every texture this renderer owns, so a detail change can re-apply to all of
 * them. Handles are recorded on upload and checked with rhi_texture_is_live
 * before use -- residents and the world cache destroy textures behind our back,
 * and setting a parameter on a deleted name is a GL error, not a no-op. */
typedef struct { RhiTexture tex; int flat; } TrackedTexture;   /* flat = never mip-filtered */
static TrackedTexture *g_tex_all; static int g_tex_all_n, g_tex_all_cap;
static void tex_track(RhiTexture id) {
    if (!id.id) return;
    if (g_tex_all_n == g_tex_all_cap) {
        /* Destroyed residents leave handles behind; reclaim those slots before
           expanding the registry, while keeping the live handles in order. */
        int live = 0;
        for (int i = 0; i < g_tex_all_n; i++)
            if (rhi_texture_is_live(g_tex_all[i].tex)) g_tex_all[live++] = g_tex_all[i];
        g_tex_all_n = live;
    }
    if (g_tex_all_n == g_tex_all_cap) {
        int cap = g_tex_all_cap ? g_tex_all_cap * 2 : 256;
        TrackedTexture *t = (TrackedTexture *)realloc(g_tex_all, (size_t)cap * sizeof *t);
        if (!t) return;                       /* out of memory: just don't track it */
        g_tex_all = t; g_tex_all_cap = cap;
    }
    g_tex_all[g_tex_all_n++] = (TrackedTexture){id, 0};
}
/* Sampler of an uploaded texture: trilinear with the current anisotropy when
 * it has a full mip chain, bilinear on level 0 when it has not. */
static RhiSampler tex_sampler(int mipped) {
    RhiSamplerDesc d = { RHI_FILTER_LINEAR, RHI_FILTER_LINEAR,
                         mipped && g_tex_filter != 0 ? RHI_MIP_LINEAR : RHI_MIP_NONE,
                         RHI_WRAP_REPEAT, RHI_WRAP_REPEAT, mipped && g_tex_filter == 2 ? g_tex_aniso : 1.0f };
    return rhi_sampler_create(&d);
}
static void tex_change_sampler(RhiTexture tex, const RhiSamplerDesc *d) {
    rhi_texture_set_sampler(tex, rhi_sampler_create(d));
}
void render_texture_clamp(RhiTexture tex) {
    const RhiSamplerDesc *cur = rhi_sampler_desc(rhi_texture_sampler(tex));
    if (!cur) return;
    RhiSamplerDesc d = *cur;
    d.wrap_u = d.wrap_v = RHI_WRAP_CLAMP;
    tex_change_sampler(tex, &d);
}
void render_texture_clamp_linear(RhiTexture tex) {
    /* Menu pictures stay on level 0 whatever the texture filter option says. */
    for (int i = 0; i < g_tex_all_n; i++)
        if (g_tex_all[i].tex.id == tex.id) g_tex_all[i].flat = 1;
    const RhiSamplerDesc *cur = rhi_sampler_desc(rhi_texture_sampler(tex));
    if (!cur) return;
    RhiSamplerDesc d = *cur;
    d.wrap_u = d.wrap_v = RHI_WRAP_CLAMP;
    d.min_filter = d.mag_filter = RHI_FILTER_LINEAR;
    d.mip_filter = RHI_MIP_NONE;
    tex_change_sampler(tex, &d);
}

void render_texture_clamp_edges(RhiTexture tex) {
    const RhiSamplerDesc *cur = rhi_sampler_desc(rhi_texture_sampler(tex));
    if (!cur) return;
    RhiSamplerDesc d = *cur;
    d.wrap_u = d.wrap_v = RHI_WRAP_CLAMP;
    tex_change_sampler(tex, &d);
}
void render_texture_filter(int filter, float aniso) {
    if (filter < 0) filter = 0;
    if (filter > 2) filter = 2;
    if (aniso < 1.0f) aniso = 1.0f;
    if (aniso > (float)g_tex_aniso_max) aniso = (float)g_tex_aniso_max;
    if (filter == g_tex_filter && aniso == g_tex_aniso) return;
    g_tex_filter = filter;
    g_tex_aniso = aniso;
    RhiStateSnapshot saved; rhi_cmd_save_state(&saved);
    int live = 0;
    for (int i = 0; i < g_tex_all_n; i++) {
        TrackedTexture t = g_tex_all[i];
        if (!rhi_texture_is_live(t.tex)) continue;
        g_tex_all[live++] = t;
        const RhiSamplerDesc *current = rhi_sampler_desc(rhi_texture_sampler(t.tex));
        if (!current) continue;
        RhiSamplerDesc d = *current;
        d.mip_filter = filter && !t.flat ? RHI_MIP_LINEAR : RHI_MIP_NONE;
        d.max_anisotropy = filter == 2 ? aniso : 1.0f;
        tex_change_sampler(t.tex, &d);
    }
    g_tex_all_n = live;
    rhi_cmd_restore_state(&saved);
}

void render_texture_detail(float aniso) {
    render_texture_filter(g_tex_filter, aniso);
}

/* tex_override.c: sampler + tracking for an override it has just uploaded. */
void render_tex_finish(RhiTexture id, int mipped) {
    rhi_texture_set_sampler(id, tex_sampler(mipped));
    if (mipped) tex_track(id);
}

/* Keyed siblings of the two uploaders: try a user HD override first (only when
   --tex-overrides indexed one for this key), else the unchanged original path.
   The caller keeps `t` for draw mode, alpha policy and measurements. */
RhiTexture upload_tex_keyed(uint32_t key, const char *pack, const N2Tex *t) {
    RhiTexture id = tex_override_upload(key, pack, t);
    return id.id ? id : upload_tex(t);
}
RhiTexture upload_tpk_keyed(uint32_t key, const char *pack, const N2Tex *t) {
    RhiTexture id = tex_override_upload(key, pack, t);
    return id.id ? id : upload_tpk_texture_to_gpu(t);
}

RhiTexture upload_tpk_texture_to_gpu(const N2Tex *t) {
    if (g_tex_s3tc && t->dxtfmt && t->dxt && t->dxtlen > 0) {
        RhiFormat fmt = (t->dxtfmt == 3) ? RHI_FORMAT_BC2
                      : (t->dxtfmt == 5) ? RHI_FORMAT_BC3 : RHI_FORMAT_BC1;
        int bpb = (t->dxtfmt == 1) ? 8 : 16;   /* S3TC block bytes (DXT3/DXT5 = 16) */
        RhiTexture id = rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D, fmt, t->w, t->h, RHI_TEXTURE_SAMPLED});
        if (!id.id) return id;
        /* Replay every complete mip level in the blob (level 0 = base .. 1x1).
           Per-level block count matches n2_mipbytes2 exactly so the offsets line
           up. Only whole levels are uploaded; a chain that reaches 1x1 is a
           complete pyramid (mipmap filtering legal), otherwise fall back to a
           base-only LINEAR filter -- which only ever samples level 0, so a short
           chain can never leave the texture incomplete/black. */
        int lw = t->w, lh = t->h, off = 0, level = 0, complete = 0;
        for (;;) {
            int bw = lw < 4 ? 1 : lw/4, bh = lh < 4 ? 1 : lh/4;
            int sz = bw * bh * bpb;
            if (off + sz > t->dxtlen) break;
            if (rhi_texture_upload(id, 0, level, t->dxt + off, (size_t)sz) != RHI_OK) {
                rhi_texture_destroy(id); return (RhiTexture){0};
            }
            off += sz; level++;
            if (lw == 1 && lh == 1) { complete = 1; break; }
            if (lw > 1) { lw /= 2; } if (lh > 1) lh /= 2;
        }
        rhi_texture_set_sampler(id, tex_sampler(complete));
        if (complete) tex_track(id);   /* anisotropy needs a mip chain */
        return id;
    }
    return upload_tex(t);   /* portable fallback: CPU-decoded RGBA + mipmaps */
}

RhiTexture upload_tex(const N2Tex *t) {
    RhiTexture id = rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,
        t->alpha ? RHI_FORMAT_RGBA8 : RHI_FORMAT_RGB8, t->w, t->h, RHI_TEXTURE_SAMPLED});
    int ok;
    if (!id.id) return id;
    if (t->alpha) {   /* interleave the decal-mask plane -> RGBA */
        unsigned char *px = (unsigned char *)malloc((size_t)t->w * t->h * 4);
        if (!px) { rhi_texture_destroy(id); return (RhiTexture){0}; }
        for (long p = 0; p < (long)t->w * t->h; p++) {
            px[p*4]=t->rgb[p*3]; px[p*4+1]=t->rgb[p*3+1];
            px[p*4+2]=t->rgb[p*3+2]; px[p*4+3]=t->alpha[p];
        }
        ok = rhi_texture_upload(id, 0, 0, px, 0) == RHI_OK;
        free(px);
    } else
        ok = rhi_texture_upload(id, 0, 0, t->rgb, 0) == RHI_OK;
    if (!ok || rhi_texture_generate_mips(id) != RHI_OK) {
        rhi_texture_destroy(id); return (RhiTexture){0};
    }
    rhi_texture_set_sampler(id, tex_sampler(1));
    tex_track(id);
    return id;
}

/* Minimal 3x5 bitmap font (uppercase, digits, _ and -), 5 rows x 3 bits each
   (bit 2 = left column). Rendered as one unit-quad per lit pixel — fine for the
   handful of short labels in the menu. Index: 0=space, 1-10='0'-'9', 11-36=A-Z,
   37='_', 38='-'. */
static const unsigned char FONT3x5[][5] = {
    {0,0,0,0,0},                                     /* space */
    {7,5,5,5,7},{2,2,2,2,2},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1}, /* 0 1 2 3 4 */
    {7,4,7,1,7},{7,4,7,5,7},{7,1,2,2,2},{7,5,7,5,7},{7,5,7,1,7}, /* 5 6 7 8 9 */
    {7,5,7,5,5},{6,5,6,5,6},{7,4,4,4,7},{6,5,5,5,6},{7,4,6,4,7}, /* A B C D E */
    {7,4,6,4,4},{7,4,5,5,7},{5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,7}, /* F G H I J */
    {5,5,6,5,5},{4,4,4,4,7},{5,7,5,5,5},{5,7,7,7,5},{7,5,5,5,7}, /* K L M N O */
    {7,5,7,4,4},{7,5,5,7,1},{7,5,6,5,5},{7,4,7,1,7},{7,2,2,2,2}, /* P Q R S T */
    {5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},{5,5,2,2,2}, /* U V W X Y */
    {7,1,2,4,7},                                     /* Z */
    {0,0,0,0,7},{0,0,7,0,0},{1,1,2,4,4},             /* _ - / */
};
static const unsigned char *glyph3x5(char c) {
    if (c >= '0' && c <= '9') return FONT3x5[1 + (c-'0')];
    if (c >= 'A' && c <= 'Z') return FONT3x5[11 + (c-'A')];
    if (c == '_') return FONT3x5[37];
    if (c == '-') return FONT3x5[38];
    if (c == '/') return FONT3x5[39];
    return FONT3x5[0];
}
/* Draw an uppercase string at NDC (x,y = top-left), pixel size (px,py). Colour +
   uUnlit/uUseTex are set by the caller; this only sets uMVP and draws pixels. */
void draw_text(GpuMesh *quad, const RProg *r, const char *s, float x, float y, float px, float py) {
    for (; *s; s++) {
        const unsigned char *g = glyph3x5(*s);
        for (int row = 0; row < 5; row++)
            for (int col = 0; col < 3; col++)
                if (g[row] & (4 >> col)) {
                    float M[16] = { px*0.85f,0,0,0, 0,py*0.85f,0,0, 0,0,1,0,
                                    x + col*px, y - row*py, 0, 1 };
                    ug2_copy(r->p->uMVP, M, 16);
                    render_draw_gpumesh(quad);
                }
        x += 4*px;   /* 3 columns + 1 gap */
    }
}
float text_width(const char *s, float px) { return (float)strlen(s) * 4 * px; }

void render_body_paint(const RProg *r,const uint8_t rgb[3],int finish) {
    ug2_vec3(r->p->uColor,rgb[0]/255.0f,rgb[1]/255.0f,rgb[2]/255.0f);
    if(r->p->uUseTex>0.5f && r->p->uDecal<0.5f)r->p->uRimTint=1.0f;
    /* [inferred] Finish response only: retail RGB/GLOSS do not specify metallic flakes. */
    r->p->uSpec *= finish==0?0.8f:finish==2?1.1f:1.0f;
}

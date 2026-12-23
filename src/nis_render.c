#include "nis_render.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

struct NisRender {
    const NisSceneChars *s;
    RhiBuffer vbo[NIS_MAX_ACTORS];          /* nv * 5 floats (pos, uv) then nv * 3 (normal) */
    RhiBuffer ibo[NIS_MAX_CHARS];
    RhiTexture tex[NIS_MAX_TEX];
    float *data[NIS_MAX_ACTORS];            /* CPU copy of vbo */
    float centre[NIS_MAX_ACTORS][2];        /* skinned xy centre, for the shadow */
    float *pos, *nrm;                       /* skinning scratch, largest mesh */
    GpuMesh quad;
    float frame;                            /* frame the buffers hold */
};

void nis_render_free(NisRender *nr) {
    if (!nr) return;
    for (int i = 0; i < NIS_MAX_ACTORS; i++) { rhi_buffer_destroy(nr->vbo[i]); free(nr->data[i]); }
    for (int i = 0; i < NIS_MAX_CHARS; i++) rhi_buffer_destroy(nr->ibo[i]);
    for (int i = 0; i < NIS_MAX_TEX; i++) rhi_texture_destroy(nr->tex[i]);
    rhi_buffer_destroy(nr->quad.vbo); rhi_buffer_destroy(nr->quad.nbo); rhi_buffer_destroy(nr->quad.ibo);
    free(nr->pos); free(nr->nrm);
    free(nr);
}

NisRender *nis_render_create(const NisSceneChars *s) {
    if (!s) return NULL;
    NisRender *nr = calloc(1, sizeof *nr);
    if (!nr) return NULL;
    nr->s = s; nr->frame = -1;
    size_t most = 0;
    for (int i = 0; i < s->nmeshes; i++) {
        const NisChar *m = &s->mesh[i];
        if ((size_t)m->nv > most) most = (size_t)m->nv;
        nr->ibo[i] = rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_INDEX, RHI_UPDATE_STATIC,
                                                        (size_t)m->ni * sizeof *m->index, m->index});
        if (!nr->ibo[i].id) goto fail;
    }
    nr->pos = malloc(most * 3 * sizeof(float));
    nr->nrm = malloc(most * 3 * sizeof(float));
    if (!nr->pos || !nr->nrm) goto fail;
    for (int a = 0; a < s->nactors; a++) {
        const NisChar *m = &s->mesh[s->actor[a].mesh];
        size_t bytes = (size_t)m->nv * 8 * sizeof(float);
        nr->data[a] = calloc(1, bytes);
        nr->vbo[a] = rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX, RHI_UPDATE_STREAM, bytes, NULL});
        if (!nr->data[a] || !nr->vbo[a].id) goto fail;
        for (int v = 0; v < m->nv; v++) memcpy(nr->data[a] + v * 5 + 3, m->uv + v * 2, 2 * sizeof(float));
    }
    for (int i = 0; i < s->ntex; i++) {
        N2Tex t = {0};
        t.w = s->tex[i].w; t.h = s->tex[i].h; t.rgb = s->tex[i].rgb; t.alpha = s->tex[i].alpha;
        nr->tex[i] = upload_tex(&t);
        if (!nr->tex[i].id) goto fail;
    }
    nr->quad = make_quad();
    return nr;
fail:
    nis_render_free(nr);
    return NULL;
}

static void skin(NisRender *nr, float frame) {
    const NisSceneChars *s = nr->s;
    if (frame == nr->frame) return;
    nr->frame = frame;
    for (int a = 0; a < s->nactors; a++) {
        const NisActor *actor = &s->actor[a];
        const NisChar *m = &s->mesh[actor->mesh];
        float pose[NIS_MAX_BONES][12], pal[NIS_MAX_BONES][16], lo[2] = {1e30f, 1e30f}, hi[2] = {-1e30f, -1e30f};
        nis_clip_pose(&s->clip[actor->clip], nis_actor_key(s, a, frame), pose);
        nis_skel_palette(&s->skel[actor->skel], (const float (*)[12])pose, pal);
        nis_char_skin(m, (const float (*)[16])pal, actor->matrix, nr->pos, nr->nrm);
        for (int v = 0; v < m->nv; v++) {
            memcpy(nr->data[a] + v * 5, nr->pos + v * 3, 3 * sizeof(float));
            for (int c = 0; c < 2; c++) {
                float p = nr->pos[v * 3 + c];
                if (p < lo[c]) lo[c] = p;
                if (p > hi[c]) hi[c] = p;
            }
        }
        memcpy(nr->data[a] + m->nv * 5, nr->nrm, (size_t)m->nv * 3 * sizeof(float));
        for (int c = 0; c < 2; c++) nr->centre[a][c] = 0.5f * (lo[c] + hi[c]);
        rhi_buffer_replace(nr->vbo[a], (size_t)m->nv * 8 * sizeof(float), nr->data[a]);
    }
}

/* The lamps at a point as cfx_setup in main.c gathers them for a car (0x48ef4d -> 0x48e3d0): the ten
 * nearest inside their outer radius, RGB x attenuation x 0.75 / 255. */
static int gather_lights(const N2LightSrc *src, int n, const float at[3], ClWorldLight out[10]) {
    float dist[10];
    int got = 0;
    for (int i = 0; src && i < n; i++) {
        const N2LightSrc *l = &src[i];
        float v[3] = {l->pos[0] - at[0], l->pos[1] - at[1], l->pos[2] - at[2]};
        float d2 = v[0] * v[0] + v[1] * v[1] + v[2] * v[2], o2 = l->r_out * l->r_out, i2 = l->r_in * l->r_in;
        if (d2 >= o2 || d2 < 1e-6f) continue;
        int k = got < 10 ? got : 10;
        while (k > 0 && dist[k - 1] > d2) k--;
        if (k >= 10) continue;
        if (got < 10) got++;
        for (int j = got - 1; j > k; j--) { out[j] = out[j - 1]; dist[j] = dist[j - 1]; }
        float s = cl_world_light_attenuation(d2, i2, o2) * 0.75f / 255.0f, inv = 1.0f / sqrtf(d2);
        for (int c = 0; c < 3; c++) {
            out[k].dir[c] = v[c] * inv;
            out[k].rgb[c] = (float)((l->rgba >> (8 * c)) & 0xff) * s;
        }
        dist[k] = d2;
    }
    return got;
}

/* Lighting terms of one actor, sampled at its origin (0x436050): the character set plus the lamps there, without
 * the RGB normalisation (0x82dae4 is never written). The eye is at the fixed length 2.78 from the origin
 * (0x48a7d8). Vertices are in bundle space, so the SH and eye are too. */
static void light_setup(const NisRenderPass *pass, const float anchor[16], const float actor[16], UG2Params *p) {
    float v2w[9], w2o[9], at[3], rel[3], d[3];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) { v2w[3 * i + j] = pass->view[i * 4 + j]; w2o[3 * i + j] = anchor[i * 4 + j]; }
    const float *o = actor + 12;
    for (int i = 0; i < 3; i++) at[i] = anchor[i] * o[0] + anchor[4 + i] * o[1] + anchor[8 + i] * o[2] + anchor[12 + i];
    ClWorldLight wl[10];
    int nw = gather_lights(pass->lights, pass->nlights, at, wl);
    cl_build_sh_ex(cl_character_set(), wl, nw, 0, v2w, w2o, p->uCarSH);
    for (int i = 0; i < 3; i++) rel[i] = pass->eye[i] - anchor[12 + i];
    for (int i = 0; i < 3; i++) d[i] = w2o[3 * i] * rel[0] + w2o[3 * i + 1] * rel[1] + w2o[3 * i + 2] * rel[2] - o[i];
    float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    for (int i = 0; i < 3; i++) p->uCarEye[i] = o[i] + (len > 1e-6f ? d[i] / len * 2.78f : 0);
    p->uCarEye[3] = 1;
}

/* Character constants from the submesh's light material. The car path halves oD0 (c24), the character
 * shader does not, hence the factor 2; alpha is arranged to come out as the texture's. */
static void material_setup(const ClData *data, uint32_t hash, UG2Params *p) {
    const ClMaterial *m = cl_find_material(data, hash);
    if (!m) m = cl_find_material(data, 0x2c420d64u);           /* "DEFAULT" */
    ClMatConsts k;
    memset(&k, 0, sizeof k);
    if (m) cl_material_consts(m->f, 0, 0, &k);
    memset(p->uCarMat, 0, sizeof p->uCarMat);
    for (int c = 0; c < 3; c++) {
        p->uCarMat[0][c] = 2 * k.diffuse_min[c];
        p->uCarMat[1][c] = 2 * k.diffuse_range[c];
    }
    p->uCarMat[0][3] = 1;
    p->uCarMat[6][0] = p->uCarMat[6][1] = 1;
}

int nis_render_draw(NisRender *nr, const NisRenderPass *pass, const float anchor[16], float frame30, int shadow) {
    if (!nr || !pass || !pass->r || !pass->light || !anchor) return 0;
    const NisSceneChars *s = nr->s;
    UG2Params *p = pass->r->p, saved = *p;
    UG2CarPipelines pipe;
    render_car_pipelines(pass->r, &pipe);
    skin(nr, frame30);
    int draws = 0;

    p->uUnlit = 0; p->uUseTex = 1; p->uDecal = 0; p->uAlpha = 1; p->uVColor = 0; p->uVista = 0;
    p->uEmissiveTex = 0; p->uFresnel = 0; p->uRoadReflection = 0; p->uEnvReady = 0; p->uUVCheck = 0;
    p->uSoft = 0; p->uTex = 0;
    ug2_vec3(p->uColor, 1, 1, 1);

    if (shadow) {                                    /* soft blob (uSoft radial falloff) */
        p->uUnlit = 1; p->uSoft = 1; p->uAlpha = 0.55f; p->uAlphaTest = 0; p->uTextureAlpha = 0; p->uCarModel = 0;
        ug2_vec3(p->uColor, 0, 0, 0);
        rhi_cmd_bind_pipeline(pipe.glass);
        for (int a = 0; a < s->nactors; a++) {
            float local[16] = {0.9f, 0, 0, 0, 0, 0.9f, 0, 0, 0, 0, 1, 0,
                               nr->centre[a][0] - 0.45f, nr->centre[a][1] - 0.45f, 0.02f, 1}, world[16];
            mat_mul(anchor, local, world);
            mat_mul(pass->viewproj, world, p->uMVP);
            render_model(pass->r, world);
            rhi_cmd_bind_vertex_buffer(0, nr->quad.vbo, 0);
            rhi_cmd_bind_vertex_buffer(1, nr->quad.nbo, 0);
            rhi_cmd_bind_vertex_buffer(2, (RhiBuffer){0}, 0);
            rhi_cmd_bind_index_buffer(nr->quad.ibo);
            rhi_cmd_draw_indexed((uint32_t)nr->quad.nidx, 0);
            draws++;
        }
        p->uUnlit = 0; p->uSoft = 0; p->uAlpha = 1;
        ug2_vec3(p->uColor, 1, 1, 1);
    }

    p->uCarModel = 1;
    mat_mul(pass->viewproj, anchor, p->uMVP);
    render_model(pass->r, anchor);
    p->uFogDensity = 0;                              /* the character shader has no fog */
    /* Opaque and cut-out first, then blended, then additive (texture record draw mode). */
    for (int phase = 0; phase < 3; phase++)
        for (int a = 0; a < s->nactors; a++) {
            const NisActor *actor = &s->actor[a];
            const NisChar *m = &s->mesh[actor->mesh];
            const float *am = actor->matrix;
            int mirrored = am[0] * (am[5] * am[10] - am[6] * am[9]) - am[1] * (am[4] * am[10] - am[6] * am[8]) +
                           am[2] * (am[4] * am[9] - am[5] * am[8]) < 0;
            light_setup(pass, anchor, am, p);
            for (int k = 0; k < m->nsub; k++) {
                const NisCharSub *sub = &m->sub[k];
                int mode = sub->tex >= 0 ? s->tex[sub->tex].mode : N2_DRAW_OPAQUE;
                int want = mode == N2_DRAW_BLEND ? 1 : mode == N2_DRAW_ADD ? 2 : 0;
                if (want != phase || !sub->count) continue;
                /* Retail triangles are counter-clockwise from outside. */
                rhi_cmd_bind_pipeline(phase == 1 ? pipe.glass : phase == 2 ? pipe.halo
                                      : pipe.opaque[mirrored ? RHI_CULL_FRONT : RHI_CULL_BACK]);
                material_setup(pass->light, sub->material, p);
                p->uUseTex = sub->tex >= 0 ? 1.0f : 0.0f;
                p->uAlphaTest = mode == N2_DRAW_CUTOUT ? 1.0f : 0.0f;
                p->uTextureAlpha = phase ? 1.0f : 0.0f;
                if (sub->tex >= 0) rhi_cmd_bind_texture(0, nr->tex[sub->tex]);
                rhi_cmd_bind_vertex_buffer(0, nr->vbo[a], 0);
                rhi_cmd_bind_vertex_buffer(1, nr->vbo[a], (uint32_t)(m->nv * 5 * sizeof(float)));
                rhi_cmd_bind_vertex_buffer(2, (RhiBuffer){0}, 0);
                rhi_cmd_bind_index_buffer(nr->ibo[actor->mesh]);
                rhi_cmd_draw_indexed((uint32_t)sub->count, (uint32_t)sub->first);
                draws++;
            }
        }
    *p = saved;
    return draws;
}

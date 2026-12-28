#include "data_path.h"
/* Retail car lighting model; see car_lighting.h and CAR-FX.md for the recorded facts. */
#include "car_lighting.h"
#include "nfsu2.h"
#include "render_params.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CL_SET_CHUNK 0x0003B700u
#define CL_SET_SIZE  0x74u
#define CL_MAT_CHUNK 0x00135200u
#define CL_MAT_SIZE  0xA0u

static uint32_t rd32(const unsigned char *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static float rdf(const unsigned char *p) { uint32_t u = rd32(p); float f; memcpy(&f, &u, 4); return f; }

/* Material registration at 0x48e0b7 applies the glass alpha table before
 * the renderer computes the material's facing-dependent range. */
static void apply_glass_alpha(ClMaterial *material) {
    float minimum, maximum;
    switch (material->hash) {
    case 0x471a1dcau: case 0x3ed70c43u: case 0x12c9453cu:
        minimum = .3f; maximum = 1.f; break; /* 0x7ff060 / 0x7ff070 */
    case 0x89946400u: case 0x89f23a14u:
        minimum = .3f; maximum = 1.f; break; /* 0x7ff064 / 0x7ff074 */
    case 0x8050ca3fu: case 0x8a616c4cu: case 0xd68ea0c1u: case 0xd6ec76d5u:
        minimum = .4f; maximum = 1.f; break; /* 0x7ff068 / 0x7ff078 */
    case 0x23e6a3f4u: case 0x2388dd82u: case 0x23e6b396u: case 0x6cf41096u:
    case 0x8062e2c0u: case 0x8cbe3497u: case 0x8cb694edu: case 0x8cb61dcdu:
    case 0x8cb95e6bu: case 0x8cbc02ecu: case 0xc9d2b801u: case 0xb3645f81u:
        minimum = .5f; maximum = 1.f; break; /* 0x7ff06c / 0x7ff07c */
    case 0xa6348ee3u: case 0x33a26cb6u:
        minimum = .4f; maximum = .8f; break; /* 0x7ff080 / 0x7ff084 */
    default:
        return;
    }
    material->f[8] = minimum;
    material->f[9] = maximum;
}

static uint32_t cl_hash(const char *s) {   /* EA string hash: h = h*33 + c from 0xFFFFFFFF */
    uint32_t h = 0xFFFFFFFFu;
    while (*s) h = h * 33u + (unsigned char)*s++;
    return h;
}

/* Walks top-level chunks; light sets sit at top level of the decompressed front-end pack. */
int cl_parse_sets(const unsigned char *data, size_t len, ClLightSet **out) {
    *out = NULL;
    for (size_t o = 0; o + 8 <= len;) {
        uint32_t id = rd32(data + o), size = rd32(data + o + 4);
        if (size > len - o - 8) break;
        if (id == CL_SET_CHUNK && size && size % CL_SET_SIZE == 0) {
            int n = (int)(size / CL_SET_SIZE);
            ClLightSet *s = calloc((size_t)n, sizeof *s);
            if (!s) return 0;
            for (int i = 0; i < n; i++) {
                const unsigned char *r = data + o + 8 + (size_t)i * CL_SET_SIZE;
                s[i].hash = rd32(r);
                for (int k = 0; k < 3; k++) {
                    const unsigned char *l = r + 0x20 + k * 0x1C;
                    s[i].light[k].camera_relative = rd32(l);
                    s[i].light[k].heading = rdf(l + 4);
                    s[i].light[k].elevation = rdf(l + 8);
                    for (int c = 0; c < 3; c++) s[i].light[k].rgb[c] = rdf(l + 12 + 4 * c);
                    s[i].light[k].intensity = rdf(l + 24);
                }
            }
            *out = s;
            return n;
        }
        o += 8 + (size_t)size;
    }
    return 0;
}

int cl_parse_materials(const unsigned char *data, size_t len, ClMaterial **out) {
    int n = 0, cap = 0;
    ClMaterial *m = NULL;
    for (size_t o = 0; o + 8 <= len;) {
        uint32_t id = rd32(data + o), size = rd32(data + o + 4);
        if (size > len - o - 8) break;
        if (id == CL_MAT_CHUNK && size >= CL_MAT_SIZE) {
            if (n == cap) {
                cap = cap ? cap * 2 : 64;
                ClMaterial *g = realloc(m, (size_t)cap * sizeof *m);
                if (!g) { free(m); *out = NULL; return 0; }
                m = g;
            }
            const unsigned char *r = data + o + 8;
            m[n].hash = rd32(r + 0x0C);
            for (int k = 0; k < 28; k++) m[n].f[k] = rdf(r + 0x30 + 4 * k);
            if (rd32(r + 0x10) == 3) apply_glass_alpha(m + n);
            n++;
        }
        o += 8 + (size_t)size;
    }
    *out = m;
    return n;
}

static unsigned char *read_all(const char *path, size_t *len) {
    FILE *f = n2_data_fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    unsigned char *b = n > 0 ? malloc((size_t)n) : NULL;
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f);
    *len = b ? (size_t)n : 0;
    return b;
}

int cl_load(ClData *d, const char *root) {
    memset(d, 0, sizeof *d);
    char path[1024];
    size_t len = 0;
    snprintf(path, sizeof path, "%s/FRONTEND/FrontB.lzc", root);
    unsigned char *packed = read_all(path, &len);
    if (packed && len >= 16) {
        int usize = (int)rd32(packed + 8);
        unsigned char *raw = usize > 0 ? malloc((size_t)usize) : NULL;
        int got = raw ? n2_jdlz(packed, (int)len, raw, usize) : 0;
        if (got == usize) d->nsets = cl_parse_sets(raw, (size_t)got, &d->sets);
        free(raw);
    }
    free(packed);
    snprintf(path, sizeof path, "%s/GLOBAL/GLOBALB.BUN", root);
    unsigned char *glob = read_all(path, &len);
    if (glob) d->nmats = cl_parse_materials(glob, len, &d->mats);
    free(glob);
    if (!d->nsets || !d->nmats) fprintf(stderr, "car lighting: %d light sets, %d materials\n", d->nsets, d->nmats);
    return d->nsets > 0 && d->nmats > 0;
}

void cl_free(ClData *d) {
    if (!d) return;
    free(d->sets);
    free(d->mats);
    memset(d, 0, sizeof *d);
}

const ClLightSet *cl_find_set(const ClData *d, const char *name) {
    /* Retail lookup miss at 0x48a300 selects the record at 0x7f3e10. */
    static const ClLightSet fallback = {
        .light = {
            {1, 149.f, 100.f, {1.f, 1.f, 1.f}, .2f},
            {1, 303.f,  36.f, {1.f, 1.f, 1.f}, .2f},
            {1,  76.f,  22.f, {1.f, 1.f, 1.f}, .2f},
        },
    };
    uint32_t h = cl_hash(name);
    for (int i = 0; i < d->nsets; i++) if (d->sets[i].hash == h) return &d->sets[i];
    return &fallback;
}

const ClMaterial *cl_find_material(const ClData *d, uint32_t hash) {
    for (int i = 0; i < d->nmats; i++) if (d->mats[i].hash == hash) return &d->mats[i];
    return NULL;
}

static void mul3(const float m[9], const float v[3], float o[3]) {
    for (int j = 0; j < 3; j++) o[j] = m[3 * j] * v[0] + m[3 * j + 1] * v[1] + m[3 * j + 2] * v[2];
}

static double light_angle_radians(float degrees) {
    /* 0x48a310 truncates the scaled angle, then divides by 360 as an
       integer. The trig input at 0x43c393 wraps to one unsigned turn. */
    double units = trunc((double)degrees * 65536.0 / 360.0);
    return fmod(units, 65536.0) * (2.0 * M_PI / 65536.0);
}

/* One light added to every channel: the retail per-light term (CAR-FX.md "Add"), including its
 * halved yz coefficient. */
static void sh_add(float sh[10][4], const float colour[4], float scale, const float d[3]) {
    float x = d[0], y = d[1], z = d[2], z3 = 3.f * z * z - 1.f;
    for (int c = 0; c < 4; c++) {
        float l = colour[c] * scale;
        sh[0][c] += l * (0.25f - 0.078125f * z3);
        sh[1][c] += 0.234375f * l * (x * x - y * y);
        sh[2][c] -= 0.234375f * l * (x * x - y * y);
        sh[3][c] += 0.234375f * l * z3;
        sh[4][c] += 0.9375f * l * x * y;
        sh[5][c] += 0.9375f * l * x * z;
        sh[6][c] += 0.46875f * l * y * z;
        sh[7][c] += 0.5f * l * x;
        sh[8][c] += 0.5f * l * y;
        sh[9][c] += 0.5f * l * z;
    }
}

/* Driving rig: both driving car submissions pass the executable record at 0x7f3f00
 * (0x631879 -> 0x620ae0, 0x6318dd -> 0x6162e0); rows at +0x20/+0x3c/+0x58, all camera relative. */
const ClLightSet *cl_driving_set(void) {
    static const ClLightSet rig = { 0, {
        {1, 200.f, 90.f, {1.f, 1.f, 1.f}, .50f},
        {1,  42.f, 33.f, {1.f, 1.f, 1.f}, .35f},
        {1, 219.f, 10.f, {1.f, 1.f, 1.f}, .10f},
    } };
    return &rig;
}

/* Character set at 0x7f3ff0, rows at +0x20, pushed at 0x5d6c97 for skinned models (header +0xe & 0x40, 0x488ec0). */
const ClLightSet *cl_character_set(void) {
    static const ClLightSet set = { 0, {
        {1, 200.f, 50.f, {1.f, 1.f, 1.f}, .2f},
        {1, 0.f, 330.f, {1.f, 1.f, 1.f}, .2f},
        {1, 0.f, 0.f, {1.f, 1.f, 1.f}, .2f},
    } };
    return &set;
}

static void add_light(float sh[10][4], const float rgb[3], const float world[3], const float world_to_object[9]) {
    float obj[3];
    mul3(world_to_object, world, obj);
    float n = sqrtf(obj[0] * obj[0] + obj[1] * obj[1] + obj[2] * obj[2]);
    if (n <= 1e-6f) return;
    for (int c = 0; c < 3; c++) obj[c] /= n;
    float colour[4] = { rgb[0], rgb[1], rgb[2], 0 };
    colour[3] = 0.29f * colour[0] + 0.54f * colour[1] + 0.17f * colour[2];   /* 0x48f2be-0x48f2d2 */
    float back[3] = { -obj[0], -obj[1], -obj[2] };
    sh_add(sh, colour, 1.f, obj);
    sh_add(sh, colour, -0.05f, back);
}

void cl_build_sh_ex(const ClLightSet *set, const ClWorldLight *extra, int nextra, int rgb_normalise,
                    const float view_to_world[9], const float world_to_object[9], float sh[10][4]) {
    memset(sh, 0, sizeof(float) * 40);
    for (int k = 0; set && k < 3; k++) {
        const ClLight *l = &set->light[k];
        double h = light_angle_radians(l->heading + 180.f);
        double polar = light_angle_radians(90.f - l->elevation);
        float d[3] = { sin(polar) * cos(h), sin(polar) * sin(h), cos(polar) }, world[3];
        if (l->camera_relative) {
            /* light-set axes -> retail camera axes (x right, y down, z forward) -> GL eye axes
             * (x right, y up, z back) -> world */
            float eye[3] = { -d[1], d[2], -d[0] };
            mul3(view_to_world, eye, world);
        } else {
            memcpy(world, d, sizeof world);
        }
        float rgb[3] = { l->rgb[0] * l->intensity, l->rgb[1] * l->intensity, l->rgb[2] * l->intensity };
        add_light(sh, rgb, world, world_to_object);
    }
    /* World lights gathered at the car (0x48ef4d -> 0x48e3d0): RGB already attenuated and x0.75/255. */
    for (int k = 0; k < nextra; k++) add_light(sh, extra[k].rgb, extra[k].dir, world_to_object);
    /* 0x48f3fe -> 0x489ed0: W scaled to an L2 norm of 0.8 over the ten terms. */
    float norm = 0;
    for (int i = 0; i < 10; i++) norm += sh[i][3] * sh[i][3];
    norm = sqrtf(norm);
    if (norm > 1e-6f) for (int i = 0; i < 10; i++) sh[i][3] *= 0.8f / norm;
    /* Gated by 0x82dae4: one common RGB factor, 1 / the largest channel norm (0x489edf-0x48a154). */
    if (rgb_normalise) {
        float big = 0;
        for (int c = 0; c < 3; c++) {
            float cn = 0;
            for (int i = 0; i < 10; i++) cn += sh[i][c] * sh[i][c];
            cn = sqrtf(cn);
            if (cn > big) big = cn;
        }
        if (big > 1e-6f) for (int i = 0; i < 10; i++) for (int c = 0; c < 3; c++) sh[i][c] /= big;
    }
}

void cl_build_sh(const ClLightSet *set, const float view_to_world[9], const float world_to_object[9],
                 float sh[10][4]) {
    cl_build_sh_ex(set, NULL, 0, 0, view_to_world, world_to_object, sh);
}

void cl_material_consts(const float f[28], unsigned draw_flags, int reflections, ClMatConsts *c) {
    const int environment = reflections && (draw_flags & N2_CAR_MAT_ENVIRONMENT);
    const int lighting = !environment || (draw_flags & N2_CAR_MAT_LIGHTING);
    memset(c, 0, sizeof *c);
    for (int k = 0; k < 3; k++) {
        if (lighting) {
            c->diffuse_min[k] = f[0] * f[1 + k];
            c->diffuse_range[k] = f[4] * f[5 + k] - c->diffuse_min[k];
            c->spec_min[k] = f[11] * f[12 + k];
            c->spec_range[k] = f[15] * f[16 + k] - c->spec_min[k];
        }
        if (environment) {
            c->env_min[k] = 0.5f * f[20] * f[21 + k];
            c->env_range[k] = 0.5f * f[24] * f[25 + k] - c->env_min[k];
        }
    }
    if (lighting) {
        c->diffuse_min[3] = f[8];
        c->diffuse_range[3] = f[9] - f[8];
    }
    c->pow[0] = 1.1f * f[10];
    c->pow[1] = f[19];
}

void cl_local_eye(const float e[3], float out[4]) { cl_local_eye_clamp(e, 8.0f, out); }

/* 0x48a7b3-0x48a838: view index 3 (front end) clamps the eye length to 2.78-8, other views to 2.78. */
void cl_local_eye_clamp(const float e[3], float eye_max, float out[4]) {
    float n = sqrtf(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
    float len = n < 2.78f ? 2.78f : n > eye_max ? eye_max : n;
    for (int k = 0; k < 3; k++) out[k] = n > 1e-6f ? e[k] / n * len : 0.f;
    out[3] = 1.f;
}

static void car_light_rotate_sh(const float model[16], float sh[10][4]) {
    for(int channel=0;channel<4;channel++){
        float rotated[3][3];
        const float q[3][3]={
            {sh[1][channel],.5f*sh[4][channel],.5f*sh[5][channel]},
            {.5f*sh[4][channel],sh[2][channel],.5f*sh[6][channel]},
            {.5f*sh[5][channel],.5f*sh[6][channel],sh[3][channel]}
        };
        const float linear[3]={sh[7][channel],sh[8][channel],sh[9][channel]};
        for(int i=0;i<3;i++){
            sh[7+i][channel]=0;
            for(int j=0;j<3;j++){
                sh[7+i][channel]+=model[4*i+j]*linear[j];
                rotated[i][j]=0;
                for(int a=0;a<3;a++)for(int b=0;b<3;b++)
                    rotated[i][j]+=model[4*i+a]*q[a][b]*model[4*j+b];
            }
        }
        /* On unit directions x²+y²+z²=1. Use the retail x²/y² pair. */
        const float mean=.5f*(rotated[0][0]+rotated[1][1]);
        sh[0][channel]+=mean;
        for(int i=0;i<3;i++)sh[1+i][channel]=rotated[i][i]-mean;
        sh[4][channel]=2*rotated[0][1];
        sh[5][channel]=2*rotated[0][2];
        sh[6][channel]=2*rotated[1][2];
    }
}

float cl_world_light_attenuation(float d2, float inner2, float outer2) {
    if (d2 >= outer2) return 0.f;
    if (d2 <= inner2 || outer2 <= inner2) return 1.f;
    return (outer2 - d2) / (outer2 - inner2);
}

/* The live car draw uploads part-space SH and eye, then display WorldView
 * in D3D right/down/forward axes for the reflection lookup. */
uint32_t cl_paint_material(uint32_t material, uint32_t paint_material) {
    return material == N2_MAT_CARSKIN && paint_material ? paint_material : material;
}

void cl_audio_light_scale(UG2Params *p,int audio_lit,float trunk_open) {
    if(!p || !audio_lit || p->uCarModel<.5f)return;
    float scale=.9f*fmaxf(0.f,fminf(1.f,trunk_open));
    for(int i=0;i<10;i++)for(int j=0;j<4;j++)p->uCarSH[i][j]*=scale;
}

int cl_draw_setup(const ClData *data,const ClLightSet *set,const ClWorldLight *extra,int nextra,
                  int rgb_normalise,float eye_max,UG2Params *p,const float view[16],const float model[16],
                  const float eye[3],uint32_t material,unsigned draw_flags) {
    const ClMaterial *m=cl_find_material(data,material);
    if(!m)m=cl_find_material(data,0x2c420d64u);   /* "DEFAULT" light material */
    if(!m){p->uCarModel=0;return 0;}
    float v2w[9],w2o[9];
    for(int i=0;i<3;i++)for(int j=0;j<3;j++){v2w[3*i+j]=view[i*4+j];w2o[3*i+j]=model[i*4+j];}
    static const float identity[9]={1,0,0,0,1,0,0,0,1};
    cl_build_sh_ex(set,extra,nextra,rgb_normalise,v2w,identity,p->uCarSH);
    car_light_rotate_sh(model,p->uCarSH);
    float rel[3]={eye[0]-model[12],eye[1]-model[13],eye[2]-model[14]},obj[3];
    /* 0x48a6b8 inverts the part matrix. The wheel basis is orthogonal
       but can be scaled by the wheel fit, so its transpose alone is insufficient. */
    for(int i=0;i<3;i++){
        const float *axis=w2o+3*i;
        const float length_squared=axis[0]*axis[0]+axis[1]*axis[1]+axis[2]*axis[2];
        obj[i]=length_squared>0 ?
            (axis[0]*rel[0]+axis[1]*rel[1]+axis[2]*rel[2])/length_squared : 0;
    }
    cl_local_eye_clamp(obj,eye_max,p->uCarEye);
    for(int i=0;i<3;i++){
        float sign=i?-1.f:1.f;   /* GL eye (x right, y up, z back) -> retail view (x right, y down, z fwd) */
        for(int c=0;c<4;c++){
            float e=c==3?view[12+i]:0;
            for(int k=0;k<3;k++)e+=view[k*4+i]*model[c*4+k];
            p->uCarView[i][c]=sign*e;
        }
    }
    ClMatConsts k;cl_material_consts(m->f,draw_flags,p->uEnvReady>0.5f,&k);
    memcpy(p->uCarMat[0],k.diffuse_min,16);memcpy(p->uCarMat[1],k.diffuse_range,16);
    memcpy(p->uCarMat[2],k.spec_min,16);memcpy(p->uCarMat[3],k.spec_range,16);
    memcpy(p->uCarMat[4],k.env_min,16);memcpy(p->uCarMat[5],k.env_range,16);memcpy(p->uCarMat[6],k.pow,16);
    p->uCarModel=1;return 1;
}


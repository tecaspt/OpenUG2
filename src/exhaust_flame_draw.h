/* exhaust_flame_draw.h -- the flame at the player's exhaust tips. Included by main.c only.
 *
 * Retail (docs/parity/NITROUS-FLAME.md): 0x5ebe00 calls car effect 10, CARFX_NITRO, on some gear changes with a strength;
 * that strength is the emitter time of one burst, so `rate` times it is the number of particles (0x615de0, 0x491fa1).
 * The emitter sits at the exhaust markers of the car (0x63973d). Same emitter routine as the nitrous purge. */
#ifndef OPENUG2_EXHAUST_FLAME_DRAW_H
#define OPENUG2_EXHAUST_FLAME_DRAW_H
#include "nos_purge_draw.h"
#include "split_view.h"
#include "speed_blur.h"

typedef struct {
    NosPurge effect;
    NosPurgeFx fx;
    RhiTexture texture;
    int loaded, additive;
    const void *meshes;                 /* the car scene the markers were read from */
    float tip[NOS_PURGE_PLACES][2][3];
    uint8_t have[NOS_PURGE_PLACES][2];
} ExhaustFlame;

/* A road rival samples its tips on simulation ticks. The film and the
 * player still supply bursts and age their own particles in the draw pass. */
typedef struct {
    NosPurgeFx fx;
    float wait[NOS_PURGE_EMITTERS][2];
} RivalPlume;

static inline int exhaust_flame_draw(const ExhaustFlame *d,NosPurgeFx *fx,const RProg *rp,
                                     int ticks,const float eye[3],const float V[16],const float P[16],
                                     const float MVP[16],int width,int visible) {
    static RenderSprite sprite[NOS_PURGE_LIVE];
    ShopFxView view = { .pixels = P[0] * 0.5f * (float)(width < 1280 ? width : 1280), .cap = 512 };
    for (int a = 0; a < 3; a++) {
        view.pos[a] = eye[a]; view.right[a] = V[4*a]; view.up[a] = V[4*a+1]; view.forward[a] = -V[4*a+2];
    }
    int n = 0;
    for (int i = 0; i < fx->n; i++)
        n += shop_fx_sprite(&d->effect.emitter[fx->live[i].emitter].def, &fx->live[i].p, &view, &sprite[n]);
    for (int t = 0; t < ticks; t++) nos_purge_step(fx, &d->effect, 1.0f / PHYS_TICKRATE);
    RenderSpriteBatch batch = { d->texture, 0, n, d->additive };
    return n && visible ? render_sprites(rp, sprite, &batch, 1, MVP) : 0;
}

/* burst: strength of a flame event since the last frame, 0 without one. velocity in m/s. Returns the draws. */
static inline int exhaust_flame_frame(ExhaustFlame *d, const RProg *rp, const char *dataroot, const unsigned char *geometry,
                                      long geometry_len, const N2Scene *car, const float model[16], const float velocity[3],
                                      float burst, int ticks, const float eye[3], const float V[16], const float P[16],
                                      const float MVP[16], int width, int visible, const float emit_eye[3]) {
    if (burst <= 0 && !d->fx.n) return 0;
    if (!d->loaded) {
        long len = 0;
        unsigned char *data = load_global_car_data(dataroot, &len);
        d->loaded = 1;
        if (data) nos_purge_read_effect(&d->effect, data, len, "CARFX_NITRO");
        free(data);
        if (d->effect.nemitter) d->texture = nos_purge_texture(dataroot, d->effect.emitter[0].texture, &d->additive);
        printf("exhaust flame: %d emitters, texture %s, %s\n", d->effect.nemitter, d->texture.id ? "ok" : "missing",
               d->additive ? "additive" : "blended");
    }
    if (!d->effect.nemitter || !d->texture.id) return 0;
    if (geometry && d->meshes != car->meshes) {
        static const uint32_t mark[2] = { 0xbcf8a18bu, 0xbd7cf15eu };
        d->meshes = car->meshes;
        for (int s = 0; s < 2; s++) {
            float m[16];
            d->have[0][s] = n2_car_socket_frame(geometry, geometry_len, car, mark[s], m, 1) > 0;
            if (d->have[0][s]) memcpy(d->tip[0][s], m + 12, 3 * sizeof(float));
        }
    }
    if (burst > 0) nos_purge_emit(&d->fx, &d->effect, (const float (*)[2][3])d->tip, (const uint8_t (*)[2])d->have,
                                  model, velocity, emit_eye, burst);
    return exhaust_flame_draw(d,&d->fx,rp,ticks,eye,V,P,MVP,width,visible);
}
/* The hood nozzles and exhaust tips of a car whose geometry file is not kept after loading. */
typedef struct { float at[2][2][3]; uint8_t have[2][2]; } CarExhaustMounts;
static inline void car_exhaust_mounts(CarExhaustMounts *m, const unsigned char *geometry, long len, const N2Scene *car) {
    static const uint32_t mark[2][2] = {{ NOS_PURGE_MARK_LEFT, NOS_PURGE_MARK_RIGHT }, { 0xbcf8a18bu, 0xbd7cf15eu }};
    for (int k = 0; k < 2; k++) for (int s = 0; s < 2; s++) {
        float frame[16];
        m->have[k][s] = n2_car_socket_frame(geometry, len, car, mark[k][s], frame, 1) > 0;
        if (m->have[k][s]) memcpy(m->at[k][s], frame + 12, 3 * sizeof(float));
    }
}
/* Per-car storage; resource definitions and attachment rules stay in the existing emitters. */
typedef struct {
    NosPurgeDraw purge;
    ExhaustFlame flame;
} CarExhaustDraw;

static inline int car_exhaust_frame(CarExhaustDraw *d, const RProg *rp, const char *dataroot, uint32_t key,
                                    const unsigned char *geometry, long geometry_len, const CarExhaustMounts *mounts,
                                    const N2Scene *car, const float hub[3], float radius, const float model[16], const float velocity[3],
                                    int burning, float throttle, int particles, float burst, int ticks, int view,
                                    int views, const float eye[3], const float V[16], const float P[16],
                                    const float MVP[16], int width, int visible, const float emit_eye[3]) {
    if (!geometry && mounts) {
        memcpy(d->purge.nozzle[NOS_PURGE_HOOD], mounts->at[0], sizeof mounts->at[0]);
        memcpy(d->purge.have[NOS_PURGE_HOOD], mounts->have[0], sizeof mounts->have[0]);
        d->purge.have[NOS_PURGE_WHEEL][0] = d->purge.have[NOS_PURGE_WHEEL][1] = 1;
        memcpy(d->flame.tip[0], mounts->at[1], sizeof mounts->at[1]);
        memcpy(d->flame.have[0], mounts->have[1], sizeof mounts->have[1]);
    }
    int purging = particles && speed_blur_purging(burning, throttle, hypotf(velocity[0], velocity[1]));
    int draws = nos_purge_frame(&d->purge, rp, dataroot, key, geometry, geometry_len, car, hub, radius,
        model, velocity, purging, sv_effect_ticks(view, ticks), eye, V, P, MVP, width, visible, emit_eye);
    /* Exhaust draws before aging. Defer that aging to the last view so both see the same particles. */
    draws += exhaust_flame_frame(&d->flame, rp, dataroot, geometry, geometry_len, car, model, velocity,
        sv_effect_burst(view, particles, burst), sv_effect_age_ticks(view, views, ticks),
        eye, V, P, MVP, width, visible, emit_eye);
    return draws;
}
#endif

/* Shared resources, per-car particles. Simulation owns clocks; every view only draws. */
#ifndef OPENUG2_TYRE_FX_DRAW_H
#define OPENUG2_TYRE_FX_DRAW_H
#include "tyre_fx.h"
#include "nos_purge_draw.h"
typedef struct {
    int loaded;
    NosPurge effect[TYRE_FX_SURFACES];
    RhiTexture texture[TYRE_FX_SURFACES][NOS_PURGE_EMITTERS];
    int additive[TYRE_FX_SURFACES][NOS_PURGE_EMITTERS];
} TyreFxAssets;
static inline void tyre_fx_load(TyreFxAssets *a, const char *root) {
    if (a->loaded) return;
    a->loaded = 1;
    long n = 0;
    unsigned char *data = load_global_car_data(root, &n);
    if (!data) return;
    for (int i = 0; i < TYRE_FX_SURFACES; i++) {
        NosPurge *r = &a->effect[i];
        const char *group = tyre_fx_group(i);
        if (!*group) continue;
        nos_purge_read_effect(r, data, n, group);
        for (int k = 0; k < r->nemitter; k++) {
            /* Share identical sheets across surfaces and emitters. */
            for (int j = 0; j <= i && !a->texture[i][k].id; j++) {
                NosPurge *other = &a->effect[j];
                int limit = j == i ? k : other->nemitter;
                for (int l = 0; l < limit; l++) if (!strcmp(r->emitter[k].texture, other->emitter[l].texture)) {
                    a->texture[i][k] = a->texture[j][l]; a->additive[i][k] = a->additive[j][l]; break;
                }
            }
            if (!a->texture[i][k].id) a->texture[i][k] = nos_purge_texture(root, r->emitter[k].texture, &a->additive[i][k]);
        }
    }
    free(data);
    printf("tyre effects: road %d emitters, texture %s\n", a->effect[1].nemitter, a->texture[1][0].id ? "ok" : "missing");
}
static inline void tyre_fx_tick(TyreFxCar *car, const TyreFxAssets *a, const TyreFxWheel wheel[4],
                                const float velocity[3], float heading, float dt) {
    tyre_fx_update(car,a->effect,wheel,velocity,heading,1,dt);
}
static inline int tyre_fx_draw(const TyreFxCar *car, const TyreFxAssets *a, const RProg *rp,
                               const float eye[3], const float V[16], const float P[16], const float MVP[16], int width) {
    static RenderSprite sprite[NOS_PURGE_LIVE];
    ShopFxView view = { .pixels = P[0] * .5f * (float)(width < 1280 ? width : 1280), .cap = 512 };
    for (int k = 0; k < 3; k++) { view.pos[k] = eye[k]; view.right[k] = V[4*k]; view.up[k] = V[4*k+1]; view.forward[k] = -V[4*k+2]; }
    int draws = 0;
    for (int s = 0; s < TYRE_FX_SURFACES; s++) for (int e = 0; e < a->effect[s].nemitter; e++) {
        const NosPurge *r = &a->effect[s]; int n = 0;
        if (!a->texture[s][e].id) continue;
        for (int i = 0; i < car->fx[s].n; i++) if (car->fx[s].live[i].emitter == e)
            n += shop_fx_sprite(&r->emitter[e].def, &car->fx[s].live[i].p, &view, &sprite[n]);
        RenderSpriteBatch batch = { a->texture[s][e], 0, n, a->additive[s][e] };
        if (n) draws += render_sprites(rp, sprite, &batch, 1, MVP);
    }
    return draws;
}
#endif

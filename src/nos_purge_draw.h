/* nos_purge_draw.h -- game side of the player's nitrous purge; rules in nos_purge.h. Included by main.c only. */
#ifndef OPENUG2_NOS_PURGE_DRAW_H
#define OPENUG2_NOS_PURGE_DRAW_H
#include "nos_purge.h"
#include "shop_marker_draw.h"

typedef struct {
    NosPurge purge;
    NosPurgeFx fx;
    uint32_t key;                       /* the part that is loaded */
    RhiTexture texture;
    const void *meshes;                 /* the car scene the markers were read from */
    float nozzle[NOS_PURGE_PLACES][2][3];
    uint8_t have[NOS_PURGE_PLACES][2];
} NosPurgeDraw;

static inline uint32_t nos_purge_installed(const CareerHost *career, const char *car) {
    const PresetCar *loan = ch_loan_look(career, car);
    if (loan) {
        for (int i = 0; i < loan->nslot; i++) if (loan->slot[i].off == NOS_PURGE_PRESET) return loan->slot[i].hash;
        return 0;
    }
    const CareerState *s = &career->st;
    return s->active < s->nowned && s->active < CR_MAX_OWNED && !strcmp(s->owned[s->active], car) ?
        s->extra_visual[s->active][NOS_PURGE_SLOT] : 0;
}

/* Reads the part's data and its texture. A part whose data is missing stays loaded with no emitter. */
static inline void nos_purge_load(NosPurgeDraw *d, const char *dataroot, uint32_t key) {
    d->key = key; d->fx.n = 0; d->purge.nemitter = 0;
    if (!key) return;
    long len = 0;
    unsigned char *data = load_global_car_data(dataroot, &len);
    if (data) nos_purge_read(&d->purge, data, len, key);
    free(data);
    if (d->purge.nemitter && !d->texture.id) {      /* all purge emitters share one texture */
        char path[1024];
        snprintf(path, sizeof path, "%s/GLOBAL/InGameCommon.bun", dataroot);
        if ((data = n2_read_file(path, &len))) {
            N2Tpk tpk = n2_tpk_open(data, len);
            N2Tex tex = {0};
            for (int b = 0; b < tpk.nblk; b++) tpk.blk[b].dbase = tm_payload_base(data, tpk.blk[b].dbase);
            if (n2_tpk_decode(data, len, tpk, cd_hash(d->purge.emitter[0].texture), &tex)) {
                d->texture = upload_tex(&tex);
                render_texture_clamp_edges(d->texture);
            }
            free(tex.rgb); free(tex.alpha); free(tex.dxt); free(tpk.blk); free(data);
        }
    }
    printf("nitrous purge: part %08x, %d emitters, texture %s\n", key, d->purge.nemitter, d->texture.id ? "ok" : "missing");
}

/* ticks: simulation ticks of this frame, each one call of the effect while `purging`. wheel: the left front wheel's
 * centre in the body's axes, radius its size. Returns the draws. */
static inline int nos_purge_frame(NosPurgeDraw *d, const RProg *rp, const char *dataroot, uint32_t key,
                                  const unsigned char *geometry, long geometry_len, const N2Scene *car,
                                  const float wheel[3], float radius, const float model[16], const float velocity[3],
                                  int purging, int ticks, const float eye[3], const float V[16], const float P[16],
                                  const float MVP[16], int width) {
    static RenderSprite sprite[NOS_PURGE_LIVE];
    if (key != d->key) nos_purge_load(d, dataroot, key);
    if (!d->purge.nemitter || !d->texture.id) return 0;
    if (d->meshes != car->meshes) {
        static const uint32_t mark[2] = { NOS_PURGE_MARK_LEFT, NOS_PURGE_MARK_RIGHT };
        d->meshes = car->meshes;
        for (int s = 0; s < 2; s++) {
            float m[16];
            d->have[NOS_PURGE_HOOD][s] = n2_car_socket_frame(geometry, geometry_len, car, mark[s], m, 1) > 0;
            if (d->have[NOS_PURGE_HOOD][s]) memcpy(d->nozzle[NOS_PURGE_HOOD][s], m + 12, 3 * sizeof(float));
            d->have[NOS_PURGE_WHEEL][s] = 1;
        }
    }
    for (int s = 0; s < 2; s++) {
        d->nozzle[NOS_PURGE_WHEEL][s][0] = wheel[0] + radius;
        d->nozzle[NOS_PURGE_WHEEL][s][1] = s ? -wheel[1] : wheel[1];
        d->nozzle[NOS_PURGE_WHEEL][s][2] = wheel[2];
    }
    for (int t = 0; t < ticks; t++) {
        if (purging) nos_purge_emit(&d->fx, &d->purge, (const float (*)[2][3])d->nozzle, (const uint8_t (*)[2])d->have,
                                    model, velocity, eye);
        nos_purge_step(&d->fx, &d->purge, 1.0f / PHYS_TICKRATE);
    }
    ShopFxView view = { .pixels = P[0] * 0.5f * (float)(width < 1280 ? width : 1280), .cap = 512 };
    for (int a = 0; a < 3; a++) {
        view.pos[a] = eye[a]; view.right[a] = V[4*a]; view.up[a] = V[4*a+1]; view.forward[a] = -V[4*a+2];
    }
    int n = 0;
    for (int i = 0; i < d->fx.n; i++)
        n += shop_fx_sprite(&d->purge.emitter[d->fx.live[i].emitter].def, &d->fx.live[i].p, &view, &sprite[n]);
    RenderSpriteBatch batch = { d->texture, 0, n, 0 };
    return n ? render_sprites(rp, sprite, &batch, 1, MVP) : 0;
}
#endif

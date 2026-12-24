/* shop_fx.h -- the particles of the shop markers (shop_markers.h), GL-free and without allocation.
 *
 * Follows the retail emitter 0x491e50, update 0x492f90 and drawing 0x48bdf0; docs/parity/SHOP-MARKERS.md.
 * Differences by choice: lives and velocities are floats, where retail keeps 1/1024 s ticks and a 7-bit
 * direction, and one step never covers more than 0.1 s. */
#ifndef OPENUG2_SHOP_FX_H
#define OPENUG2_SHOP_FX_H

#include "render_sprite.h"
#include "shop_markers.h"

enum { SHOP_FX_LIVE = 48 };     /* per emitter: more than rate x life of every shop definition */

typedef struct {
    float p[3], v[3];
    float left;                 /* seconds to live */
    float turn;                 /* start rotation, radians */
    int8_t way;                 /* sign of the rotation curve */
    uint8_t frame;
} ShopParticle;

typedef struct {
    uint32_t rng;
    float wait;                 /* seconds to the next particle */
    int n;                      /* live, oldest first */
    ShopParticle live[SHOP_FX_LIVE];
} ShopEmitter;

typedef struct { ShopEmitter emitter[SHOP_MAX_PLACEMENTS]; } ShopFx;

/* What faces the camera: right, up and forward are unit vectors. */
typedef struct {
    float pos[3], right[3], up[3], forward[3];
    float pixels;               /* pixels per metre at 1 m depth: half the width / tan(half the horizontal angle) */
    float cap;                  /* the default size cap in those pixels */
} ShopFxView;

static inline void shop_fx_reset(ShopFx *fx, uint32_t seed) {
    memset(fx, 0, sizeof *fx);
    for (int i = 0; i < SHOP_MAX_PLACEMENTS; i++) fx->emitter[i].rng = (seed + (uint32_t)i + 1u) * 2654435761u | 1u;
}

/* 0 to 1, xorshift 17/13/5 on the emitter's own state (0x492138 on). */
static inline float shop_fx_random(ShopEmitter *e) {
    uint32_t x = e->rng;
    x ^= x << 17; x ^= x >> 13; x ^= x << 5;
    e->rng = x;
    return (float)(x & 0x7fffffffu) * (1.0f / 2147483648.0f);
}
static inline float shop_fx_cubic(const float *c, int stride, float u) {
    return ((c[0] * u + c[stride]) * u + c[2 * stride]) * u + c[3 * stride];
}
/* base x (1 - vary) up to base */
static inline float shop_fx_vary(ShopEmitter *e, float base, float vary) {
    return base * (1.0f - vary) + shop_fx_random(e) * base * vary;
}
/* row vector x rotation about axis a, the order retail multiplies in */
static inline void shop_fx_turn(float v[3], int a, float angle) {
    const int i = (a + 1) % 3, j = (a + 2) % 3;
    const float c = cosf(angle), s = sinf(angle), x = v[i], y = v[j];
    v[i] = x * c - y * s; v[j] = x * s + y * c;
}
static inline void shop_fx_place(const ShopPlacement *s, const float in[3], float out[3]) {
    for (int a = 0; a < 3; a++) out[a] = in[0] * s->axis[0][a] + in[1] * s->axis[1][a] + in[2] * s->axis[2][a];
}

/* Start values of one particle (0x492210-0x4929e2). */
static inline void shop_fx_emit(ShopEmitter *e, const ShopPlacement *s, const ShopFxDef *f) {
    const float rad = 0.01745329252f;
    float dir[3], box[3], at[3];
    if (f->radial) {
        const float around = (shop_fx_random(e) - 0.5f) * 360.0f * rad;
        float local[3] = { cosf(around), sinf(around), 0 };
        shop_fx_turn(local, 1, (shop_fx_random(e) - 0.5f) * f->cone * rad);
        shop_fx_place(s, local, dir);
    } else {
        memcpy(dir, s->axis[2], sizeof dir);
        for (int a = 0; a < 3; a++) shop_fx_turn(dir, a, (shop_fx_random(e) - 0.5f) * f->cone * rad);
    }
    for (int a = 0; a < 3; a++) box[a] = f->center[a] + (shop_fx_random(e) - 0.5f) * f->extent[a];
    const float frame = shop_fx_random(e) * (f->random_frame ? (float)(f->cols * f->rows) : 1.0f);
    const float life = shop_fx_vary(e, f->life, f->life_var);
    const float speed = shop_fx_vary(e, f->speed, f->speed_var);
    const float turn = (shop_fx_random(e) - 0.5f) * f->turn * rad;
    if (e->n >= SHOP_FX_LIVE) return;
    ShopParticle *p = &e->live[e->n++];
    shop_fx_place(s, box, at);
    for (int a = 0; a < 3; a++) { p->p[a] = s->pos[a] + at[a]; p->v[a] = dir[a] * speed; }
    p->left = life; p->turn = turn; p->frame = (uint8_t)frame;
    p->way = f->random_turn && (e->rng & 1u) ? -1 : 1;
}

static inline int shop_fx_near(const ShopPlacement *s, const float cam[3], float reach) {
    const float x = s->pos[0] - cam[0], y = s->pos[1] - cam[1], z = s->pos[2] - cam[2];
    return x * x + y * y + z * z < reach * reach;
}

/* Moves one particle by dt; 0 when its life is over. */
static inline int shop_fx_move(ShopParticle *p, const ShopFxDef *f, float dt) {
    p->left -= dt;
    if (p->left <= 0) return 0;
    for (int a = 0; a < 3; a++) {
        p->v[a] += (-fabsf(p->v[a]) * p->v[a] * f->drag - (a == 2 ? f->accel : 0)) * dt;
        p->p[a] += p->v[a] * dt;
    }
    return 1;
}

/* One frame. group is the active scenery group's hash (0: none); particles off stops the emitters that are not
 * marked to stay. An emitter that stops leaves its live particles to finish. Returns the live count. */
static inline int shop_fx_step(ShopFx *fx, const ShopMarkers *m, uint32_t group, const float cam[3], float dt, int particles) {
    int live = 0;
    if (!(dt > 0)) dt = 0;
    if (dt > 0.1f) dt = 0.1f;
    for (int i = 0; i < m->nplacement; i++) {
        ShopEmitter *e = &fx->emitter[i];
        const ShopPlacement *s = &m->placement[i];
        const ShopFxDef *f = &m->def[s->def];
        const int on = (!s->group || s->group == group) && shop_fx_near(s, cam, f->reach);
        if (!e->n && !on) continue;
        if (on && dt > 0) {
            float t = dt;
            while (t >= e->wait) {
                t -= e->wait;
                if (particles || f->always) shop_fx_emit(e, s, f);
                const float rate = shop_fx_vary(e, f->rate, f->rate_var);
                e->wait = rate > 0 ? 1.0f / fminf(rate, 240.0f) : 0.1f;
            }
            e->wait -= t;
        }
        int kept = 0;
        for (int k = 0; k < e->n; k++) {
            ShopParticle *p = &e->live[k];
            if (!shop_fx_move(p, f, dt)) continue;
            if (kept != k) e->live[kept] = *p;
            kept++;
        }
        e->n = kept;
        live += kept;
    }
    return live;
}

static inline unsigned char shop_fx_byte(float v) { return (unsigned char)(v <= 0 ? 0 : v >= 255 ? 255 : v); }

/* The quad of one live particle; 0 when it is not drawn. */
static inline int shop_fx_sprite(const ShopFxDef *f, const ShopParticle *p, const ShopFxView *view, RenderSprite *out) {
    static const float shape[3][2] = { { 1, 1 }, { 1, 0.5f }, { 0.5f, 1 } };    /* 0x7f3944 */
    const float u = 1.0f - p->left / f->life;
    float depth = 0, size = shop_fx_cubic(f->size, 1, u);
    for (int a = 0; a < 3; a++) depth += (p->p[a] - view->pos[a]) * view->forward[a];
    if (depth <= 0 || size <= 0) return 0;
    for (int c = 0; c < 4; c++) out->rgba[c] = shop_fx_byte(shop_fx_cubic(&f->rgba[0][c], 4, u));
    if (!f->flat && out->rgba[3] <= 20) return 0;       /* 0x5bb45b: billboards only */
    const float cap = f->max_pixels > 0 ? fminf(f->max_pixels, 512.0f) * view->cap / 512.0f : view->cap;
    if (size * view->pixels > cap * depth) size = cap * depth / view->pixels;
    const float w = 0.5f * size * shape[f->shape][0], h = 0.5f * size * shape[f->shape][1];
    memcpy(out->c, p->p, sizeof out->c);
    if (f->flat) {
        const float angle = p->turn + p->way * shop_fx_cubic(f->spin, 1, u) * (6.283185307f / 65536.0f);
        const float c = cosf(angle), s = sinf(angle);
        out->ax[0] = c * w; out->ax[1] = s * w; out->ax[2] = 0;
        out->ay[0] = -s * h; out->ay[1] = c * h; out->ay[2] = 0;
    } else for (int a = 0; a < 3; a++) {                /* retail's billboards ignore the rotation (0x5c0e10) */
        out->ax[a] = view->right[a] * w; out->ay[a] = view->up[a] * h;
    }
    int frame = p->frame;
    if (f->frame_rate > 0) frame += (int)((f->life - p->left) * f->frame_rate);
    const int col = frame % f->cols, row = frame / f->cols % f->rows;
    out->uv[0] = (float)col / f->cols; out->uv[2] = (float)(col + 1) / f->cols;
    out->uv[1] = (float)row / f->rows; out->uv[3] = (float)(row + 1) / f->rows;
    return 1;
}

/* Quads of every live particle that uses one texture, flat or facing, in retail's order. */
static inline int shop_fx_sprites(const ShopFx *fx, const ShopMarkers *m, int texture, int flat, const ShopFxView *view,
                                  RenderSprite *out, int cap) {
    int n = 0;
    for (int i = 0; i < m->nplacement; i++) {
        const ShopFxDef *f = &m->def[m->placement[i].def];
        if (f->texture != texture || f->flat != flat) continue;
        const ShopEmitter *e = &fx->emitter[i];
        for (int k = 0; k < e->n && n < cap; k++) n += shop_fx_sprite(f, &e->live[k], view, &out[n]);
    }
    return n;
}
#endif

/* nos_purge.h -- the nitrous purge: smoke from nozzles in the hood and behind the front wheels, GL-free.
 *
 * Retail (docs/parity/NITROUS-FX.md, "The purge"): 0x5f5f04-0x5f5ff2 sends effect 13, and with it 14, while the bottle
 * burns without throttle or below 5 mph; 0x635e29-0x636751 picks emitters, colours and nozzles from the attributes of
 * the fitted Nitrous Purge part. All numbers come from the user's GLOBALB. The particles are those of shop_fx.h. */
#ifndef OPENUG2_NOS_PURGE_H
#define OPENUG2_NOS_PURGE_H

#include "shop_fx.h"

enum { NOS_PURGE_HOOD, NOS_PURGE_WHEEL, NOS_PURGE_PLACES };
enum { NOS_PURGE_PART_TYPE = 59, NOS_PURGE_SLOT = 162,  /* parts-table type; installed slot */
       NOS_PURGE_PRESET = 724,                          /* that slot in an 824-byte preset record */
       NOS_PURGE_EMITTERS = 4, NOS_PURGE_LIVE = 1024 };
#define NOS_PURGE_MARK_LEFT  0xe3de69dbu    /* nozzle markers in the hood object (0x6363a3, 0x636493) */
#define NOS_PURGE_MARK_RIGHT 0x601a6cceu

typedef struct {
    uint32_t effect[NOS_PURGE_PLACES];      /* HOODEMITTER, WHEELEMITTER: hash of the CARFX name */
    float hsl[NOS_PURGE_PLACES][3];         /* HOODHUE/SAT/LUM and TIREHUE/SAT/LUM: added to the colour keys */
    uint8_t nozzle[NOS_PURGE_PLACES][2];    /* left, right */
} NosPurgePart;

typedef struct {
    ShopFxDef def;
    float axis[3][3];                       /* +0x40 of the placement record: car axes for the right side */
    float inherit;                          /* +0x54: share of the car's velocity */
    uint8_t place;
    char texture[32];
} NosPurgeEmitter;

typedef struct {
    NosPurgePart part;
    int plain;                              /* another car effect: stored colours, no mirrored side */
    int nemitter;
    NosPurgeEmitter emitter[NOS_PURGE_EMITTERS];
} NosPurge;

typedef struct {
    uint32_t rng;
    int n;
    struct { ShopParticle p; uint8_t emitter; } live[NOS_PURGE_LIVE];
} NosPurgeFx;

static inline uint32_t nos_purge_hash(const char *s) {
    uint32_t h = 0xffffffffu;
    while (*s) h = h * 33u + (uint8_t)*s++;
    return h;
}

/* First chunk with this tag in [p, end), containers included; 0 when there is none. */
static inline int nos_purge_chunk(const unsigned char *d, long p, long end, uint32_t tag, long *at, long *size) {
    while (p + 8 <= end) {
        uint32_t t = shop_u32(d + p), n = shop_u32(d + p + 4);
        if ((long)n > end - p - 8) return 0;
        if (t == tag) { *at = p + 8; *size = (long)n; return 1; }
        if (t & 0x80000000u && nos_purge_chunk(d, p + 8, p + 8 + (long)n, tag, at, size)) return 1;
        p += 8 + (long)n;
    }
    return 0;
}

/* The attributes of the part with this key, from the parts database 0x80034602. */
static inline int nos_purge_part_read(const unsigned char *d, long len, uint32_t key, NosPurgePart *out) {
    static const char *const effect[] = { "HOODEMITTER", "WHEELEMITTER" };
    static const char *const nozzle[][2] = { { "HOODLEFT", "HOODRIGHT" }, { "WHEELLEFT", "WHEELRIGHT" } };
    static const char *const hsl[][3] = { { "HOODHUE", "HOODSAT", "HOODLUM" }, { "TIREHUE", "TIRESAT", "TIRELUM" } };
    long db, dbn, parts, np, lists, nl, attrs, na;
    memset(out, 0, sizeof *out);
    if (!key || !nos_purge_chunk(d, 0, len, 0x80034602u, &db, &dbn) ||
        !nos_purge_chunk(d, db, db + dbn, 0x34604u, &parts, &np) ||
        !nos_purge_chunk(d, db, db + dbn, 0x3460cu, &lists, &nl) ||
        !nos_purge_chunk(d, db, db + dbn, 0x34605u, &attrs, &na)) return 0;
    for (long i = 0; i + 14 <= np; i += 14) {
        const unsigned char *r = d + parts + i;
        if (shop_u32(r) != key || r[4] != NOS_PURGE_PART_TYPE) continue;
        long list = 2L * (r[10] | r[11] << 8);
        if (list + 2 > nl) return 0;
        int count = d[lists + list] | d[lists + list + 1] << 8;
        for (int j = 1; j <= count && list + 2 * j + 2 <= nl; j++) {
            const unsigned char *q = d + lists + list + 2 * j;
            long a = 8L * (q[0] | q[1] << 8);
            if (a + 8 > na) return 0;
            uint32_t name = shop_u32(d + attrs + a), value = shop_u32(d + attrs + a + 4);
            for (int p = 0; p < NOS_PURGE_PLACES; p++) {
                if (name == nos_purge_hash(effect[p])) out->effect[p] = value;
                for (int s = 0; s < 2; s++) if (name == nos_purge_hash(nozzle[p][s])) out->nozzle[p][s] = value != 0;
                for (int c = 0; c < 3; c++)
                    if (name == nos_purge_hash(hsl[p][c]) && !shop_floats(d + attrs + a + 4, &out->hsl[p][c], 1)) return 0;
            }
        }
        return out->effect[0] || out->effect[1];
    }
    return 0;
}

/* 0x488270 and 0x4883f0; all values 0 to 1. */
static inline void nos_purge_to_hsl(const float c[3], float h[3]) {
    float hi = fmaxf(c[0], fmaxf(c[1], c[2])), lo = fminf(c[0], fminf(c[1], c[2])), d = hi - lo, sum = hi + lo;
    h[0] = h[1] = 0; h[2] = sum * 0.5f;
    if (d <= 0) return;
    h[1] = d / (h[2] < 0.5f ? sum : 2 - sum);
    h[0] = (hi == c[0] ? (c[1] - c[2]) / d : hi == c[1] ? 2 + (c[2] - c[0]) / d : 4 + (c[0] - c[1]) / d) / 6;
}
static inline void nos_purge_to_rgb(const float h[3], float c[3]) {
    const float top = h[2] < 0.5f ? h[2] * (1 + h[1]) : h[2] + h[1] - h[2] * h[1], low = 2 * h[2] - top;
    for (int i = 0; i < 3; i++) {
        float t = h[0] + (1 - i) / 3.0f;
        t -= floorf(t);
        c[i] = 6 * t < 1 ? low + (top - low) * 6 * t : 2 * t < 1 ? top : 3 * t < 2 ? low + (top - low) * (2 / 3.0f - t) * 6 : low;
    }
}

/* 0x48b920: shifts the four colour keys and lays new cubics through them. Alpha stays. */
static inline void nos_purge_recolour(ShopFxDef *f, const float shift[3]) {
    for (int k = 0; k < 4; k++) {
        float c[3], h[3];
        for (int i = 0; i < 3; i++) c[i] = f->key_rgba[k][i] / 255;
        nos_purge_to_hsl(c, h);
        h[0] += fminf(fmaxf(shift[0], -1), 1);
        h[1] = fminf(fmaxf(h[1] + fminf(fmaxf(shift[1], -1), 1), 0), 1);
        h[2] = fminf(fmaxf(h[2] + shift[2], 0), 1);
        nos_purge_to_rgb(h, c);
        for (int i = 0; i < 3; i++) f->key_rgba[k][i] = c[i] * 255;
    }
    for (int i = 0; i < 4; i++) for (int j = i + 1; j < 4; j++) if (f->key_time[i] == f->key_time[j]) return;
    for (int c = 0; c < 4; c++) {               /* Lagrange form, expanded */
        double sum[4] = {0};
        for (int k = 0; k < 4; k++) {
            double poly[4] = {0, 0, 0, 1}, scale = f->key_rgba[k][c];
            for (int j = 0; j < 4; j++) if (j != k) {
                const double t = f->key_time[j] / 3.0;
                for (int p = 0; p < 4; p++) poly[p] = (p < 3 ? poly[p + 1] : 0) - t * poly[p];
                scale /= f->key_time[k] / 3.0 - t;
            }
            for (int p = 0; p < 4; p++) sum[p] += poly[p] * scale;
        }
        for (int p = 0; p < 4; p++) f->rgba[p][c] = (float)sum[p];
    }
}

/* The emitters of g->part.effect. d is a whole GLOBALB. */
static inline int nos_purge_emitters(NosPurge *g, const unsigned char *d, long len) {
    long at, size, ndef = 0, nplace = 0;
    const unsigned char *def = NULL, *place = NULL;
    if (nos_purge_chunk(d, 0, len, 0x35021u, &at, &size)) def = shop_records(d, at, at + size, 4, SHOP_DEF_BYTES, &ndef);
    if (nos_purge_chunk(d, 0, len, 0x35020u, &at, &size)) place = shop_records(d, at, at + size, 6, SHOP_PLACEMENT_BYTES, &nplace);
    if (!def || !place) return 0;
    for (long i = 0; i < nplace; i++, place += SHOP_PLACEMENT_BYTES) {
        const unsigned char *r = def;
        long k = 0;
        while (k < ndef && shop_u32(r + 0x08) != shop_u32(place + 0x0c)) k++, r += SHOP_DEF_BYTES;
        if (k == ndef) continue;
        for (int p = 0; p < NOS_PURGE_PLACES && g->nemitter < NOS_PURGE_EMITTERS; p++) {
            NosPurgeEmitter *e = &g->emitter[g->nemitter];
            int ok = 1;
            if (!g->part.effect[p] || shop_u32(r + 0x10) != g->part.effect[p]) continue;
            if (!shop_fx_def_fields(r, &e->def) || !shop_floats(r + 0x54, &e->inherit, 1)) continue;
            for (int a = 0; a < 3; a++) ok &= shop_floats(place + 0x40 + 16 * a, e->axis[a], 3);
            if (!ok) continue;
            if (!g->plain) nos_purge_recolour(&e->def, g->part.hsl[p]);
            e->inherit = fminf(fmaxf(e->inherit, 0), 1);
            e->place = (uint8_t)p;
            shop_text(r + 0x1c0, 0x30, e->texture, sizeof e->texture);
            g->nemitter++;
        }
    }
    return g->nemitter;
}
/* 0: this key is no purge part or its emitters are missing. */
static inline int nos_purge_read(NosPurge *g, const unsigned char *d, long len, uint32_t key) {
    memset(g, 0, sizeof *g);
    return nos_purge_part_read(d, len, key, &g->part) ? nos_purge_emitters(g, d, len) : 0;
}
/* Another effect of the car by its CARFX name, with positions in place 0. */
static inline int nos_purge_read_effect(NosPurge *g, const unsigned char *d, long len, const char *name) {
    memset(g, 0, sizeof *g);
    g->plain = 1; g->part.effect[0] = nos_purge_hash(name); g->part.nozzle[0][0] = g->part.nozzle[0][1] = 1;
    return nos_purge_emitters(g, d, len);
}

/* One call of the effect: retail hands each emitter `seconds` of emitter time, one for the purge, so `rate` times that is
 * the number of particles per call (0x615de0, 0x491fa1). nozzle: positions in the car's axes [place][left, right]; have: which exist.
 * car: column-major model matrix of the body; velocity in m/s. */
static inline void nos_purge_placement(ShopPlacement *at,const NosPurge *g,const NosPurgeEmitter *e,
                                        const float (*nozzle)[2][3],int side,const float car[16]) {
    memset(at,0,sizeof *at);
    for(int a=0;a<3;a++) {
        at->pos[a]=car[12+a];
        for(int k=0;k<3;k++) {
            at->pos[a]+=nozzle[e->place][side][k]*car[4*k+a];
            /* Wheel left and hood right mirror the car's y column. */
            float sign=!g->plain && k==1 && side==(e->place==NOS_PURGE_HOOD)?-1.0f:1.0f;
            for(int row=0;row<3;row++)at->axis[row][a]+=sign*e->axis[row][k]*car[4*k+a];
        }
    }
}
static inline void nos_purge_emit(NosPurgeFx *fx, const NosPurge *g, const float (*nozzle)[2][3],
                                  const uint8_t (*have)[2], const float car[16], const float velocity[3],
                                  const float cam[3], float seconds) {
    ShopEmitter one = { .rng = fx->rng ? fx->rng : 2654435761u };
    for (int i = 0; i < g->nemitter; i++) for (int side = 0; side < 2; side++) {
        const NosPurgeEmitter *e = &g->emitter[i];
        if (!g->part.nozzle[e->place][side] || !have[e->place][side]) continue;
        ShopPlacement at;nos_purge_placement(&at,g,e,nozzle,side,car);
        if (!shop_fx_near(&at, cam, e->def.reach)) continue;
        float left = seconds, wait = 0;
        while (left >= wait) {
            left -= wait;
            one.n = 0;
            shop_fx_emit(&one, &at, &e->def);
            if (fx->n < NOS_PURGE_LIVE) {
                for (int a = 0; a < 3; a++) one.live[0].v[a] += velocity[a] * e->inherit;
                fx->live[fx->n].p = one.live[0];
                fx->live[fx->n++].emitter = (uint8_t)i;
            }
            const float rate = shop_fx_vary(&one, e->def.rate, e->def.rate_var);
            wait = rate > 0 ? 1.0f / fminf(rate, 240.0f) : 0.1f;
        }
    }
    fx->rng = one.rng;
}

static inline int nos_purge_step(NosPurgeFx *fx, const NosPurge *g, float dt) {
    int kept = 0;
    for (int i = 0; i < fx->n; i++)
        if (fx->live[i].emitter < g->nemitter && shop_fx_move(&fx->live[i].p, &g->emitter[fx->live[i].emitter].def, dt))
            fx->live[kept++] = fx->live[i];
    return fx->n = kept;
}
/* One simulation tick for a continuously burning rival. Each rival owns its
 * effect and waits. The 60 Hz emitter clock follows the selected effect rate. */
static inline void nos_rival_step(NosPurgeFx *fx,const NosPurge *g,float wait[NOS_PURGE_EMITTERS][2],
                                 const float (*nozzle)[2][3],const uint8_t (*have)[2],const float car[16],
                                 const float velocity[3],const float cam[3],int active,float dt) {
    if(!fx || !g || !wait || !(dt>0) || !isfinite(dt))return;
    dt=fminf(dt,.1f);nos_purge_step(fx,g,dt);
    if(!active){memset(wait,0,sizeof(float)*NOS_PURGE_EMITTERS*2);return;}
    ShopEmitter one={.rng=fx->rng?fx->rng:2654435761u};
    int count=g->nemitter<NOS_PURGE_EMITTERS?g->nemitter:NOS_PURGE_EMITTERS;
    for(int i=0;i<count;i++)for(int side=0;side<2;side++) {
        const NosPurgeEmitter *e=&g->emitter[i];
        if(e->place>=NOS_PURGE_PLACES || !g->part.nozzle[e->place][side] || !have[e->place][side])continue;
        ShopPlacement at;nos_purge_placement(&at,g,e,nozzle,side,car);
        if(!shop_fx_near(&at,cam,e->def.reach))continue;
        float *w=&wait[i][side];if(isnan(*w) || *w<0)*w=0;
        *w-=dt*60;
        /* Bound a very high rate on one tip so the other tips can emit. */
        int budget=NOS_PURGE_LIVE/(count*2);
        while(*w<=0 && fx->n<NOS_PURGE_LIVE && budget-->0) {
            one.n=0;shop_fx_emit(&one,&at,&e->def);
            for(int a=0;a<3;a++)one.live[0].v[a]+=velocity[a]*e->inherit;
            fx->live[fx->n].p=one.live[0];fx->live[fx->n++].emitter=(uint8_t)i;
            float rate=shop_fx_vary(&one,e->def.rate,e->def.rate_var);
            *w+=rate>0?1/fminf(rate,240):.1f;
        }
        if(*w<0)*w=0;
    }
    fx->rng=one.rng;
}
/* Simulation calls owed by one frame, independent of how many views draw it. */
static inline void nos_purge_update(NosPurgeFx *fx, const NosPurge *g,
                                    const float nozzle[NOS_PURGE_PLACES][2][3],
                                    const uint8_t have[NOS_PURGE_PLACES][2], const float car[16],
                                    const float velocity[3], const float eye[3], int purging, int ticks, float dt) {
    for (int t = 0; t < ticks; t++) {
        if (purging) nos_purge_emit(fx, g, nozzle, have, car, velocity, eye, 1);
        nos_purge_step(fx, g, dt);
    }
}
#endif

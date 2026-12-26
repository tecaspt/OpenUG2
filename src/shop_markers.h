/* shop_markers.h -- free-roam shop markers: where their particle effects stand and how each one is defined.
 *
 * Header-only and GL-free. Name matching and the chunk walk started from upstream OpenUG2 93a1aa2a (src/shop.h);
 * records are read at their fixed layout here, linked by hash, and keep their matrix and scenery group.
 *
 * Placements: chunk 0x35020 of the STREAM bundle, 0xd0-byte records. Definitions: chunk 0x35021 of the region
 * bundle, 0x220-byte records. Both start with a 16-byte header at the next 16-byte file offset: version at +8
 * (6 and 4, 0x491db7 / 0x491d7b), count at +12. Layout and exe addresses: docs/parity/SHOP-MARKERS.md. */
#ifndef OPENUG2_SHOP_MARKERS_H
#define OPENUG2_SHOP_MARKERS_H

#include <math.h>
#include <stdint.h>
#include <string.h>

enum { SHOP_BODY, SHOP_SPECIALTIES, SHOP_GRAPHICS, SHOP_PERFORMANCE, SHOP_CARLOT, SHOP_GARAGE, SHOP_KINDS };
enum { SHOP_FX_ICON, SHOP_FX_RING, SHOP_FX_SMOKEA, SHOP_FX_SMOKEB, SHOP_FX_PARTS };
enum { SHOP_MAX_PLACEMENTS = 160, SHOP_MAX_DEFS = 64, SHOP_MAX_TEXTURES = 24,
       SHOP_PLACEMENT_BYTES = 0xd0, SHOP_DEF_BYTES = 0x220 };

/* One effect definition. Angles in degrees, distances in metres, times in seconds. */
typedef struct {
    uint32_t hash;              /* +0x08 */
    uint8_t kind, part;         /* from its name, +0x180 */
    uint8_t texture;            /* index into ShopMarkers.texture, name at +0x1c0 */
    uint8_t radial;             /* +0x18: outward along the ground instead of along the placement's z axis */
    uint8_t cols, rows;         /* +0x19, +0x1a: atlas grid, stored as powers of two */
    uint8_t random_frame;       /* +0x1c: start on a random atlas frame, else on frame 0 */
    uint8_t random_turn;        /* +0x1d: the rotation curve turns either way */
    uint8_t shape;              /* +0x1f: 0 square, 1 half height, 2 half width */
    uint8_t flat;               /* +0x20: 0 faces the camera, 1 lies in world XY */
    uint8_t always;             /* +0x21: emits with the particle option off too */
    float frame_rate;           /* +0x1b: atlas frames a second, 0 keeps the start frame */
    float rate, rate_var;       /* +0x34: particles a second; +0x38, +0x40, +0x48: part of the value that varies */
    float life, life_var;       /* +0x3c */
    float speed, speed_var;     /* +0x44 */
    float turn;                 /* +0x4c: range of the start rotation */
    float cone;                 /* +0x50: range of the start direction */
    float center[3], extent[3]; /* +0x60, +0x70: start box in the placement's axes */
    float reach;                /* +0x80: emits while a camera is nearer than this */
    float accel, drag;          /* +0x84: downwards; +0x88: against each velocity component, by its square */
    float max_pixels;           /* +0x8c: 0 means the default cap */
    float key_time[4];          /* +0x90: in thirds of the life */
    float key_rgba[4][4];       /* +0xa0: 0..255 */
    float key_size[4];          /* +0xe0 */
    float rgba[4][4];           /* +0x100: cubic coefficients, highest power first; [power][channel] */
    float size[4], spin[4];     /* +0x140: cubics for the width and for the added rotation (65536 a turn) */
} ShopFxDef;

typedef struct {
    uint32_t group;             /* +0x2c: hash of the scenery group that must be active, 0 = always */
    int def;                    /* index into ShopMarkers.def, linked by +0x0c */
    float axis[3][3], pos[3];   /* +0x40: rows x, y, z and the position */
} ShopPlacement;

typedef struct {
    int nplacement, ndef, ntexture;
    ShopPlacement placement[SHOP_MAX_PLACEMENTS];
    ShopFxDef def[SHOP_MAX_DEFS];
    char texture[SHOP_MAX_TEXTURES][32];
} ShopMarkers;

/* Kind and part of an XEE_Event_<TOKEN>_<IconA|RingA|SmokeA|SmokeB>_NN name; -1 otherwise. */
static inline int shop_effect_of(const char *name, int *part) {
    static const char prefix[] = "XEE_Event_";
    static const char *const tokens[SHOP_KINDS] = { "BODYSHOP", "SPECIALTIES", "GRAPHICS", "PERFORMANCE", "CARLOT", "GARAGE" };
    static const char *const parts[SHOP_FX_PARTS] = { "IconA", "RingA", "SmokeA", "SmokeB" };
    if (!name || strncmp(name, prefix, sizeof prefix - 1)) return -1;
    const char *rest = name + sizeof prefix - 1;
    for (int k = 0; k < SHOP_KINDS; k++) {
        size_t t = strlen(tokens[k]);
        if (strncmp(rest, tokens[k], t) || rest[t] != '_') continue;
        for (int p = 0; p < SHOP_FX_PARTS; p++) {
            size_t pl = strlen(parts[p]);
            if (!strncmp(rest + t + 1, parts[p], pl) && rest[t + 1 + pl] == '_') { if (part) *part = p; return k; }
        }
    }
    return -1;
}

static inline uint32_t shop_u32(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static inline float shop_f32(const unsigned char *p) { uint32_t u = shop_u32(p); float f; memcpy(&f, &u, 4); return f; }
/* n floats; 0 when one is not a number or beyond any size these effects can use. */
static inline int shop_floats(const unsigned char *p, float *out, int n) {
    int ok = 1;
    for (int i = 0; i < n; i++) { out[i] = shop_f32(p + 4 * i); ok &= isfinite(out[i]) && fabsf(out[i]) < 1e7f; }
    return ok;
}
static inline void shop_text(const unsigned char *p, int n, char *out, int cap) {
    int k = 0;
    for (; k < n && k < cap - 1 && p[k]; k++) out[k] = (char)p[k];
    out[k] = 0;
}

/* Reads the numbers of any definition record; 0 when one is out of range. */
static inline int shop_fx_def_fields(const unsigned char *r, ShopFxDef *f) {
    int ok = 1;
    memset(f, 0, sizeof *f);
    f->hash = shop_u32(r + 0x08);
    if (r[0x18] > 1 || r[0x19] > 4 || r[0x1a] > 4 || r[0x1f] > 2 || r[0x20] > 1) return 0;
    f->radial = r[0x18]; f->cols = (uint8_t)(1u << r[0x19]); f->rows = (uint8_t)(1u << r[0x1a]);
    f->frame_rate = r[0x1b]; f->random_frame = r[0x1c]; f->random_turn = r[0x1d];
    f->shape = r[0x1f]; f->flat = r[0x20]; f->always = r[0x21];
    ok &= shop_floats(r + 0x34, &f->rate, 1) & shop_floats(r + 0x38, &f->rate_var, 1);
    ok &= shop_floats(r + 0x3c, &f->life, 1) & shop_floats(r + 0x40, &f->life_var, 1);
    ok &= shop_floats(r + 0x44, &f->speed, 1) & shop_floats(r + 0x48, &f->speed_var, 1);
    ok &= shop_floats(r + 0x4c, &f->turn, 1) & shop_floats(r + 0x50, &f->cone, 1);
    ok &= shop_floats(r + 0x60, f->center, 3) & shop_floats(r + 0x70, f->extent, 3);
    ok &= shop_floats(r + 0x80, &f->reach, 1) & shop_floats(r + 0x84, &f->accel, 1);
    ok &= shop_floats(r + 0x88, &f->drag, 1) & shop_floats(r + 0x8c, &f->max_pixels, 1);
    ok &= shop_floats(r + 0x90, f->key_time, 4) & shop_floats(r + 0xe0, f->key_size, 4);
    for (int k = 0; k < 4; k++) {
        ok &= shop_floats(r + 0xa0 + 16 * k, f->key_rgba[k], 4) & shop_floats(r + 0x100 + 16 * k, f->rgba[k], 4);
        ok &= shop_floats(r + 0x140 + 16 * k, &f->size[k], 1) & shop_floats(r + 0x144 + 16 * k, &f->spin[k], 1);
    }
    if (!ok || !(f->rate > 0 && f->rate <= 240) || !(f->life > 0 && f->life <= 60) || !(f->reach > 0) || f->drag < 0 ||
        f->rate_var < 0 || f->rate_var > 1 || f->life_var < 0 || f->life_var > 1 || f->speed_var < 0 || f->speed_var > 1)
        return 0;
    return 1;
}

/* Reads one definition record; 0 when it is not a shop part or a value is out of range. */
static inline int shop_fx_def_read_kind(const unsigned char *r, ShopMarkers *m, ShopFxDef *f, int kind, int part) {
    char texture[32];
    if (kind < 0 || !shop_fx_def_fields(r, f)) return 0;
    f->kind = (uint8_t)kind; f->part = (uint8_t)part;
    shop_text(r + 0x1c0, 0x30, texture, sizeof texture);
    int t = 0;
    while (t < m->ntexture && strcmp(m->texture[t], texture)) t++;
    if (t == m->ntexture) {
        if (!texture[0] || t == SHOP_MAX_TEXTURES) return 0;
        memcpy(m->texture[m->ntexture++], texture, sizeof texture);
    }
    f->texture = (uint8_t)t;
    return 1;
}

static inline int shop_fx_def_read(const unsigned char *r, ShopMarkers *m, ShopFxDef *f) {
    char name[64]; int part = 0;
    shop_text(r + 0x180, 0x40, name, sizeof name);
    int kind = shop_effect_of(name, &part);
    return shop_fx_def_read_kind(r, m, f, kind, part);
}

/* The records of a chunk whose payload is [b, e) in the file, or NULL when the header does not fit it. */
static inline const unsigned char *shop_records(const unsigned char *d, long b, long e, uint32_t version, long bytes, long *count) {
    long h = (b + 15) & ~15L;
    if (h + 16 > e || shop_u32(d + h + 8) != version) return NULL;
    *count = (long)shop_u32(d + h + 12);
    return *count <= (e - h - 16) / bytes ? d + h + 16 : NULL;
}

/* Walks [p, end) of a bundle. d is the start of the FILE: the record headers are aligned to it.
 * Definitions must be read before the placements that use them. */
static inline void shop_markers_walk(ShopMarkers *m, const unsigned char *d, long p, long end, int defs) {
    while (p + 8 <= end) {
        uint32_t tag = shop_u32(d + p), size = shop_u32(d + p + 4);
        long b = p + 8;
        if ((long)size > end - b) return;
        long e = b + (long)size, n = 0;
        const unsigned char *r;
        if (tag & 0x80000000u) shop_markers_walk(m, d, b, e, defs);
        else if (defs == 1 && tag == 0x35021u && (r = shop_records(d, b, e, 4, SHOP_DEF_BYTES, &n))) {
            for (long i = 0; i < n && m->ndef < SHOP_MAX_DEFS; i++)
                m->ndef += shop_fx_def_read(r + i * SHOP_DEF_BYTES, m, &m->def[m->ndef]);
        } else if (defs != 1 && tag == 0x35020u && (r = shop_records(d, b, e, 6, SHOP_PLACEMENT_BYTES, &n))) {
            for (long i = 0; i < n && m->nplacement < SHOP_MAX_PLACEMENTS; i++, r += SHOP_PLACEMENT_BYTES) {
                ShopPlacement *s = &m->placement[m->nplacement];
                uint32_t link = shop_u32(r + 0x0c);
                int k = 0, ok = 1;
                while (k < m->ndef && m->def[k].hash != link) k++;
                /* +0x10 on, +0x14 no time limit: every shop placement is stored like that */
                if (k == m->ndef || shop_u32(r + 0x10) != (defs == 2 ? 3u : 1u) || shop_u32(r + 0x14) != 0) continue;
                for (int a = 0; a < 3; a++) ok &= shop_floats(r + 0x40 + 16 * a, s->axis[a], 3);
                ok &= shop_floats(r + 0x70, s->pos, 3);
                if (!ok) continue;
                s->group = shop_u32(r + 0x2c); s->def = k;
                m->nplacement++;
            }
        }
        p = e;
    }
}

/* region: L4R?.BUN; stream: STREAML4R?.BUN. Both are whole files. Returns the number of placements. */
static inline int shop_markers_read(ShopMarkers *m, const unsigned char *region, long region_len,
                                    const unsigned char *stream, long stream_len) {
    memset(m, 0, sizeof *m);
    if (region) shop_markers_walk(m, region, 0, region_len, 1);
    if (stream && m->ndef) shop_markers_walk(m, stream, 0, stream_len, 0);
    return m->nplacement;
}
#endif

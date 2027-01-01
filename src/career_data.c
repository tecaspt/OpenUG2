#include "data_path.h"
/* career_data.c -- retail career database reader (M6-S1). See career_data.h. Clean room: data files only. */
#include "career_data.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "race.h"
#pragma GCC diagnostic pop
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CD_ID_CAREER   0x80034A10u
#define CD_ID_RACES    0x00034A11u
#define CD_ID_STAGES   0x00034A18u
#define CD_ID_STRINGS  0x00034A1Du
#define CD_ID_SHOPS    0x00034A12u
#define CD_ID_UNLOCKS  0x00034A1Fu
#define CD_ID_SMS      0x00034A17u
#define CD_ID_PERF     0x00034A15u
#define CD_ID_BRANDS   0x00034A14u
#define CD_ID_ULK      0x00034A1Cu
#define CD_ID_PARTSDB  0x80034602u
#define CD_ID_PRESETS  0x00030220u   /* scripted race cars (see parse_presets) */
#define CD_ID_ZONES    0x0003414Au
#define CD_ID_MARKERS  0x00034146u
#define CD_MAX_FILE    (256u * 1024u * 1024u)

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static float rdf(const uint8_t *p) { uint32_t u = rd32(p); float f; memcpy(&f, &u, 4); return f; }

static int cd_fail(CareerData *cd, const char *msg) {
    snprintf(cd->error, sizeof cd->error, "%s", msg);
    return 0;
}

/* Finds the first chunk with `id` in [buf+off, buf+end); sets the data offset and size. Sizes are checked against `end`. */
static int find_chunk(const uint8_t *buf, size_t off, size_t end, uint32_t id, size_t *data, size_t *size) {
    while (off <= end && end - off >= 8) {
        uint32_t cid = rd32(buf + off), sz = rd32(buf + off + 4);
        if ((size_t)sz > end - off - 8) return 0;
        if (cid == id) { *data = off + 8; *size = sz; return 1; }
        off += 8 + (size_t)sz;
    }
    return 0;
}

/* String at blob offset `o`; copies into out (truncating). Returns 0 if out of range / unterminated. */
static int blob_str(const uint8_t *blob, size_t blen, unsigned o, char *out, size_t cap) {
    size_t i = 0;
    out[0] = 0;
    if (o >= blen) return 0;
    for (; o + i < blen; i++) {
        uint8_t c = blob[o + i];
        if (!c) { out[i < cap - 1 ? i : cap - 1] = 0; return 1; }
        if (i < cap - 1) out[i] = (char)c;
    }
    out[i < cap - 1 ? i : cap - 1] = 0;
    return 0;
}

/* type (+0x0F) -> N2_RACE_*. [data] agrees with the 0x34201 event-catalog flag word of each race's first heat for
 * 224/224 races: 0 = 0x71/0x2010 (circuit), 1 = 0x34 (sprint), 2 = 0x800 (Street X), 4 = 0x02 (drag), 5 = 0x08
 * (drift); 3 = the two scripted DDAY intro races (catalog flag 0x10) -> UNKNOWN. */
static int kind_from_type(unsigned t) {
    switch (t) {
    case 0: return N2_RACE_CIRCUIT;
    case 1: return N2_RACE_SPRINT;
    case 2: return N2_RACE_STREETX;
    case 4: return N2_RACE_DRAG;
    case 5: return N2_RACE_DRIFT;
    default: return N2_RACE_UNKNOWN;
    }
}

/* Fixed-size NUL-padded string field: copies up to the first NUL (or `n` bytes), truncating to cap-1. */
static void fixed_str(const uint8_t *p, size_t n, char *out, size_t cap) {
    size_t i;
    for (i = 0; i < n && i < cap - 1 && p[i]; i++) out[i] = (char)p[i];
    out[i] = 0;
}

/* 0x34A12: 160-byte shop records. Missing or malformed table -> nshop 0. */
static void parse_shops(CareerData *cd, const uint8_t *buf, size_t co, size_t cs) {
    size_t o, sz;
    unsigned i, n;
    cd->nshop = 0;
    if (!find_chunk(buf, co, co + cs, CD_ID_SHOPS, &o, &sz) || sz % CD_SHOP_BYTES) return;
    n = (unsigned)(sz / CD_SHOP_BYTES);
    if (n > CD_MAX_SHOPS) n = CD_MAX_SHOPS;
    for (i = 0; i < n; i++) {
        const uint8_t *r = buf + o + (size_t)i * CD_SHOP_BYTES;
        CdShop *d = &cd->shop[i];
        memset(d, 0, sizeof *d);
        fixed_str(r, 0x20, d->name, sizeof d->name);
        fixed_str(r + 0x20, 0x18, d->movie, sizeof d->movie);
        d->hash = rd32(r + 0x38); d->zone_hash = rd32(r + 0x3C);
        fixed_str(r + 0x40, 0x10, d->platform, sizeof d->platform);
        d->type = r[0x50]; d->hidden = r[0x51]; d->known = r[0x9C]; d->open_stage = r[0x9D]; d->known_arg = rd32(r + 0x74);
    }
    cd->nshop = (int)n;
}

/* 0x34A1F: {u32 car hash, u32 race A, u32 race B}. Missing or malformed table -> nunlock 0. */
static void parse_unlocks(CareerData *cd, const uint8_t *buf, size_t co, size_t cs) {
    size_t o, sz;
    unsigned i, n;
    cd->nunlock = 0;
    if (!find_chunk(buf, co, co + cs, CD_ID_UNLOCKS, &o, &sz) || sz % CD_UNLOCK_BYTES) return;
    n = (unsigned)(sz / CD_UNLOCK_BYTES);
    if (n > CD_MAX_UNLOCKS) n = CD_MAX_UNLOCKS;
    for (i = 0; i < n; i++) {
        const uint8_t *r = buf + o + (size_t)i * CD_UNLOCK_BYTES;
        cd->unlock[i].car_hash = rd32(r);
        cd->unlock[i].race[0] = rd32(r + 4);
        cd->unlock[i].race[1] = rd32(r + 8);
    }
    cd->nunlock = (int)n;
}

/* 0x34A17: the career message table, 20-byte records (retail: 167). Missing or malformed table -> nsms 0, never an
 * error, like the shop and unlock tables. A record whose name offset is out of range keeps its raw bytes and other
 * fields with an empty name, so the array index stays equal to the record index in the table. docs/parity/SMS-TABLE.md
 * holds the evidence for every field name. */
static void parse_sms(CareerData *cd, const uint8_t *buf, size_t co, size_t cs, size_t bo, size_t bs) {
    size_t o, sz;
    unsigned i, n;
    cd->nsms = 0;
    if (!find_chunk(buf, co, co + cs, CD_ID_SMS, &o, &sz) || sz % CD_SMS_BYTES) return;
    n = (unsigned)(sz / CD_SMS_BYTES);
    if (n > CD_MAX_SMS) n = CD_MAX_SMS;
    for (i = 0; i < n; i++) {
        const uint8_t *r = buf + o + (size_t)i * CD_SMS_BYTES;
        CdSms *d = &cd->sms[i];
        memset(d, 0, sizeof *d);
        memcpy(d->raw, r, CD_SMS_BYTES);
        blob_str(buf + bo, bs, rd16(r), d->name, sizeof d->name);   /* empty on a bad offset, on purpose */
        d->name_hash = cd_hash(d->name);
        d->trigger = r[0x02]; d->cls = r[0x03]; d->flag = r[0x04]; d->kind = r[0x05];
        d->arg = rd32(r + 0x08);
        d->weight = rd16(r + 0x0C);
        d->sender = rd32(r + 0x10);
    }
    cd->nsms = (int)n;
}


/* 0x34A1A: tuning range descriptors (see CdTuneDesc). */
static void parse_tune_desc(CareerData *cd, const uint8_t *buf, size_t co, size_t cs) {
    size_t o, sz;
    cd->ntune_desc = 0;
    if (!find_chunk(buf, co, co + cs, 0x34A1Au, &o, &sz) || sz % CD_TUNE_DESC_BYTES ||
        sz / CD_TUNE_DESC_BYTES > CD_MAX_TUNE_DESC) return;
    for (size_t i = 0; i < sz / CD_TUNE_DESC_BYTES; i++) {
        const uint8_t *r = buf + o + i * CD_TUNE_DESC_BYTES;
        CdTuneDesc *d = &cd->tune_desc[cd->ntune_desc];
        uint32_t display_lo = rd32(r + 16), display_hi = rd32(r + 20);
        int defaults = display_lo == 0xc2c7fae1u && display_hi == 0xc2c7fae1u;
        float dlo, dhi; memcpy(&dlo, &display_lo, 4); memcpy(&dhi, &display_hi, 4);
        cd->tune_default_display[cd->ntune_desc] = defaults;
        cd->tune_display_low[cd->ntune_desc] = dlo;
        cd->tune_display_high[cd->ntune_desc] = dhi;
        cd->tune_ascending_display[cd->ntune_desc++] = defaults ||
            (display_lo != 0xc2c7fae1u && display_hi != 0xc2c7fae1u &&
             isfinite(dlo) && isfinite(dhi) && dhi > dlo);
        uint32_t fa, fb;
        d->part = (uint32_t)r[0] | (uint32_t)r[1] << 8 | (uint32_t)r[2] << 16 | (uint32_t)r[3] << 24;
        d->grade = (int8_t)r[4]; d->id = r[5]; d->rule = r[6];
        fa = (uint32_t)r[8] | (uint32_t)r[9] << 8 | (uint32_t)r[10] << 16 | (uint32_t)r[11] << 24;
        fb = (uint32_t)r[12] | (uint32_t)r[13] << 8 | (uint32_t)r[14] << 16 | (uint32_t)r[15] << 24;
        memcpy(&d->a, &fa, 4); memcpy(&d->b, &fb, 4);
    }
}

const CdTuneDesc *cd_tune_desc(const CareerData *cd, int id, int (*installed)(uint32_t part, void *ctx), void *ctx) {
    const CdTuneDesc *best = NULL;
    for (int i = 0; i < cd->ntune_desc; i++) {
        const CdTuneDesc *d = &cd->tune_desc[i];
        if (d->id != id || (installed && !installed(d->part, ctx))) continue;
        if (!best || d->grade > best->grade) best = d;
    }
    return best;
}

/* 0x34A19: 20 x 16-byte sponsor contracts; see SPONSORS.md. */
static void parse_sponsors(CareerData *cd, const uint8_t *buf, size_t co, size_t cs, size_t bo, size_t bs) {
    size_t o, sz;
    cd->nsponsor = 0;
    if (!find_chunk(buf, co, co + cs, 0x34A19u, &o, &sz) || sz % CD_SPONSOR_BYTES ||
        sz / CD_SPONSOR_BYTES > CD_MAX_SPONSORS) return;
    for (size_t i = 0; i < sz / CD_SPONSOR_BYTES; i++) {
        const uint8_t *r = buf + o + i * CD_SPONSOR_BYTES;
        CdSponsor *d = &cd->sponsor[cd->nsponsor++];
        memset(d, 0, sizeof *d); memcpy(d->raw, r, CD_SPONSOR_BYTES);
        blob_str(buf + bo, bs, rd16(r), d->name, sizeof d->name);
        d->race_purse = rd16(r + 2); memcpy(d->race, r + 4, sizeof d->race);
        d->hash = rd32(r + 8); d->signing = rd16(r + 12); d->reputation = rd16(r + 14);
    }
}

/* 0x34A15 performance packages, 0x34A14 brands, 0x34A1C unlock table. Missing or malformed -> counts 0. */
static void parse_perf(CareerData *cd, const uint8_t *buf, size_t co, size_t cs) {
    size_t o, sz;
    unsigned i, k, j, n;
    memset(cd->perf_comp, 0, sizeof cd->perf_comp); memset(cd->perf_pkg, 0, sizeof cd->perf_pkg);
    cd->nperf_comp = 0; cd->nbrand = 0; cd->nulk = 0;
    if (find_chunk(buf, co, co + cs, CD_ID_PERF, &o, &sz) && sz % CD_PERF_PKG_BYTES == 0) {
        n = (unsigned)(sz / CD_PERF_PKG_BYTES);
        for (i = 0; i < n; i++) {
            const uint8_t *r = buf + o + (size_t)i * CD_PERF_PKG_BYTES;
            int32_t cat = (int32_t)rd32(r), lvl = (int32_t)rd32(r + 4), cnt = (int32_t)rd32(r + 8);
            if (cat < 0 || cat >= CD_PERF_CATS || lvl < 1 || lvl > CD_PERF_LEVELS || cnt < 0 || cnt > 4) continue;
            CdPerfPkg *pk = &cd->perf_pkg[cat][lvl - 1];
            pk->n = 0;
            for (k = 0; k < (unsigned)cnt; k++) {
                const uint8_t *q = r + 12 + k * CD_PERF_DESC_BYTES;
                int32_t c = (int32_t)rd32(q);
                if (c < 0 || c >= CD_PERF_COMPS) continue;
                CdPerfComp *d = &cd->perf_comp[c];
                if (!d->valid) cd->nperf_comp++;
                d->valid = 1; d->cat = (uint8_t)cat; d->lvl = (uint8_t)lvl;
                d->name_key = rd32(q + 4); d->price = (int32_t)rd32(q + 8);
                d->nbrand = (uint8_t)(rd32(q + 12) > 8 ? 8 : rd32(q + 12));
                for (j = 0; j < 8; j++) d->brand[j] = rd32(q + 16 + 4 * j);
                for (j = 0; j < 4; j++) d->axis[j] = rdf(q + 48 + 4 * j);
                for (j = 0; j < 5; j++) { int32_t e = (int32_t)rd32(q + 64 + 4 * j); d->excl[j] = (int8_t)(e >= 0 && e < CD_PERF_COMPS ? e : -1); }
                for (j = 0; j < 2; j++) { int32_t e = (int32_t)rd32(q + 84 + 4 * j); d->require[j] = (uint8_t)(e >= 0 && e < CD_PERF_COMPS ? e + 1 : 0); }
                pk->comp[pk->n++] = (int8_t)c;
            }
        }
    }
    if (find_chunk(buf, co, co + cs, CD_ID_BRANDS, &o, &sz) && sz % CD_BRAND_BYTES == 0) {
        n = (unsigned)(sz / CD_BRAND_BYTES); if (n > CD_MAX_BRANDS) n = CD_MAX_BRANDS;
        for (i = 0; i < n; i++) {
            const uint8_t *r = buf + o + (size_t)i * CD_BRAND_BYTES;
            CdBrand *d = &cd->brand[i];
            memcpy(d->key, r, 31); d->key[31] = 0;
            memcpy(d->display, r + 32, 31); d->display[31] = 0;
            d->hash = rd32(r + 64);
        }
        cd->nbrand = (int)n;
    }
    if (find_chunk(buf, co, co + cs, CD_ID_ULK, &o, &sz) && sz % CD_ULK_BYTES == 0) {
        n = (unsigned)(sz / CD_ULK_BYTES); if (n > CD_MAX_ULK) n = CD_MAX_ULK;
        for (i = 0; i < n; i++) {
            const uint8_t *r = buf + o + (size_t)i * CD_ULK_BYTES;
            CdUnlock *d = &cd->ulk[i];
            d->id = rd32(r);
            for (k = 0; k < 3; k++) {
                const uint8_t *q = r + 4 + 12 * k;
                d->l[k].a = rd16(q); d->l[k].b = rd16(q + 2);
                d->l[k].type = q[4]; d->l[k].level = q[5];
                d->l[k].value = rd32(q + 8);
            }
        }
        cd->nulk = (int)n;
    }
}

/* Scripted race cars: the GLOBALB top-level chunk 0x80030220, 32 x 824-byte records [data]. Each record is
 * {u32, u32 header, char[32] car folder, char[32] preset name, stock-car record} - the two u32s are the record's
 * own pointers and are not read here; the car folder is at +0x08 and the preset name at +0x28, both NUL-padded
 * into 32 bytes (row 0 = 350Z / DDAY_PLAYER_CAR, the rest are demo and rival-car presets). A race's preset_hash
 * names the preset row and the row says which car that race must be driven in. Both fields are upper-case tokens
 * in all 32 retail rows; a row whose fields are not tokens ends the scan, so a table that is not laid out as
 * documented reads as npreset 0 rather than as garbage. Missing or malformed -> npreset 0. */
static int preset_token_ok(const char *s) {
    if (!s[0]) return 0;
    for (const char *p = s; *p; p++)
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_')) return 0;
    return 1;
}

static void parse_presets(CareerData *cd, const uint8_t *buf, size_t len) {
    size_t co, cs;
    unsigned i, n;
    cd->npreset = 0;
    if (!find_chunk(buf, 0, len, CD_ID_PRESETS, &co, &cs) || cs < CD_PRESET_BYTES) return;
    n = (unsigned)(cs / CD_PRESET_BYTES);
    if (n > CD_MAX_PRESET) n = CD_MAX_PRESET;
    for (i = 0; i < n; i++) {
        const uint8_t *r = buf + co + (size_t)i * CD_PRESET_BYTES;
        char car[32], name[32];
        fixed_str(r + CD_PRESET_CAR, 32, car, sizeof car);
        fixed_str(r + CD_PRESET_NAME, 32, name, sizeof name);
        if (!preset_token_ok(car) || !preset_token_ok(name)) break;
        cd->preset[cd->npreset].car_hash = cd_hash(car);
        cd->preset[cd->npreset].name_hash = cd_hash(name);
        memcpy(cd->preset[cd->npreset].car, car, sizeof cd->preset[cd->npreset].car);
        memcpy(cd->preset[cd->npreset].name, name, sizeof cd->preset[cd->npreset].name);
        cd->npreset++;
    }
}

/* Paint colours from the parts database (see career_data.h). Missing or malformed -> npaint 0. */
int cd_parse_paint(CdPaint paint[CD_MAX_PAINT], const uint8_t *buf, size_t len) {
    static const char *grp[CD_PAINT_GROUPS] = { "GLOSS", "METAL", "PEARL", "RIM", "CALIPER", "MUFFLER", "HOSE", "VINYL" };
    size_t po, ps, so, ss, lo, ls, ao, as, co, cs;
    uint32_t ghash[CD_PAINT_GROUPS], kr = cd_hash("RED"), kg = cd_hash("GREEN"), kb = cd_hash("BLUE"), kgl = cd_hash("GLOSS");
    unsigned i, np, nl, na;
    int npaint = 0;
    if (!find_chunk(buf, 0, len, CD_ID_PARTSDB, &co, &cs)) return 0;
    if (!find_chunk(buf, co, co + cs, 0x00034604u, &po, &ps) || ps < 14) return 0;   /* [data] 12167 x 14 + 2 pad bytes */
    if (!find_chunk(buf, co, co + cs, 0x00034606u, &so, &ss)) return 0;
    if (!find_chunk(buf, co, co + cs, 0x0003460Cu, &lo, &ls) || ls < 2) return 0;
    if (!find_chunk(buf, co, co + cs, 0x00034605u, &ao, &as) || as < 8) return 0;
    for (i = 0; i < CD_PAINT_GROUPS; i++) ghash[i] = cd_hash(grp[i]);
    np = (unsigned)(ps / 14); nl = (unsigned)(ls / 2); na = (unsigned)(as / 8);
    for (i = 0; i < np && npaint < CD_MAX_PAINT; i++) {
        const uint8_t *r = buf + po + (size_t)i * 14;
        unsigned list = rd16(r + 10), k, cnt, have = 0;
        uint32_t red = 0, green = 0, blue = 0, gloss = 0, group = 0, material = 0;
        if (list == 0xFFFFu || list >= nl) continue;
        cnt = rd16(buf + lo + 2 * (size_t)list);
        if (list + cnt >= nl) continue;
        for (k = 0; k < cnt; k++) {
            unsigned ai = rd16(buf + lo + 2 * (size_t)(list + 1 + k));
            uint32_t key, val;
            if (ai >= na) break;
            key = rd32(buf + ao + 8 * (size_t)ai); val = rd32(buf + ao + 8 * (size_t)ai + 4);
            if (key == kr) { red = val; have |= 1; } else if (key == kg) { green = val; have |= 2; }
            else if (key == kb) { blue = val; have |= 4; } else if (key == kgl) gloss = val;
            else if (key == 0xEBB03E66u) { group = val; have |= 8; }
            else if (key == 0x6BA02C05u) material = val;   /* light material hash (GLOBALB 0x135200) [data] */
        }
        if (have != 15) continue;
        for (k = 0; k < CD_PAINT_GROUPS && ghash[k] != group; k++) {}
        if (k == CD_PAINT_GROUPS) continue;
        {
            CdPaint *d = &paint[npaint++];
            memset(d, 0, sizeof *d);
            d->key = rd32(r); d->group = (uint8_t)k; d->level = (uint8_t)(r[5] >> 5);
            d->rgb[0] = (uint8_t)(red > 255 ? 255 : red); d->rgb[1] = (uint8_t)(green > 255 ? 255 : green);
            d->rgb[2] = (uint8_t)(blue > 255 ? 255 : blue); d->gloss = (uint8_t)(gloss > 255 ? 255 : gloss);
            d->material = material;
            {
                size_t off = (size_t)rd16(r + 8) * 4;
                if (off < ss) {
                    const uint8_t *nm = buf + so + off;
                    size_t m = 0;
                    while (m < sizeof d->name - 1 && off + m < ss && nm[m]) { d->name[m] = (char)nm[m]; m++; }
                }
            }
        }
    }
    return npaint;
}

int cd_parse_vinyl_parts(CdVinylPart *parts, int capacity, const uint8_t *buf, size_t len) {
    size_t co, cs, po, ps, so, ss, lo, ls, ao, as;
    if (!buf || !find_chunk(buf, 0, len, CD_ID_PARTSDB, &co, &cs) ||
        !find_chunk(buf, co, co + cs, 0x34604, &po, &ps) ||
        !find_chunk(buf, co, co + cs, 0x34606, &so, &ss) ||
        !find_chunk(buf, co, co + cs, 0x3460c, &lo, &ls) ||
        !find_chunk(buf, co, co + cs, 0x34605, &ao, &as)) return 0;

    // 0x61d654 and 0x61dbad look up TEXTURE and REMAP on the installed part.
    const uint32_t texture_key = cd_hash("TEXTURE"), remap_key = cd_hash("REMAP");
    int count = 0;
    for (size_t offset = 0; offset + 14 <= ps && count < capacity; offset += 14) {
        const uint8_t *row = buf + po + offset;
        unsigned list = rd16(row + 10);
        if (list == 0xffff || list >= ls / 2) continue;
        unsigned entries = rd16(buf + lo + 2 * list);
        if (list + entries >= ls / 2) continue;
        int remap = -1;
        size_t texture = ss;
        for (unsigned i = 1; i <= entries; i++) {
            unsigned index = rd16(buf + lo + 2 * (list + i));
            if (index >= as / 8) { remap = -1; break; }
            const uint8_t *attr = buf + ao + 8 * index;
            uint32_t key = rd32(attr), value = rd32(attr + 4);
            if (key == texture_key && value < ss / 4) texture = 4 * (size_t)value;
            if (key == remap_key) remap = value != 0;
        }
        if (remap < 0 || texture >= ss || !buf[so + texture]) continue;
        const char *name = (const char *)buf + so + texture;
        const char *end = memchr(name, 0, ss - texture);
        if (!end || (size_t)(end - name) >= sizeof parts[0].texture) continue;
        parts[count] = (CdVinylPart){.key = rd32(row), .remap = remap};
        memcpy(parts[count++].texture, name, (size_t)(end - name));
    }
    return count;
}

int cd_find_paint(const CareerData *cd, uint32_t key) {
    for (int i = 0; i < cd->npaint; i++) if (cd->paint[i].key == key) return i;
    return -1;
}

int cd_find_ulk(const CareerData *cd, uint32_t id) {
    for (int i = 0; i < cd->nulk; i++) if (cd->ulk[i].id == id) return i;
    return -1;
}

int cd_find_preset(const CareerData *cd, uint32_t h) {
    for (int i = 0; i < cd->npreset; i++) if (cd->preset[i].name_hash == h) return i;
    return -1;
}

static int visual_part_order(const void *a, const void *b)
{
    uint32_t x = ((const CdVisualPart *)a)->key, y = ((const CdVisualPart *)b)->key;
    return (x > y) - (x < y);
}

static const CdVisualPart *first_visual_key(const CareerData *cd, uint32_t key)
{
    const CdVisualPart needle = {.key = key};
    if (!cd) return NULL;
    const CdVisualPart *part = bsearch(&needle, cd->visual_part, (size_t)cd->nvisual_part,
                                      sizeof cd->visual_part[0], visual_part_order);
    if (!part) return NULL;
    while (part > cd->visual_part && part[-1].key == key) part--;
    return part;
}

const CdVisualPart *cd_visual_part(const CareerData *cd, uint32_t key)
{
    const CdVisualPart *part = first_visual_key(cd, key);
    if (!part) return NULL;
    for (; part < cd->visual_part + cd->nvisual_part && part->key == key; part++)
        if (part->level) return part;
    return NULL;
}

/* Installed slot to parts-table type (0x802960) and scoring category
 * (0x501920). Existing garage, vinyl and paint slots are handled separately. */
int cd_extra_visual_category(unsigned slot, const CdVisualPart *part)
{
    static const struct { uint8_t type, category; } slots[CD_VISUAL_SLOTS] = {
        [3] = {3, 19}, [4] = {4, 19}, [CD_VISUAL_WIDEBODY] = {6, 22},
        [7] = {7, 70}, [9] = {9, 34}, [12] = {12, 74},
        [31] = {29, 33}, [32] = {30, 19}, [34] = {60, 30},
        [35] = {61, 31}, [36] = {61, 31}, [37] = {62, 31}, [38] = {62, 31},
        [39] = {63, 31}, [40] = {63, 31}, [41] = {61, 31}, [42] = {61, 31},
        [43] = {61, 31}, [44] = {61, 31}, [45] = {62, 31}, [46] = {62, 31},
        [69] = {48, 80}, [72] = {48, 82},
        [74] = {48, 81}, [75] = {48, 83}, [76] = {48, 84},
        [93] = {51, 85}, [96] = {51, 86},
        [153] = {53, 32}, [154] = {54, 25}, [155] = {54, 26}, [156] = {54, 27},
        [157] = {54, 28}, [158] = {55, 27}, [159] = {56, 24}, [160] = {57, 35},
        [161] = {58, 36}, [162] = {59, 29}, [163] = {64, 23},
        [164] = {65, 23}, [165] = {65, 23}, [166] = {65, 23}
    };
    if (slot >= CD_VISUAL_SLOTS) return 0;
    int type = slots[slot].type, category = slots[slot].category;
    if (slot >= 97 && slot <= 152) {
        type = 52;
        category = 76;
    }
    if (slot == 31 && part && part->slot == 28 && part->spinner) return category;
    if (!category || (part && part->slot != type)) return 0;
    if (part && part->level == 4 && (slot == 9 || slot == 12)) return slot == 9 ? 11 : 12;
    if (part && slot == 9) return part->carbon ? 75 : part->variant == 5 ? category : 0;
    if (part && (slot == 7 || slot == 12)) return part->carbon ? category : 0;
    if (part && part->carbon) return slot == 32 ? 69 : 0;
    return category;
}

const CdVisualPart *cd_extra_visual_part(const CareerData *cd, unsigned slot, uint32_t key)
{
    const CdVisualPart *part = first_visual_key(cd, key);
    if (!part) return NULL;
    for (; part < cd->visual_part + cd->nvisual_part && part->key == key; part++)
        if (cd_extra_visual_category(slot, part)) return part;
    return NULL;
}

/* 0x636c96 loads the defaults and per-car overrides. 0x6101e0
 * selects the pair for the installed slot. Its first key is the car. */
uint32_t cd_spoiler_family(const CareerData *cd, const char *car)
{
    uint32_t key = cd_hash(car);
    for (int i = 0; i < cd->nspoiler_family; i++)
        if (cd->spoiler_family[i].car == key) return cd->spoiler_family[i].family;
    return cd->spoiler_default;
}

uint32_t cd_mirror_family(const CareerData *cd, const char *car)
{
    uint32_t key = cd_hash(car);
    for (int i = 0; i < cd->nmirror_family; i++)
        if (cd->mirror_family[i].car == key) return cd->mirror_family[i].family;
    return cd->mirror_default;
}

const char *cd_mirror_library(uint32_t family)
{
    switch (family) {
    case 0x6573609a: return "MIRRORS_BODY";
    case 0x657b0fd2: return "MIRRORS_POST";
    case 0x9678254a: return "MIRRORS_SUV";
    case 0x9e3e3b7a: return "MIRRORS_HUMMER";
    default: return NULL;
    }
}

const CdVisualPart *cd_mirror_part(const CareerData *cd, const char *car, uint32_t key)
{
    const CdVisualPart *part = cd_extra_visual_part(cd, 32, key);
    uint32_t family = cd_mirror_family(cd, car);
    if (!part || !family || part->family == family) return part;
    /* Earlier saves could store the same style from another mirror library. */
    for (int i = 0; i < cd->nvisual_part; i++) {
        const CdVisualPart *candidate = cd->visual_part + i;
        if (candidate->slot == part->slot && candidate->family == family &&
            candidate->carbon == part->carbon && !strcmp(candidate->name, part->name))
            return candidate;
    }
    return NULL;
}

/* Part identity is independent of translated names and model aliases. These
 * indices are permanent within a car's outer radius. Never reorder brands. */
static const char *const rim_brands[] = {
    "5ZIGEN", "ADVAN", "AVUS", "BBS", "DAVIN", "DONZ", "ENKEI", "FOXX",
    "GIANELLE", "GIOVANNA", "KAIZER", "KONIG", "LEXANI", "LOWENHART", "MOMO", "NFSU",
    "OASIS", "OZ", "RACINGHART", "ROTA", "SPINNER", "VOLK", "WELDWHEEL", "WORK"
};
typedef char CdRimIndexFits[(sizeof rim_brands / sizeof *rim_brands * 16 * 3 == CD_RIM_COUNT) ? 1 : -1];

static int rim_inner(int outer, int size)
{
    if (outer >= 23 && outer <= 26) return outer - 8 + size;
    if (outer == 32) return 20 + 2 * size;
    if (outer == 34 && !size) return 26;
    return 0;
}

int cd_rim_for_index(int outer, int index, CdRimIdentity *out)
{
    if (!out || index < 0 || index >= CD_RIM_COUNT) return 0;
    int inner = rim_inner(outer, index % 3);
    if (!inner) return 0;
    const char *brand = rim_brands[index / 48];
    int style = (index / 3) % 16 + 1;
    char name[64];
    snprintf(name, sizeof name, "%s_STYLE%02d_%d_%d", brand, style, inner, outer);
    *out = (CdRimIdentity){brand, style, index, inner, cd_hash(name)};
    return 1;
}

int cd_rim_identity(const CdVisualPart *part, CdRimIdentity *out)
{
    if (!part || !out || part->slot != 28 || !part->key || part->level < 1 ||
        part->level > 4 || !part->inner_radius) return 0;
    int size = 0;
    while (size < 3 && rim_inner(part->outer_radius, size) != part->inner_radius) ++size;
    if (size == 3) return 0;
    for (unsigned b = 0; b < sizeof rim_brands / sizeof *rim_brands; ++b) {
        if (part->group != cd_hash(rim_brands[b])) continue;
        for (int style = 0; style < 16; ++style) {
            CdRimIdentity rim;
            if (cd_rim_for_index(part->outer_radius, ((int)b * 16 + style) * 3 + size, &rim) &&
                part->key == rim.key) {
                *out = rim;
                return 1;
            }
        }
        break;
    }
    return 0;
}

int cd_rim_outer(const CareerData *cd, const char *car)
{
    if (!cd || !car || !*car) return 0;
    uint32_t key = cd_hash(car);
    for (int i = 0; i < cd->nstock_paint && i < 64; ++i)
        if (cd->stock_paint[i].car == key) return cd->stock_paint[i].outer_radius;
    return 0;
}

/* 0x634994–0x634a43 joins part +12 to a 36-byte descriptor. Each
 * object has four LOD words. The draw path uses A for the showroom. */
static uint32_t visual_model_a(const uint8_t *model, unsigned piece,
                               const uint8_t *strings, size_t size, uint32_t prefix)
{
    uint32_t suffix=rd32(model+4+16*piece);
    if(suffix==UINT32_MAX)return 0;
    if(!model[0])return suffix;
    uint16_t middle=rd16(model+2);
    if(middle!=UINT16_MAX) {
        size_t at=4u*middle;
        if(at>=size || !memchr(strings+at,0,size-at))return 0;
        prefix=cd_hash_continue(prefix,(const char *)(strings+at));
    }
    if(suffix>=size/4)return 0;
    size_t at=4u*suffix;
    if(!memchr(strings+at,0,size-at))return 0;
    prefix=cd_hash_continue(prefix,(const char *)(strings+at));
    return cd_hash_continue(prefix,"_A");
}

static void parse_visual_parts(CareerData *cd, const uint8_t *buf, size_t len,
                               size_t career, size_t career_size)
{
    size_t co, cs, po, ps, so, ss, lo, ls, ao, as;
    size_t models=0, model_bytes=0, prefixes=0, prefix_bytes=0;
    cd->nstock_paint = 0;
    if (find_chunk(buf, 0, len, 0x34600, &co, &cs) && cs >= 8) {
        for (size_t i = 8; i + 0x890 <= cs && cd->nstock_paint < 64; i += 0x890) {
            const uint8_t *row = buf + co + i;
            char model[32];
            fixed_str(row, 32, model, sizeof model);
            int at = cd->nstock_paint++;
            cd->stock_paint[at].car = cd_hash(model);
            cd->stock_paint[at].type = (uint8_t)((i-8)/0x890);
            cd->stock_paint[at].outer_radius = row[0xdc];
            cd->stock_paint[at].suspension[0] = rdf(row + 0x714);
            cd->stock_paint[at].suspension[1] = rdf(row + 0x718);
            cd->stock_paint[at].paint = rd32(row + 0x84c);
            uint32_t price = rd32(row + 0x87c);
            cd->stock_paint[at].price = price > 0 && price < 10000000 ? (int32_t)price : 0;
        }
    }
    cd->nvisual_part = 0;
    memset(cd->visual_points, 0, sizeof cd->visual_points);
    if (find_chunk(buf, career, career + career_size, 0x34A1Cu, &po, &ps) &&
        ps == CD_VISUAL_CATEGORIES * 40) {
        for (int i = 1; i <= CD_VISUAL_CATEGORIES; i++)
            for (int level = 0; level < 3; level++)
                cd->visual_points[i][level] = (int16_t)rd16(buf + po + 40 * (i - 1) + 4 + 12 * level);
    }
    if (!find_chunk(buf, 0, len, CD_ID_PARTSDB, &co, &cs) ||
        !find_chunk(buf, co, co + cs, 0x34604, &po, &ps) ||
        !find_chunk(buf, co, co + cs, 0x34606, &so, &ss) ||
        !find_chunk(buf, co, co + cs, 0x3460c, &lo, &ls) ||
        !find_chunk(buf, co, co + cs, 0x34605, &ao, &as)) return;

    find_chunk(buf,co,co+cs,0x3460a,&models,&model_bytes);
    find_chunk(buf,co,co+cs,0x3460b,&prefixes,&prefix_bytes);
    size_t families, family_bytes;
    cd->mirror_default = cd->spoiler_default = 0;
    cd->nmirror_family = cd->nspoiler_family = 0;
    if (find_chunk(buf,0,len,0x34607,&families,&family_bytes) && family_bytes >= 0x550) {
        cd->mirror_default = rd32(buf + families + 32*8 + 4);
        cd->spoiler_default = rd32(buf + families + 12*8 + 4);
        for (size_t i = 0x550; i + 16 <= family_bytes; i += 16) {
            const uint8_t *row = buf + families + i;
            unsigned slot = rd32(row + 4);
            if (slot == 32 && cd->nmirror_family < 64) {
                int at = cd->nmirror_family++;
                cd->mirror_family[at].car = rd32(row);
                cd->mirror_family[at].family = rd32(row + 12);
            } else if (slot == 12 && cd->nspoiler_family < 64) {
                int at = cd->nspoiler_family++;
                cd->spoiler_family[at].car = rd32(row);
                cd->spoiler_family[at].family = rd32(row + 12);
            }
        }
    }


    for (size_t i = 0; i + 14 <= ps && cd->nvisual_part < CD_MAX_VISUAL_PARTS; i += 14) {
        const uint8_t *row = buf + po + i;
        if (!(row[5] >> 5) && row[4] != 65 && (row[4] < 37 || row[4] > 47)) continue;
        CdVisualPart part = {.key = rd32(row), .slot = row[4],
                             .level = row[5] >> 5, .variant = row[5] & 31,
                             .order = (uint16_t)(i / 14)};
        if (row[7] < prefix_bytes/4) part.family = rd32(buf+prefixes+4*row[7]);
        int remap = 0;
        size_t name = 4u * rd16(row + 8);
        if (name < ss) fixed_str(buf + so + name, ss - name, part.name, sizeof part.name);
        unsigned list = rd16(row + 10);
        if (list != 0xffff && list < ls / 2) {
            unsigned count = rd16(buf + lo + 2 * list);
            for (unsigned j = 1; j <= count && list + j < ls / 2; j++) {
                unsigned ai = rd16(buf + lo + 2 * (list + j));
                if (ai >= as / 8) break;
                const uint8_t *attr = buf + ao + 8 * ai;
                uint32_t key = rd32(attr), value = rd32(attr + 4);
                if (row[4] == 56 || row[4] == 65) {
                    static const uint32_t rgb[] = {0xd99a,0x2ddc8f0,0x136707};
                    for (int c = 0; c < 3; c++)
                        if (key == rgb[c]) part.rgb[c] = (uint8_t)value;
                }
                if (row[4] == 64 && key == 0x311151f8u && value <= 10)
                    part.hud_index = (uint8_t)value;
                if (row[4] == 54) {
                    /* RED/GREEN/BLUE/ALPHA and their second endpoints at 0x61fc20. */
                    static const uint32_t rgba[] = {0xd99a,0x2ddc8f0,0x136707,0x26e1ac5};
                    static const uint32_t rgba2[] = {0x1c0d0c,0x5e96e722,0x2804819,0x50317397};
                    for (int c = 0; c < 4; c++) {
                        if (key == rgba[c]) part.neon.rgba[c] = (uint8_t)value;
                        if (key == rgba2[c]) part.neon.rgba2[c] = (uint8_t)value;
                    }
                }
                if (key == 0x3da5adacu) part.vertical_split = value != 0;
                if (key == 0x38a30e75u && value <= 2) part.anim_style = (uint8_t)value;
                if (key == 0x721aff7cu) part.carbon = value != 0;
                if (key == 0xebb03e66u) {
                    part.group = value;
                    part.spinner = value == 0xc8d1a75eu;
                }
                if (key == 0x0019cbc0u) part.texture = value;
                if (key == 0x6ba02c05u) part.material = value; /* 0x61f700 */
                if (row[4] == 50 && key == cd_hash("REMAP")) remap = value != 0;
                if (row[4] == 50 && key == cd_hash("NUMREMAPCOLOURS") && value <= 3) part.colours = (uint8_t)value;
                if (row[4] == 50 && key == cd_hash("NUMCOLOURS")) part.full = value == 64;   /* 0x50ef10 */
                if ((row[4] == 50 || row[4] == 28) && key == cd_hash("LANGUAGEHASH")) part.language = value;
                if (row[4] == 28 && key == 0xeb0101e2u) part.inner_radius = value <= 255 ? (uint8_t)value : 0;
                if (row[4] == 28 && key == 0xce7d8db5u) part.outer_radius = value <= 255 ? (uint8_t)value : 0;
                if (row[4] == 28 && key == 0x10c98090u) part.texture = value;
                if (row[4] == 28 && key == 0x931ff82eu) part.spinner_texture = value;
                if (row[4] != 50 || key != 0xfd35fe70u || value >= ss / 4) continue;
                const char *texture = (const char *)buf + so + 4 * (size_t)value;
                const char *end = memchr(texture, 0, ss - 4 * (size_t)value);
                if (end && end > texture && end - texture <= 31) {
                    part.key = cd_hash(texture);
                    part.texture_length = (uint8_t)(end - texture);
                }
            }
        }
        if (!remap) part.colours = 0;
        unsigned model=rd16(row+12);
        if(model<model_bytes/36) {
            uint32_t prefix=UINT32_MAX;
            if(row[6]==1 && row[7]<prefix_bytes/4)prefix=rd32(buf+prefixes+4*row[7]);
            else if(row[6]==2)prefix=part.group; /* 0x4fe110 */
            const uint8_t *descriptor=buf+models+36*model;
            if(!descriptor[0] || !row[6] || (prefix && prefix!=UINT32_MAX))
                for(unsigned piece=0;piece<2;piece++)
                    part.model_a[piece]=visual_model_a(descriptor,piece,buf+so,ss,prefix);
        }
        cd->visual_part[cd->nvisual_part++] = part;
    }
    qsort(cd->visual_part, (size_t)cd->nvisual_part, sizeof cd->visual_part[0], visual_part_order);
}

static CdInvitation parse_invitation(const uint8_t *row, const uint8_t *strings, size_t size)
{
    CdInvitation invitation = {.seconds = rd32(row + 0x10)};
    char name[64];
    if (blob_str(strings, size, rd16(row), name, sizeof name) && *name)
        invitation.event_hash = cd_hash(name);
    if (blob_str(strings, size, rd16(row + 2), name, sizeof name) && *name)
        invitation.start_zone_hash = cd_hash(name);
    return invitation;
}

/* Cover rows are joined to photo opportunities by award hash. Sort magazine
 * slots by stage and threshold to keep save and artwork indices stable. */
static void parse_covers(CareerData *cd, const uint8_t *buf, size_t co, size_t cs,
                         size_t strings, size_t string_size)
{
    size_t awards, na, shows, ns;
    cd->nmagazine = cd->nunique = 0;
    memset(cd->dvd_destination, 0, sizeof cd->dvd_destination);
    memset(cd->dvd_title_key, 0, sizeof cd->dvd_title_key);
    cd->dvd_required = 0;
    memset(cd->dvd_cash, 0, sizeof cd->dvd_cash);
    memset(cd->dvd_stage, 0, sizeof cd->dvd_stage);
    cd->widebody_stage = cd->widebody_wins = 0;
    if (!find_chunk(buf, co, co + cs, 0x34A1Bu, &shows, &ns) || ns % 24) ns = 0;
    for (size_t j = 0; j < ns; j += 24) {
        const uint8_t *show = buf + shows + j;
        unsigned stage = rd16(show + 4);
        if (!stage || stage >= CD_MAX_STAGES || show[6] != 2 || !show[7] ||
            (show[0x14] != 1 && show[0x14] != 2)) continue;
        uint32_t hash = rd32(show + 0x0c);
        int shop = cd_find_shop(cd, hash);
        if (show[0x14] == 1 && show[0x15] == 22) {
            cd->widebody_stage = (uint8_t)stage;
            cd->widebody_wins = show[7];
        }
        if (shop < 0 || !cd->shop[shop].zone_hash || cd->nunique == CD_UNIQUE_OPPORTUNITIES) continue;
        cd->unique[cd->nunique++] = (CdUniqueOpportunity){
            .invitation = parse_invitation(show, buf + strings, string_size),
            .destination = {.award_hash = hash, .zone_hash = cd->shop[shop].zone_hash},
            .sms_hash = rd32(show + 8), .stage = (uint8_t)stage, .wins = show[7],
            .action = show[0x14],
            .categories = {(int8_t)show[0x15], (int8_t)show[0x16], (int8_t)show[0x17]}
        };
    }
    if (!find_chunk(buf, co, co + cs, 0x34A16u, &awards, &na) || na % 64) return;
    for (size_t i = 0; i < na; i += 64) {
        const uint8_t *award = buf + awards + i;
        unsigned stage = award[0x25];
        if (!stage || stage >= CD_MAX_STAGES) continue;
        CdAwardDestination destination = {
            .award_hash = rd32(award + 0x20), .zone_hash = rd32(award + 0x2c),
            .presentation = award[0x24]
        };
        if (award[0x34] == 4) {
            float stars = rdf(award + 0x3c);
            if (stars >= 1 && stars <= CD_DVD_COVERS && stars == (int)stars) {
                int slot = (int)stars - 1;
                cd->dvd_stage[slot] = (uint8_t)stage;
                cd->dvd_destination[slot] = destination;
                cd->dvd_title_key[slot] = rd32(award + 0x28);
                cd->dvd_cash[slot] = (int16_t)rd16(award + 0x26);
                if (award[0x35]) cd->dvd_required |= 1u << slot;
            }
        }
        if (award[0x34] != 3 || cd->nmagazine == CD_MAG_COVERS) continue;
        for (size_t j = 0; j < ns; j += 24) {
            const uint8_t *show = buf + shows + j;
            uint32_t hash = rd32(award + 0x20);
            if (show[6] != 0 || show[0x14] != 4 || rd16(show + 4) != stage ||
                rd32(show + 0x0c) != hash || !show[7] || show[7] > 35) continue;
            CdMagazine row = {
                .invitation = parse_invitation(show, buf + strings, string_size),
                .destination = destination,
                .sms_hash = rd32(show + 8), .title_key = rd32(award + 0x28),
                .stage = (uint8_t)stage, .wins = show[7], .photo_cash = (int16_t)rd16(award + 0x26)
            };
            int at = cd->nmagazine++;
            while (at > 0) {
                const CdMagazine *prev = &cd->magazine[at - 1];
                if (prev->stage < stage || (prev->stage == stage && prev->wins <= row.wins)) break;
                cd->magazine[at] = *prev;
                at--;
            }
            cd->magazine[at] = row;
            break;
        }
    }
}

int cd_parse_globalb(CareerData *cd, const uint8_t *buf, size_t len) {
    size_t co, cs, ro, rs, so, ss, bo, bs;
    unsigned i, nr, ns;
    cd->nrace = 0; cd->nstage = 0; cd->nshop = 0; cd->nunlock = 0; cd->nsms = 0; cd->error[0] = 0;
    if (!buf) return cd_fail(cd, "null buffer");
    if (!find_chunk(buf, 0, len, CD_ID_CAREER, &co, &cs)) return cd_fail(cd, "no 0x80034A10 chunk");
    if (!find_chunk(buf, co, co + cs, CD_ID_STRINGS, &bo, &bs)) return cd_fail(cd, "no 0x34A1D string blob");
    if (!find_chunk(buf, co, co + cs, CD_ID_RACES, &ro, &rs)) return cd_fail(cd, "no 0x34A11 races");
    if (!find_chunk(buf, co, co + cs, CD_ID_STAGES, &so, &ss)) return cd_fail(cd, "no 0x34A18 stages");
    nr = (unsigned)(rs / CD_RACE_BYTES); ns = (unsigned)(ss / CD_STAGE_BYTES);
    if (!nr || rs % CD_RACE_BYTES) return cd_fail(cd, "bad race table size");
    if (!ns || ss % CD_STAGE_BYTES) return cd_fail(cd, "bad stage table size");
    if (nr > CD_MAX_RACES) return cd_fail(cd, "too many races");
    if (ns > CD_MAX_STAGES) return cd_fail(cd, "too many stages");
    for (i = 0; i < nr; i++) {
        const uint8_t *r = buf + ro + (size_t)i * CD_RACE_BYTES;
        CdRace *d = &cd->race[i];
        unsigned k;
        memset(d, 0, sizeof *d);
        memcpy(d->raw, r, CD_RACE_BYTES);
        if (!blob_str(buf + bo, bs, rd16(r + 0), d->name, sizeof d->name)) return cd_fail(cd, "bad race name offset");
        if (!blob_str(buf + bo, bs, rd16(r + 6), d->locator, sizeof d->locator)) return cd_fail(cd, "bad locator offset");
        if (!blob_str(buf + bo, bs, rd16(r + 2), d->movie, sizeof d->movie)) d->movie[0] = 0;
        if (!blob_str(buf + bo, bs, rd16(r + 4), d->win_movie, sizeof d->win_movie)) d->win_movie[0] = 0;
        d->name_hash = rd32(r + 0x08);
        d->unlock_mode = r[0x0C]; d->suv = r[0x0D]; d->type = r[0x0F];
        d->unlock_arg = rd32(r + 0x10);
        d->rep_base = rd32(r + 0x14);
        for (k = 0; k < 4; k++) {
            d->heat[k].track = rd16(r + 0x18 + 4 * k);
            d->heat[k].dir = r[0x1A + 4 * k];
            d->heat[k].laps = r[0x1B + 4 * k];
            if (d->heat[k].track) d->nheat++;
        }
        d->locator_hash = rd32(r + 0x28);
        d->preset_hash = rd32(r + 0x2C);
        d->shop_hash = rd32(r + 0x3C);
        d->purse = rd32(r + 0x30);
        d->category = r[0x34]; d->stage = r[0x37];
        d->nai = r[0x7C]; d->hidden = r[0x7F];
        d->kind = kind_from_type(d->type);
        for (k = 0; (k < d->nai || k == 0) && k < CD_MAX_OPPONENTS; k++)
            if (!blob_str(buf + bo, bs, rd16(r + 0x40 + 12 * k), d->opponent[k], sizeof d->opponent[k])) d->opponent[k][0] = 0;
    }
    for (i = 0; i < ns; i++) {
        const uint8_t *r = buf + so + (size_t)i * CD_STAGE_BYTES;
        CdStage *d = &cd->stage[i];
        unsigned k;
        memset(d, 0, sizeof *d);
        memcpy(d->raw, r, CD_STAGE_BYTES);
        d->index = r[0];
        d->outrun_stake = rd16(r + 2);
        d->photo_multiplier = (int16_t)rd16(r + 4);
        d->nsponsors = r[1] > 5 ? 5 : r[1];
        for (k = 0; k < d->nsponsors; k++) {
            d->sponsor[k] = rd32(r + 0x08 + 4 * k); d->sponsor_wins[k] = rd16(r + 0x1C + 2 * k);
        }
        d->req_url = r[0x2E]; d->req_dvd = r[0x2F];
        d->req_sponsor = r[0x2D];   /* [inferred] 3 in every stage */
        d->final_race = rd32(r + 0x28);
        d->req_total = r[0x42];
        d->opponent_threshold = (int16_t)rd16(r + 0x42);
        d->opponent_low = rdf(r + 0x44); d->opponent_high = rdf(r + 0x48);
        static const unsigned limit_offset[] = {0x30, 0x31, 0x33, 0x34, 0x32, 0x37};
        for (k = 0; k < 6; k++) d->active_limit[k] = (int8_t)r[limit_offset[k]];
        d->hidden_limit = (int8_t)r[0x41];
    }
    cd->nrace = (int)nr; cd->nstage = (int)ns;
    parse_shops(cd, buf, co, cs);
    parse_unlocks(cd, buf, co, cs);
    parse_sms(cd, buf, co, cs, bo, bs);
    parse_sponsors(cd, buf, co, cs, bo, bs);
    parse_tune_desc(cd, buf, co, cs);
    parse_covers(cd, buf, co, cs, bo, bs);
    parse_perf(cd, buf, co, cs);
    cd->npaint = cd_parse_paint(cd->paint, buf, len);
    parse_presets(cd, buf, len);
    parse_visual_parts(cd, buf, len, co, cs);
    return (int)nr;
}

static int finite_f(float f) { return f == f && fabsf(f) < 1e9f; }

static int is_award_zone(const CareerData *cd, uint32_t hash)
{
    for (int i = 0; i < cd->nmagazine; i++)
        if (cd->magazine[i].invitation.start_zone_hash == hash ||
            cd->magazine[i].destination.zone_hash == hash) return 1;
    for (int i = 0; i < CD_DVD_COVERS; i++)
        if (cd->dvd_destination[i].zone_hash == hash) return 1;
    for (int i = 0; i < cd->nunique; i++)
        if (cd->unique[i].invitation.start_zone_hash == hash) return 1;
    return 0;
}

/* The 0x3414A payload is a stream of mixed variable-size records, so locator zones are found structurally:
 * bbox f32[4], u32 hash(!=0), 3 words, u16 n=4, u16 100, 4 x (x,y), with the bbox equal to the point extent and
 * at most CD_RACE_ZONE_MAX wide ([data]: 8x8 m for every race locator), or CD_SHOP_ZONE_MAX for a shop zone
 * ([data] 15..21.1 m). 4-byte aligned scan. When races or shops are already loaded only zones whose hash is a race
 * locator, a shop zone, or an award zone are kept. */
/* [data] retail district names, static table 0x800c38 (string, bin hash) pairs; NEIGHBOURHOOD_<name> in Labels.bin. */
static const char *const hood_names[] = {
    "JACKSON_HEIGHTS", "PIGEON_PARK", "BEACON_HILL_EAST", "BEACON_HILL_WEST", "HOTELS", "FINANCE", "FORT_UNION",
    "EL_NORTE", "SOUTH_MARKET", "STADIUM", "AIRPORT", "COAL_HARBOUR_EAST", "COAL_HARBOUR_WEST" };
static void parse_hoods(CareerData *cd, const uint8_t *buf, size_t co, size_t cs) {
    cd->nhood = 0;
    /* Only a record reached by the structured walk can supply the unnamed
       neighbourhood. The legacy scan below remains available to named rows. */
    size_t unnamed = (size_t)-1;
    int named_north=0;
    for(size_t at=co; at<=co+cs && co+cs-at>=68;) {
        unsigned n=rd16(buf+at+64),sz=rd16(buf+at+66);
        if(sz<68 || sz>co+cs-at)break;
        if(rd32(buf+at)==17 && n>=3 && n<=16 && sz==68+8*n) {
            uint32_t code=rd32(buf+at+48);
            int valid=1;
            double area=0;
            for(int j=0;j<4;j++)if(!finite_f(rdf(buf+at+32+4*j)))valid=0;
            for(unsigned j=0;j<n;j++) {
                float x=rdf(buf+at+68+8*j),y=rdf(buf+at+72+8*j);
                if(!finite_f(x) || !finite_f(y)){valid=0;break;}
                unsigned next=(j+1)%n;
                area+=(double)x*rdf(buf+at+72+8*next)-(double)y*rdf(buf+at+68+8*next);
            }
            if(valid && area!=0) {
                if(code==cd_hash("EL_NORTE"))named_north=1;
                if(!code && unnamed==(size_t)-1)unnamed=at+32;
            }
        }
        at+=sz;
    }
    for (size_t p = co; p + 36 <= co + cs && cd->nhood < 16; p += 4) {
        const uint8_t *r = buf + p;
        uint32_t h = rd32(r + 16);
        unsigned n = rd16(r + 32), sz = rd16(r + 34);
        if (n < 3 || n > 16 || sz != 0x44 + 8 * n || p + 36 + 8 * n > co + cs) continue;
        for (unsigned k = 0; k < sizeof hood_names / sizeof hood_names[0]; k++) {
            uint32_t name_hash=cd_hash(hood_names[k]);
            /* Upstream's unnamed polygon convention yields to an explicit name. */
            if (name_hash != h && !(p==unnamed && !named_north && !strcmp(hood_names[k],"EL_NORTE"))) continue;
            int valid=1;
            for (unsigned q=0;q<n;q++) if(!finite_f(rdf(r+36+8*q)) || !finite_f(rdf(r+40+8*q))) valid=0;
            if(!valid)break;
            int dup = 0;
            for (int j = 0; j < cd->nhood; j++) if (cd->hood[j].hash == name_hash) dup = 1;
            if (dup) break;
            int i = cd->nhood++;
            cd->hood[i].hash = name_hash; cd->hood[i].n = (int)n;
            snprintf(cd->hood[i].name, sizeof cd->hood[i].name, "%s", hood_names[k]);
            for (unsigned q = 0; q < n; q++) {
                cd->hood[i].poly[q][0] = rdf(r + 36 + 8 * q); cd->hood[i].poly[q][1] = rdf(r + 40 + 8 * q);
            }
            break;
        }
    }
}
int cd_hood_at(const CareerData *cd, float x, float y) {
    for (int i = 0; i < cd->nhood; i++) {
        int in = 0, n = cd->hood[i].n;
        for (int a = 0, b = n - 1; a < n; b = a++) {
            float xa = cd->hood[i].poly[a][0], ya = cd->hood[i].poly[a][1];
            float xb = cd->hood[i].poly[b][0], yb = cd->hood[i].poly[b][1];
            if ((ya > y) != (yb > y) && x < (xb - xa) * (y - ya) / (yb - ya) + xa) in = !in;
        }
        if (in) return i;
    }
    return -1;
}
int cd_parse_zones(CareerData *cd, const uint8_t *buf, size_t len) {
    size_t co, cs, p;
    int n = 0, j, filter = cd->nrace > 0 || cd->nshop > 0;
    cd->nzone = 0; cd->error[0] = 0;
    if (!buf) return cd_fail(cd, "null buffer");
    if (!find_chunk(buf, 0, len, CD_ID_ZONES, &co, &cs)) {
        /* chunk is nested inside a 0x80034147 container */
        size_t xo, xs;
        if (!find_chunk(buf, 0, len, 0x80034147u, &xo, &xs) || !find_chunk(buf, xo, xo + xs, CD_ID_ZONES, &co, &cs))
            return cd_fail(cd, "no 0x3414A chunk");
    }
    parse_hoods(cd, buf, co, cs);
    for (p = co; cs >= 68 && p + 68 <= co + cs; p += 4) {
        const uint8_t *r = buf + p;
        float bb[4], pt[8], x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f;
        uint32_t h = rd32(r + 16);
        int k, dup = 0, is_shop = 0, is_race = 0, is_tip = 0;
        if (!h || rd16(r + 32) != 4 || rd16(r + 34) != 100) continue;
        for (k = 0; k < 4; k++) bb[k] = rdf(r + 4 * k);
        for (k = 0; k < 8; k++) pt[k] = rdf(r + 36 + 4 * k);
        for (k = 0; k < 4; k++) if (!finite_f(bb[k])) break;
        if (k < 4) continue;
        for (k = 0; k < 8; k++) if (!finite_f(pt[k])) break;
        if (k < 8) continue;
        for (k = 0; k < 4; k++) {
            if (pt[2 * k] < x0) x0 = pt[2 * k];
            if (pt[2 * k] > x1) x1 = pt[2 * k];
            if (pt[2 * k + 1] < y0) y0 = pt[2 * k + 1];
            if (pt[2 * k + 1] > y1) y1 = pt[2 * k + 1];
        }
        if (fabsf(x0 - bb[0]) > 0.01f || fabsf(y0 - bb[1]) > 0.01f || fabsf(x1 - bb[2]) > 0.01f ||
            fabsf(y1 - bb[3]) > 0.01f || x1 - x0 > CD_SHOP_ZONE_MAX || y1 - y0 > CD_SHOP_ZONE_MAX) continue;
        for (j = 0; j < cd->nshop; j++) if (cd->shop[j].zone_hash == h) { is_shop = 1; break; }
        for (j = 0; j < cd->nrace; j++) if (cd->race[j].locator_hash == h) { is_race = 1; break; }
        for (j = 0; j < cd->nsms; j++)
            if (cd->sms[j].kind == CD_SMS_TIP && cd->sms[j].trigger == 15 && cd->sms[j].arg == h) { is_tip = 1; break; }
        if (!is_shop && (x1 - x0 > CD_RACE_ZONE_MAX || y1 - y0 > CD_RACE_ZONE_MAX)) continue;
        if (filter && !is_race && !is_shop && !is_tip && !is_award_zone(cd, h)) continue;
        for (j = 0; j < n; j++) if (cd->zone[j].hash == h) { dup = 1; break; }
        if (dup) continue;
        if (n >= CD_MAX_ZONES) break;
        cd->zone[n].hash = h;
        cd->zone[n].cx = (bb[0] + bb[2]) * 0.5f;
        cd->zone[n].cy = (bb[1] + bb[3]) * 0.5f;
        cd->zone[n].z = p >= co + 32 && rd32(r - 32) == 13 && finite_f(rdf(r - 12)) ? rdf(r - 12) : 0;
        for (k = 0; k < 4; k++) { cd->zone[n].poly[k][0] = pt[2 * k]; cd->zone[n].poly[k][1] = pt[2 * k + 1]; }
        for (k = 0; k < 3; k++) cd->zone[n].gps[k] = (int32_t)rd32(r + 20 + 4 * k);
        n++;
    }
    cd->nzone = n;
    if (!n) return cd_fail(cd, "no zones found");
    return n;
}

/* 0x3414D: 36-byte records [f32 x0,y0,x1,y1; +0x10 active byte; +0x11 hash count; +0x14 name hashes], after
 * alignment filler (the payload size modulo 36). */
int cd_parse_barriers(CareerData *cd, const uint8_t *buf, size_t len) {
    size_t co, cs, p, xo, xs;
    uint32_t name[CD_MAX_STAGES];
    cd->nbarrier = 0;
    if (!buf) return 0;
    if (!find_chunk(buf, 0, len, 0x0003414Du, &co, &cs) &&
        (!find_chunk(buf, 0, len, 0x80034147u, &xo, &xs) ||
         !find_chunk(buf, xo, xo + xs, 0x0003414Du, &co, &cs))) return 0;
    int stages = CD_MAX_STAGES < 32 ? CD_MAX_STAGES : 32;
    for (int i = 0; i < stages; i++) {
        char key[32];
        snprintf(key, sizeof key, "BARRIERS_CAREER%d", i);
        name[i] = cd_hash(key);
    }
    for (p = co + cs % 36; p + 36 <= co + cs && cd->nbarrier < CD_MAX_BARRIERS; p += 36) {
        const uint8_t *r = buf + p;
        uint32_t mask = 0;
        for (unsigned k = 0; k < r[0x11] && k < 4; k++)
            for (int i = 0; i < stages; i++)
                if (rd32(r + 0x14 + 4 * k) == name[i]) mask |= 1u << i;
        if (!mask) continue;
        CdBarrier b = { rdf(r), rdf(r + 4), rdf(r + 8), rdf(r + 12), mask };
        if (!finite_f(b.x0) || !finite_f(b.y0) || !finite_f(b.x1) || !finite_f(b.y1)) continue;
        cd->barrier[cd->nbarrier++] = b;
    }
    return cd->nbarrier;
}

/* 0x34146: 8-byte filler then 48-byte records [+8 hash, +12 slot, +16 xyz, +32 u16 heading in 1/65536 turn].
 * Only slot 0 of each name is kept (multi-slot names are start grids). heading is in radians. */
int cd_parse_markers(CareerData *cd, const uint8_t *buf, size_t len) {
    size_t co, cs, p;
    int n = 0, j;
    cd->nmarker = 0; cd->error[0] = 0;
    if (!buf) return cd_fail(cd, "null buffer");
    if (!find_chunk(buf, 0, len, CD_ID_MARKERS, &co, &cs)) return cd_fail(cd, "no 0x34146 chunk");
    for (p = co + 8; cs >= 8 && p + 48 <= co + cs; p += 48) {
        const uint8_t *r = buf + p;
        uint32_t h = rd32(r + 8);
        float x = rdf(r + 16), y = rdf(r + 20), z = rdf(r + 24);
        if (rd32(r + 12) != 0) continue;
        if (!finite_f(x) || !finite_f(y) || !finite_f(z)) continue;
        for (j = 0; j < n; j++) if (cd->marker[j].hash == h) break;
        if (j < n) continue;
        if (n >= CD_MAX_MARKERS) break;
        cd->marker[n].hash = h; cd->marker[n].x = x; cd->marker[n].y = y; cd->marker[n].z = z;
        cd->marker[n].heading = (float)rd16(r + 32) * (6.2831853f / 65536.0f);
        n++;
    }
    cd->nmarker = n;
    if (!n) return cd_fail(cd, "no markers found");
    return n;
}

static uint8_t *read_file(const char *root, const char *rel, size_t *len) {
    char path[1024];
    FILE *f;
    long sz;
    uint8_t *b;
    if (snprintf(path, sizeof path, "%s/%s", root, rel) >= (int)sizeof path) return NULL;
    f = n2_data_fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) || (sz = ftell(f)) <= 0 || (unsigned long)sz > CD_MAX_FILE || fseek(f, 0, SEEK_SET)) {
        fclose(f); return NULL;
    }
    b = (uint8_t *)malloc((size_t)sz);
    if (b && fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); b = NULL; }
    fclose(f);
    if (b) *len = (size_t)sz;
    return b;
}

int cd_load(CareerData *cd, const char *dataroot) {
    static const char *const F[3] = { "GLOBAL/GLOBALB.BUN", "TRACKS/ROUTESL4RA/PathsFreeRoam.bin",
                                      "TRACKS/ROUTESL4RA/TrackPosMarkersFreeRoam.bin" };
    uint8_t *b;
    size_t len = 0;
    int ok;
    memset(cd, 0, sizeof *cd);
    if (!dataroot) return cd_fail(cd, "null dataroot");
    cd->car_region = car_region_from_root(dataroot);
    if (!(b = read_file(dataroot, F[0], &len))) return cd_fail(cd, "cannot read GLOBAL/GLOBALB.BUN");
    ok = cd_parse_globalb(cd, b, len); free(b);
    if (!ok) return 0;
    if (!(b = read_file(dataroot, F[1], &len))) return cd_fail(cd, "cannot read PathsFreeRoam.bin");
    ok = cd_parse_zones(cd, b, len);
    if (ok) cd_parse_barriers(cd, b, len);
    free(b);
    if (!ok) return 0;
    if ((b = read_file(dataroot, F[2], &len))) {   /* markers are optional for the load result */
        cd_parse_markers(cd, b, len); free(b);
        cd->error[0] = 0;
    }
    return 1;
}

int cd_car_type(const CareerData *cd,const char *car)
{
    uint32_t key=cd_hash(car);
    for(int i=0;i<cd->nstock_paint;i++)
        if(cd->stock_paint[i].car==key)return cd->stock_paint[i].type;
    return -1;
}

int cd_find(const CareerData *cd, uint32_t h) {
    int i;
    for (i = 0; i < cd->nrace; i++) if (cd->race[i].name_hash == h) return i;
    return -1;
}
int cd_find_zone(const CareerData *cd, uint32_t h) {
    int i;
    for (i = 0; i < cd->nzone; i++) if (cd->zone[i].hash == h) return i;
    return -1;
}
int cd_find_marker(const CareerData *cd, uint32_t h) {
    int i;
    for (i = 0; i < cd->nmarker; i++) if (cd->marker[i].hash == h) return i;
    return -1;
}
int cd_find_shop(const CareerData *cd, uint32_t h) {
    int i;
    for (i = 0; i < cd->nshop; i++) if (cd->shop[i].hash == h) return i;
    return -1;
}
int cd_find_sms(const CareerData *cd, uint32_t h) {
    int i;
    if (h == 0xFFFFFFFFu) return -1;          /* a record whose name failed to decode hashes as the empty name */
    for (i = 0; i < cd->nsms; i++) if (cd->sms[i].name_hash == h) return i;
    return -1;
}
uint32_t cd_hash_continue(uint32_t h,const char *s) {
    if (!s) return h;
    for (; *s; s++) {
        uint8_t c = (uint8_t)*s;
        if (c >= 'a' && c <= 'z') c = (uint8_t)(c - 32);
        h = h * 33u + c;
    }
    return h;
}

uint32_t cd_hash(const char *s) { return cd_hash_continue(0xffffffffu,s); }

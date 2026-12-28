#include "data_path.h"
#include "preset_car.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PC_CHUNK     0x00030220u
#define PC_CUST_BEGIN 0x48            /* first customisation byte */
#define PC_CUST_END   0x338           /* end of the hashed block; flag words follow to the record end */
#define PC_MAX_FILE   (64u << 20)

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* Same string hash as career_data.c cd_hash(): upper-cased h = h*33 + c from 0xFFFFFFFF. */
static uint32_t phash(const char *s) {
    uint32_t h = 0xFFFFFFFFu;
    for (; *s; s++) { uint8_t c = (uint8_t)*s; if (c >= 'a' && c <= 'z') c = (uint8_t)(c - 32); h = h * 33u + c; }
    return h;
}

static int find_chunk(const uint8_t *buf, size_t off, size_t end, uint32_t id, int depth, size_t *data, size_t *size) {
    while (off <= end && end - off >= 8) {
        uint32_t cid = rd32(buf + off), sz = rd32(buf + off + 4);
        if ((size_t)sz > end - off - 8) return 0;
        if (cid == id || cid == (id | 0x80000000u)) { *data = off + 8; *size = sz; return 1; }
        if ((cid & 0x80000000u) && depth < 3 && find_chunk(buf, off + 8, off + 8 + sz, id, depth + 1, data, size)) return 1;
        off += 8 + (size_t)sz;
    }
    return 0;
}

static int token_ok(const char *s) {
    if (!s[0]) return 0;
    for (; *s; s++)
        if (!((*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') || *s == '_')) return 0;
    return 1;
}
static int fixed_tok(const uint8_t *p, char *out) {     /* 32-byte NUL-padded token; 0 if not a token */
    size_t i;
    for (i = 0; i < 32 && p[i]; i++) out[i] = (char)p[i];
    if (i == 32) return 0;
    out[i] = 0;
    for (i++; i < 32; i++) if (p[i]) return 0;
    return token_ok(out);
}

/* Slot roles. Offsets are record offsets; evidence per slot is in docs/parity/PRESET-CARS.md. */
static void role_of(int off, char *r, size_t cap) {
    static const struct { int off; const char *name; } T[] = {
        { 72, "version" }, { 80, "front_bumper" }, { 84, "rear_bumper" }, { 88, "mirror_left" }, { 92, "mirror_right" },
        { 96, "body_stock" }, { 100, "body_wide" }, { 104, "roof" }, { 112, "hood" }, { 116, "trunk" }, { 120, "skirt" },
        { 124, "spoiler" }, { 128, "engine_cover" }, { 132, "headlight" }, { 136, "taillight" }, { 140, "exhaust" },
        { 144, "door_left" }, { 148, "door_right" }, { 152, "door_panel_left" }, { 156, "door_panel_right" },
        { 160, "door_sill_left" }, { 164, "door_sill_right" }, { 176, "hood_under" }, { 180, "trunk_under" },
        { 184, "brake_front" }, { 188, "brake_rear" }, { 192, "wheel_front" }, { 196, "wheel_rear" },
        { 208, "license_plate" }, { 212, "trunk_audio" }, { 328, "paint_body" }, { 332, "vinyl_design_1" },
        { 336, "vinyl_design_2" }, { 340, "vinyl_design_3" }, { 344, "vinyl_design_4" }, { 348, "paint_hose" },
        { 352, "paint_aux" }, { 356, "paint_caliper" }, { 360, "paint_muffler" }, { 368, "paint_rim_a" },
        { 372, "paint_rim_b" }, { 688, "window_tint" }, { 692, "neon_0" }, { 696, "neon_1" }, { 700, "neon_2" },
        { 704, "neon_3" }, { 708, "cabin_neon" }, { 712, "interior_colour" }, { 716, "door_style" },
        { 728, "gauge_style" }, { 732, "gauge_colour_0" }, { 736, "gauge_colour_1" }, { 740, "gauge_colour_2" },
        { 752, "car_cv" }, { 0, NULL }
    };
    int i;
    r[0] = 0;
    for (i = 0; T[i].name; i++) if (T[i].off == off) { snprintf(r, cap, "%s", T[i].name); return; }
    if (off >= 216 && off <= 260) snprintf(r, cap, "audio_comp_%d", (off - 216) / 4);
    else if (off >= 264 && off <= 324) snprintf(r, cap, "decal_%d", (off - 264) / 4);
    else if (off >= 384 && off < 448) snprintf(r, cap, "vinyl%d_colour_%d", (off - 384) / 16 + 1, (off - 384) % 16 / 4);
    else if (off >= 756) snprintf(r, cap, "flag_%d", off);
}

static int parse_rows(const uint8_t *buf, size_t len, size_t *co, size_t *n) {
    size_t cs;
    if (!buf || len < 16) return 0;
    if (!find_chunk(buf, 0, len, PC_CHUNK, 0, co, &cs) || cs < PC_RECORD_BYTES) return 0;
    *n = cs / PC_RECORD_BYTES;
    return 1;
}

int pc_parse(const uint8_t *buf, size_t len, const char *preset_name, PresetCar *out) {
    size_t co, n, i;
    if (!out) return 0;
    memset(out, 0, sizeof *out);
    out->widebody = -1;
    if (!preset_name || !preset_name[0] || !parse_rows(buf, len, &co, &n)) return 0;
    for (i = 0; i < n; i++) {
        const uint8_t *r = buf + co + i * PC_RECORD_BYTES;
        char car[32], nm[32];
        int off;
        if (!fixed_tok(r + 0x08, car) || !fixed_tok(r + 0x28, nm)) return 0;        /* a damaged table is rejected whole */
        if (phash(nm) != phash(preset_name)) continue;
        memcpy(out->car, car, sizeof out->car); memcpy(out->preset, nm, sizeof out->preset);
        out->row = (int)i;
        for (off = 0x48; off + 4 <= PC_RECORD_BYTES; off += 4) {
            uint32_t w = rd32(r + off);
            if (!w || out->nslot >= PC_MAX_SLOT) continue;
            if (off >= PC_CUST_END && off < 756) continue;                  /* gap between the hash block and the flag words */
            out->slot[out->nslot].off = off; out->slot[out->nslot].hash = w;
            role_of(off, out->slot[out->nslot].role, sizeof out->slot[0].role);
            out->nslot++;
        }
        return 1;
    }
    return 0;
}

int pc_list(const char *dataroot, char names[][32], int max) {
    char path[1024];
    FILE *f;
    long sz;
    uint8_t *b;
    size_t co, n, i, got = 0;
    int cnt = 0;
    if (!dataroot || !names || max <= 0 || snprintf(path, sizeof path, "%s/GLOBAL/GLOBALB.BUN", dataroot) >= (int)sizeof path) return 0;
    if (!(f = n2_data_fopen(path, "rb"))) return 0;
    if (fseek(f, 0, SEEK_END) || (sz = ftell(f)) <= 0 || (unsigned long)sz > PC_MAX_FILE || fseek(f, 0, SEEK_SET)) { fclose(f); return 0; }
    b = (uint8_t *)malloc((size_t)sz);
    if (b) got = fread(b, 1, (size_t)sz, f);
    fclose(f);
    if (!b || got != (size_t)sz || !parse_rows(b, (size_t)sz, &co, &n)) { free(b); return 0; }
    for (i = 0; i < n && cnt < max; i++) {
        char car[32];
        const uint8_t *r = b + co + i * PC_RECORD_BYTES;
        if (!fixed_tok(r + 0x08, car) || !fixed_tok(r + 0x28, names[cnt])) { cnt = 0; break; }
        cnt++;
    }
    free(b);
    return cnt;
}

/* ---- name resolution ---- */
typedef struct { uint32_t h; int slot; } Want;
static int want_cmp(const void *a, const void *b) {
    uint32_t x = ((const Want *)a)->h, y = ((const Want *)b)->h;
    return x < y ? -1 : x > y;
}
static void name_slot(PresetCar *pc, const Want *w, int nw, uint32_t h, const char *s) {
    Want key; const Want *hit;
    key.h = h; key.slot = 0;
    hit = (const Want *)bsearch(&key, w, (size_t)nw, sizeof *w, want_cmp);
    if (!hit) return;
    /* the sorted array may hold equal hashes from different slots; walk back to the first */
    {
        int i = (int)(hit - w);
        while (i > 0 && w[i - 1].h == h) i--;
        for (; i < nw && w[i].h == h; i++)
            if (!pc->slot[w[i].slot].name[0]) snprintf(pc->slot[w[i].slot].name, PC_NAME_LEN, "%s", s);
    }
}
static void scan_file(PresetCar *pc, const Want *w, int nw, const char *root, const char *rel) {
    char path[1024];
    FILE *f;
    long sz;
    uint8_t *b;
    size_t i, got = 0;
    if (snprintf(path, sizeof path, "%s/%s", root, rel) >= (int)sizeof path) return;
    if (!(f = n2_data_fopen(path, "rb"))) return;
    if (fseek(f, 0, SEEK_END) || (sz = ftell(f)) <= 0 || (unsigned long)sz > PC_MAX_FILE || fseek(f, 0, SEEK_SET)) { fclose(f); return; }
    b = (uint8_t *)malloc((size_t)sz);
    if (b) got = fread(b, 1, (size_t)sz, f);
    fclose(f);
    if (!b || got != (size_t)sz) { free(b); return; }
    for (i = 0; i < (size_t)sz;) {
        size_t s = i;
        uint32_t h = 0xFFFFFFFFu;
        while (i < (size_t)sz && ((b[i] >= 'A' && b[i] <= 'Z') || (b[i] >= 'a' && b[i] <= 'z') || (b[i] >= '0' && b[i] <= '9') || b[i] == '_')) {
            uint8_t c = b[i]; if (c >= 'a' && c <= 'z') c = (uint8_t)(c - 32);
            h = h * 33u + c; i++;
        }
        if (i - s >= 3 && i - s < PC_NAME_LEN) {
            char tok[PC_NAME_LEN];
            memcpy(tok, b + s, i - s); tok[i - s] = 0;
            name_slot(pc, w, nw, h, tok);
        }
        if (i == s) i++;
    }
    free(b);
}
/* Names built from the naming patterns seen in the data: part names are not all stored as strings. */
static void gen_names(PresetCar *pc, const Want *w, int nw) {
    static const char *const kitpart[] = { "BODY", "FRONT_BUMPER", "REAR_BUMPER", "LEFT_SIDE_MIRROR", "RIGHT_SIDE_MIRROR", "HOOD",
        "TRUNK", "SKIRT", "ENGINE", "HEADLIGHT", "BRAKELIGHT", "EXHAUST", "DOOR_LEFT", "DOOR_RIGHT", "DOOR_PANEL_LEFT",
        "DOOR_PANEL_RIGHT", "DOOR_SILL_LEFT", "DOOR_SILL_RIGHT", "HOOD_UNDER", "TRUNK_UNDER", "FRONT_BRAKE", "REAR_BRAKE",
        "TRUNK_AUDIO", NULL };
    static const char *const stylepart[] = { "HOOD", "HEADLIGHT", "BRAKELIGHT", "ENGINE", NULL };
    static const char *const bare[] = { "SPOILER_STYLE", "ROOF_STYLE", "BRAKE_STYLE", "LICENSE_PLATE_STYLE", "ROOFSCOOP_STYLE", NULL };
    char n[PC_NAME_LEN];
    int i, p, k;
    for (i = 0; i < 40; i++) {
        for (p = 0; kitpart[p]; p++) {
            snprintf(n, sizeof n, "%s_KIT%02d_%s", pc->car, i, kitpart[p]); name_slot(pc, w, nw, phash(n), n);
            snprintf(n, sizeof n, "%s_KITW%02d_%s", pc->car, i, kitpart[p]); name_slot(pc, w, nw, phash(n), n);
        }
        for (p = 0; stylepart[p]; p++) {
            snprintf(n, sizeof n, "%s_STYLE%02d_%s", pc->car, i, stylepart[p]); name_slot(pc, w, nw, phash(n), n);
        }
    }
    for (k = 0; bare[k]; k++)
        for (i = 0; i < 100; i++) { snprintf(n, sizeof n, "%s%02d", bare[k], i); name_slot(pc, w, nw, phash(n), n); }
    snprintf(n, sizeof n, "%s_CV", pc->car); name_slot(pc, w, nw, phash(n), n);
}

/* number after `tag` in name (tag = "_KIT", "_STYLE", "_KITW"), -1 when absent; "_KITW" is not matched by "_KIT" */
static int num_after(const char *name, const char *tag) {
    const char *p = strstr(name, tag);
    size_t tl = strlen(tag);
    if (!p || p[tl] < '0' || p[tl] > '9') return -1;
    return atoi(p + tl);
}
static const char *slot_name(const PresetCar *pc, int off) {
    int i;
    for (i = 0; i < pc->nslot; i++) if (pc->slot[i].off == off) return pc->slot[i].name;
    return "";
}
static uint32_t slot_hash(const PresetCar *pc, int off) {
    int i;
    for (i = 0; i < pc->nslot; i++) if (pc->slot[i].off == off) return pc->slot[i].hash;
    return 0;
}

void pc_runtime_config(const PresetCar *pc, N2CarConfig *out) {
    *out = pc->cfg;
    if (out->body_kit > 0) out->body_kit--;
    int spoiler = out->spoiler_style;
    out->spoiler_style = 0;
    if (spoiler >= 101) out->parts[N2_PART_SPOILER] = 1000 + spoiler - 101;
    out->widebody = pc->widebody >= 0 ? pc->widebody + 1 : 0;
    if (out->hood_style >= 101 && !out->parts[N2_PART_HOOD])
        out->parts[N2_PART_HOOD] = out->hood_style;
    out->hood_style = 0;
    int scoop = out->parts[N2_PART_SCOOP];
    if (scoop >= 101 && scoop <= 200) {
        const char *roof = slot_name(pc, 104);
        int variant = strstr(roof, "_DUAL") ? 1 : strstr(roof, "_OFFSET") ? 2 : 0;
        out->parts[N2_PART_SCOOP] = 5000 + variant * 100 + scoop - 101;
    }
}

static void map_look(PresetCar *pc) {
    int kit = num_after(slot_name(pc, 80), "_KIT"), v, c;
    const char *s;
    memset(&pc->cfg, 0, sizeof pc->cfg);
    pc->cfg.body_kit = kit >= 0 ? 1 + kit : 0;
    /* kit parts that differ from the front bumper's kit become explicit overrides */
    v = num_after(slot_name(pc, 84), "_KIT"); if (v >= 0 && v != kit) pc->cfg.parts[N2_PART_REAR] = 1 + v;
    v = num_after(slot_name(pc, 120), "_KIT"); if (v >= 0 && v != kit) pc->cfg.parts[N2_PART_SKIRT] = 1 + v;
    v = num_after(slot_name(pc, 140), "_KIT"); if (v >= 0 && v != kit && v != 0) pc->cfg.parts[N2_PART_EXHAUST] = 1 + v;
    v = num_after(slot_name(pc, 112), "_STYLE"); if (v >= 0) pc->cfg.hood_style = 101 + v;
    v = num_after(slot_name(pc, 124), "SPOILER_STYLE"); if (v >= 0) pc->cfg.spoiler_style = 101 + v;
    v = num_after(slot_name(pc, 104), "ROOF_STYLE"); if (v > 0) pc->cfg.parts[N2_PART_SCOOP] = 101 + v;     /* style 00 = plain roof */
    v = num_after(slot_name(pc, 132), "_STYLE"); if (v >= 0) pc->cfg.parts[N2_PART_HEADLIGHT] = 101 + v;
    v = num_after(slot_name(pc, 136), "_STYLE"); if (v >= 0) pc->cfg.parts[N2_PART_TAILLIGHT] = 101 + v;
    v = num_after(slot_name(pc, 128), "_STYLE"); if (v >= 0) pc->cfg.parts[N2_PART_ENGINE] = 101 + v;
    /* GLOBAL 0x34604 records: Twister carbon hood, Ace tip, CP-FTune R. */
    if (slot_hash(pc, 112) == 0x117e4a59u) {
        pc->cfg.parts[N2_PART_HOOD] = 108;
        pc->cfg.showroom_carbon |= 1u << N2_PART_HOOD;
    }
    if (slot_hash(pc, 140) == 0x5306e1a1u) pc->cfg.parts[N2_PART_EXHAUST] = 4008;
    pc->rim_brand[0] = 0; pc->rim_style = 0;
    if (slot_hash(pc, 192) == 0x025f1121u && slot_hash(pc, 196) == 0x025f1121u) {
        snprintf(pc->rim_brand, sizeof pc->rim_brand, "RACINGHART");
        pc->rim_style = 7;
    }
    memset(pc->paint, 0, sizeof pc->paint);
    pc->paint[0] = slot_hash(pc, 328); pc->paint[1] = slot_hash(pc, 368); pc->paint[2] = slot_hash(pc, 356); pc->paint[3] = slot_hash(pc, 360);
    pc->paint_hose = slot_hash(pc, 348); pc->paint_aux = slot_hash(pc, 352);
    memset(pc->vinyl, 0, sizeof pc->vinyl);
    for (v = 0; v < CR_VINYL_LAYERS; v++) {
        pc->vinyl[v].design = slot_hash(pc, 332 + 4 * v);
        if (!pc->vinyl[v].design) continue;
        for (c = 0; c < CR_VINYL_COLORS; c++) pc->vinyl[v].colour[c] = slot_hash(pc, 384 + 16 * v + 4 * c);
    }
    pc->widebody = -1;
    s = slot_name(pc, 100); v = num_after(s, "_KITW"); if (v >= 0) pc->widebody = v;
    pc->plate_style = num_after(slot_name(pc, 208), "LICENSE_PLATE_STYLE");
    pc->hood_decal = slot_hash(pc, 284) != 0;
    pc->tint = slot_hash(pc, 688);
    /* The neon slots carry a design name (NEON_<style>), not a colour key, and the retail
     * lighting model for the under-car pool is unknown; DDAY_PLAYER_CAR asks for NEON_NONE
     * in all four, so nothing is rendered and no colour is invented here. */
    for (v = 0; v < 4; v++) pc->neon[v] = slot_hash(pc, 692 + 4 * v);
    pc->cabin_neon = slot_hash(pc, 708);
}

void pc_resolve(const char *dataroot, PresetCar *pc) {
    Want w[PC_MAX_SLOT];
    char rel[96];
    int i;
    if (!pc) return;
    for (i = 0; i < pc->nslot; i++) { w[i].h = pc->slot[i].hash; w[i].slot = i; pc->slot[i].name[0] = 0; }
    qsort(w, (size_t)pc->nslot, sizeof w[0], want_cmp);
    if (pc->nslot > 0 && dataroot) {
        gen_names(pc, w, pc->nslot);
        scan_file(pc, w, pc->nslot, dataroot, "GLOBAL/GLOBALB.BUN");
        snprintf(rel, sizeof rel, "CARS/%s/GEOMETRY.BIN", pc->car); scan_file(pc, w, pc->nslot, dataroot, rel);
        scan_file(pc, w, pc->nslot, dataroot, "LANGUAGES/Labels.bin");
        scan_file(pc, w, pc->nslot, dataroot, "speed2.exe");
    }
    map_look(pc);
}

int pc_load(const char *dataroot, const char *preset_name, PresetCar *out) {
    char path[1024];
    FILE *f;
    long sz;
    uint8_t *b;
    size_t got = 0;
    int ok;
    if (!out) return 0;
    memset(out, 0, sizeof *out);
    out->widebody = -1;
    if (!dataroot || !preset_name || snprintf(path, sizeof path, "%s/GLOBAL/GLOBALB.BUN", dataroot) >= (int)sizeof path) return 0;
    if (!(f = n2_data_fopen(path, "rb"))) return 0;
    if (fseek(f, 0, SEEK_END) || (sz = ftell(f)) <= 0 || (unsigned long)sz > PC_MAX_FILE || fseek(f, 0, SEEK_SET)) { fclose(f); return 0; }
    b = (uint8_t *)malloc((size_t)sz);
    if (b) got = fread(b, 1, (size_t)sz, f);
    fclose(f);
    if (!b || got != (size_t)sz) { free(b); return 0; }
    ok = pc_parse(b, (size_t)sz, preset_name, out);
    free(b);
    if (ok) pc_resolve(dataroot, out);
    return ok;
}

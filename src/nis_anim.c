#include "nis_anim.h"
#include "nis_bank.h"
#include <math.h>
#include <limits.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t r32(const unsigned char *p) { return p[0] | p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t r16(const unsigned char *p) { return (uint16_t)(p[0] | p[1] << 8); }
static float rf(const unsigned char *p) { uint32_t u = r32(p); float f; memcpy(&f, &u, 4); return f; }

/* One relocated bank: a .data copy plus the bank symbol's offset. .rel.data entries are R_MIPS_32 (type 2):
 * *P = S + A, S = the symbol's value when it is defined in .data (else 0); results are .data offsets. */
typedef NisBank Bank;

static int in(const Bank *b, uint32_t off, size_t len) { return off <= b->size && len <= b->size - off; }

int nis_bank_open(const unsigned char *p, size_t n, const char *prefix, NisBank *b, char *name, size_t name_cap) {
    size_t e = 0;
    if (n >= 4 && !memcmp(p, "\x7f" "ELF", 4)) e = 0;
    else if (n >= 12 && !memcmp(p + 8, "\x7f" "ELF", 4)) e = 8;     /* 8 bytes of 0x11 filler */
    else return 0;
    const unsigned char *h = p + e; size_t hn = n - e;
    if (hn < 0x34) return 0;
    uint32_t shoff = r32(h + 0x20); uint16_t shnum = r16(h + 0x30), shstrndx = r16(h + 0x32);
    if (shnum == 0 || shnum > 64 || shstrndx >= shnum || shoff > hn || (size_t)shnum * 40 > hn - shoff) return 0;
    const unsigned char *sh = h + shoff;
    uint32_t stro = r32(sh + shstrndx * 40 + 16), strsz = r32(sh + shstrndx * 40 + 20);
    if (stro > hn || strsz > hn - stro) return 0;
    int data = -1, symtab = -1, strtab = -1, rel = -1;
    for (int i = 0; i < shnum; i++) {
        uint32_t nm = r32(sh + i * 40);
        if (nm >= strsz) continue;
        const char *s = (const char *)h + stro + nm;
        size_t room = strsz - nm;
        if (!memchr(s, 0, room)) continue;
        if (!strcmp(s, ".rel.data")) rel = i;
        else if (!strcmp(s, ".data")) data = i; else if (!strcmp(s, ".symtab")) symtab = i; else if (!strcmp(s, ".strtab")) strtab = i;
    }
    if (data < 0 || symtab < 0 || strtab < 0) return 0;
    uint32_t doff = r32(sh + data * 40 + 16), dsz = r32(sh + data * 40 + 20);
    uint32_t so = r32(sh + symtab * 40 + 16), ssz = r32(sh + symtab * 40 + 20);
    uint32_t to = r32(sh + strtab * 40 + 16), tsz = r32(sh + strtab * 40 + 20);
    if (doff > hn || dsz > hn - doff || so > hn || ssz > hn - so || to > hn || tsz > hn - to) return 0;
    unsigned char *copy = malloc(dsz ? dsz : 1);
    if (!copy) return 0;
    memcpy(copy, h + doff, dsz);
    if (rel >= 0) {
        uint32_t ro = r32(sh + rel * 40 + 16), rsz = r32(sh + rel * 40 + 20);
        if (ro > hn || rsz > hn - ro) { free(copy); return 0; }
        for (uint32_t i = 0; i + 8 <= rsz; i += 8) {
            uint32_t off = r32(h + ro + i), info = r32(h + ro + i + 4), si = info >> 8, S = 0;
            if ((info & 0xff) != 2 || off > dsz || dsz - off < 4) { free(copy); return 0; }
            if ((size_t)si * 16 + 16 <= ssz && r16(h + so + si * 16 + 14) == (uint16_t)data) S = r32(h + so + si * 16 + 4);
            uint32_t v = r32(copy + off) + S;
            copy[off] = (unsigned char)v; copy[off + 1] = (unsigned char)(v >> 8);
            copy[off + 2] = (unsigned char)(v >> 16); copy[off + 3] = (unsigned char)(v >> 24);
        }
    }
    for (uint32_t i = 0; i + 16 <= ssz; i += 16) {
        uint32_t nm = r32(h + so + i), val = r32(h + so + i + 4);
        if (nm >= tsz) continue;
        const char *s = (const char *)h + to + nm;
        if (!memchr(s, 0, tsz - nm)) continue;
        if (!strncmp(s, prefix, strlen(prefix))) {
            b->data = copy; b->size = dsz; b->bank = val;
            if (name) snprintf(name, name_cap, "%s", s + strlen(prefix));
            if (in(b, val, 0x18)) return 1;
            break;
        }
    }
    free(copy);
    return 0;
}

static int open_bank(const unsigned char *p, size_t n, Bank *b) {
    return nis_bank_open(p, n, "__AnimationBank:::", b, NULL, 0);
}

/* Finds the anim named `name`; returns its .data offset or UINT32_MAX. */
static uint32_t find_anim(const Bank *b, const char *name) {
    uint32_t cnt = r32(b->data + b->bank + 4), arr = r32(b->data + b->bank + 0x10), nms = r32(b->data + b->bank + 0x14);
    if (cnt > 4096 || !in(b, arr, (size_t)cnt * 4) || !in(b, nms, (size_t)cnt * 4)) return UINT32_MAX;
    for (uint32_t k = 0; k < cnt; k++) {
        uint32_t np = r32(b->data + nms + 4 * k);
        if (np >= b->size) continue;
        const char *s = (const char *)b->data + np;
        size_t len = strlen(name);
        if (b->size - np > len && !memcmp(s, name, len) && s[len] == 0) return r32(b->data + arr + 4 * k);
    }
    return UINT32_MAX;
}

/* Decodes a delta channel (or a type 0x0f compound with one child) into keys[k][0..ncomp). */
static int decode(const Bank *b, uint32_t ap, int want_type, int ncomp_want, float *keys, int stride, int *nkeys) {
    if (!in(b, ap, 0x10)) return 0;
    if (r16(b->data + ap) == 0x0f) {                      /* compound: u16 nchild at +8, child at +0xc */
        if (r16(b->data + ap + 8) != 1) return 0;
        ap = r32(b->data + ap + 0xc);                      /* the single child's offset */
        if (!in(b, ap, 0x10)) return 0;
    }
    if (r16(b->data + ap) != want_type) return 0;
    uint32_t qp = r32(b->data + ap + 4); int n = r16(b->data + ap + 8);
    if (n < 1 || n > NIS_CAR_MAX_KEYS || !in(b, qp, 4)) return 0;
    int nc = r16(b->data + qp), bits = b->data[qp + 2];
    if (nc != ncomp_want || (bits != 16 && bits != 8 && bits != 4) || !in(b, qp + 4, (size_t)nc * 12)) return 0;
    size_t row = bits == 16 ? (size_t)nc * 2 : bits == 8 ? (size_t)nc : (size_t)(nc + 1) / 2;
    uint32_t kb = qp + 4 + (uint32_t)nc * 12;
    if (!in(b, kb, row * (size_t)(n - 1))) return 0;
    for (int c = 0; c < nc; c++) keys[c] = rf(b->data + qp + 4 + c * 12 + 8);
    for (int k = 0; k + 1 < n; k++) {
        const unsigned char *r = b->data + kb + row * (size_t)k;
        for (int c = 0; c < nc; c++) {
            unsigned code = bits == 16 ? r16(r + 2 * c) : bits == 8 ? r[c] : (unsigned)(r[c >> 1] >> (4 * (c & 1))) & 15u;
            float dmin = rf(b->data + qp + 4 + c * 12), dscale = rf(b->data + qp + 4 + c * 12 + 4);
            float v = keys[k * stride + c] + dmin + dscale * (float)code;
            if (!isfinite(v)) return 0;
            keys[(k + 1) * stride + c] = v;
        }
    }
    *nkeys = n;
    return 1;
}

static int scene_frames(const unsigned char *p, size_t n, int depth) {
    if (depth > 16) return 0;
    for (size_t at = 0; at + 8 <= n;) {
        uint32_t tag = r32(p + at), size = r32(p + at + 4); at += 8;
        if (size > n - at) return 0;
        if (tag == 0x00037030 && size >= 0x34) { uint32_t f = r32(p + at + 0x28); return f > 0 && f < 18000 ? (int)f : 0; }
        if (tag & 0x80000000u) { int f = scene_frames(p + at, size, depth + 1); if (f) return f; }
        at += size;
    }
    return 0;
}

int nis_car_path_load(NisCarPath *path, const unsigned char *bun, size_t size, int car) {
    char tn[32], qn[32];
    if (!path || !bun) return 0;
    memset(path, 0, sizeof *path);
    snprintf(tn, sizeof tn, "ZPM_Car%d_t", car); snprintf(qn, sizeof qn, "ZPM_Car%d_q", car);
    int got_t = 0, got_q = 0, nt = 0, nq = 0;
    for (size_t at = 0; at + 8 <= size;) {
        uint32_t tag = r32(bun + at), sz = r32(bun + at + 4); at += 8;
        if (sz > size - at) return 0;
        Bank b;
        if (tag == 0x00e34010 && open_bank(bun + at, sz, &b)) {
            uint32_t a;
            if (!got_t && (a = find_anim(&b, tn)) != UINT32_MAX) got_t = decode(&b, a, 0x0a, 3, &path->t[0][0], 3, &nt);
            if (!got_q && (a = find_anim(&b, qn)) != UINT32_MAX) got_q = decode(&b, a, 0x0b, 4, &path->q[0][0], 4, &nq);
            free(b.data);
        }
        at += sz;
    }
    path->frames = scene_frames(bun, size, 0);
    if (!got_t || !got_q || nt != nq || !path->frames) { memset(path, 0, sizeof *path); return 0; }
    path->nkeys = nt;
    return 1;
}

void nis_car_path_sample(const NisCarPath *p, int tick, float pos[3], float *yaw) {
    if (!p || p->nkeys < 1) { pos[0] = pos[1] = pos[2] = 0; *yaw = 0; return; }
    float kt = tick < 0 ? 0.0f : (float)tick * 0.25f;          /* 60 Hz tick -> frame/2 at 30 frames/s */
    int i = (int)floorf(kt); float u = kt - (float)i;
    if (i >= p->nkeys - 1) { i = p->nkeys - 1; u = 0; }
    int j = i + 1 < p->nkeys ? i + 1 : i;
    float q[4];
    for (int c = 0; c < 3; c++) pos[c] = p->t[i][c] + (p->t[j][c] - p->t[i][c]) * u;
    for (int c = 0; c < 4; c++) q[c] = p->q[i][c] + (p->q[j][c] - p->q[i][c]) * u;   /* retail lerps without renormalising */
    /* yaw about +z of quaternion (x, y, z, w) */
    *yaw = atan2f(2.0f * (q[3] * q[2] + q[0] * q[1]), 1.0f - 2.0f * (q[1] * q[1] + q[2] * q[2]));
}

/* ---- event tracks ---- */
#include <ctype.h>
#include <string.h>
static const char *nis_ev_tok(const char *p, const char *e, char *out, size_t cap) {
    size_t n = 0;
    while (p < e && (*p == ' ' || *p == '\t')) p++;
    while (p < e && !isspace((unsigned char)*p)) {
        if (n + 1 >= cap || !*p) { out[0] = 0; return e; }
        out[n++] = *p++;
    }
    out[n] = 0; return p;
}
static int nis_ev_float(const char *s, float *out) {
    char *end; float value = strtof(s, &end);
    if (end == s || (*end && !(*end == 'f' && !end[1])) || !isfinite(value)) return 0;
    *out = value; return 1;
}
static int nis_ev_car(const char *s, int *out) {
    char *end; errno = 0;
    long value = strtol(s, &end, 10);
    if (errno == ERANGE || end == s || *end || value < 1 || value > NIS_SCENE_CARS) return 0;
    *out = (int)value; return 1;
}
static int nis_ev_int(const char *s, int *out) {
    char *end; errno = 0;
    long value = strtol(s, &end, 10);
    if (errno == ERANGE || end == s || *end || value < INT_MIN || value > INT_MAX) return 0;
    *out=(int)value; return 1;
}
int nis_events_parse(NisEventTrack *t, const char *text, size_t size) {
    if (size && !text[size-1]) size--;  /* A caller may include the terminator. */
    const char *p = text, *end = text + size;
    t->n = 0;
    while (p < end) {
        const char *le = memchr(p, '\n', (size_t)(end - p)); if (!le) le = end;
        char tok[7][48]; const char *q = p; int nt = 0;
        while (nt < 7) { q = nis_ev_tok(q, le, tok[nt], sizeof tok[nt]); if (!tok[nt][0]) break; nt++; }
        if (nt >= 3 && !strcmp(tok[0], "EVENT:") && t->n < NIS_MAX_EVENTS) {
            NisEvent ev; memset(&ev, 0, sizeof ev);
            if (!nis_ev_float(tok[1], &ev.frame) || ev.frame < 0 || (double)ev.frame * 2 > INT_MAX) {
                p = le < end ? le + 1 : end;
                continue;
            }
            if (nt >= 6 && !strcmp(tok[2], "WORLD_MESSAGE") && !strcmp(tok[3], "DOOR_POSITION")) {
                if (nis_ev_float(tok[4],&ev.target) && nis_ev_float(tok[5],&ev.duration)) ev.kind = NIS_EV_DOOR;
            } else if (nt >= 6 && !strcmp(tok[2], "CAR_AUDIO_PATTERN")) {
                float param;
                if (nis_ev_car(tok[3],&ev.car) && nis_ev_int(tok[4],&ev.pattern) &&
                    nis_ev_float(tok[5],&param) && (double)param >= INT_MIN && (double)param < (double)INT_MAX+1.0) {
                    ev.param = (int)param;  /* Truncate the authored floating-point argument. */
                    ev.kind = NIS_EV_CAR_AUDIO;
                }
            }
            if (nt >= 5 && !strcmp(tok[2], "SEQ_CAR_NITRO")) {
                if(nis_ev_car(tok[3],&ev.car) && nis_ev_float(tok[4],&ev.value))
                    ev.kind=NIS_EV_NITRO;
            } else if(nt >= 5 && !strcmp(tok[2], "SEQ_CAR_BURNOUT")) {
                if (nis_ev_car(tok[3], &ev.car) && nis_ev_float(tok[4], &ev.value))
                    ev.kind = NIS_EV_BURNOUT;
            } else if (nt >= 7 && !strcmp(tok[2], "CAR_TRIGGER_EFFECT")) {
                if (!strcmp(tok[4], "CARFX_NITRO")) ev.effect = NIS_FX_NITRO;
                else if (!strcmp(tok[4], "CARFX_NOS_BLOWOFF")) ev.effect = NIS_FX_NOS_BLOWOFF;
                if (ev.effect && nis_ev_car(tok[3],&ev.car) && nis_ev_float(tok[5],&ev.value) &&
                    nis_ev_int(tok[6],&ev.param)) ev.kind = NIS_EV_EFFECT;
            } else if (nt >= 6 && (!strcmp(tok[2], "CAR_HYDRAULIC_BOUNCE") ||
                                   !strcmp(tok[2], "CAR_HYDRAULIC_EXTEND"))) {
                static const char *wheel[] = {"CAR_WHEEL_FL", "CAR_WHEEL_FR", "CAR_WHEEL_RL", "CAR_WHEEL_RR"};
                int w; for (w = 0; w < 4 && strcmp(tok[4], wheel[w]); w++);
                ev.wheel = w;
                if (w < 4 && nis_ev_car(tok[3], &ev.car) && nis_ev_float(tok[5], &ev.value))
                    ev.kind = !strcmp(tok[2], "CAR_HYDRAULIC_BOUNCE") ? NIS_EV_HYD_BOUNCE : NIS_EV_HYD_EXTEND;
            } else if (nt >= 5 && (!strcmp(tok[2], "CAR_BURNOUT_ADDITIVE") ||
                                   !strcmp(tok[2], "CAR_BRAKE_LOCK"))) {
                if (nis_ev_car(tok[3], &ev.car) && nis_ev_float(tok[4], &ev.value))
                    ev.kind = !strcmp(tok[2], "CAR_BURNOUT_ADDITIVE") ? NIS_EV_BURNOUT_ADDITIVE : NIS_EV_BRAKE_LOCK;
            } else if (nt >= 5 && !strcmp(tok[2], "SCREEN_FLASH")) {
                if (!strcmp(tok[3], "1") && nis_ev_float(tok[4], &ev.value)) {
                    ev.param = 1; ev.kind = NIS_EV_FLASH;
                }
            }
            if (ev.kind) t->ev[t->n++] = ev;
        }
        p = le < end ? le + 1 : end;
    }
    return t->n;
}

float nis_flash_gain(int ticks) {
    static const float step[6] = { 1, 1, 1, .7f, .3f, .1f };   /* docs/parity/RACE-INTRO.md, "Screen flash" */
    return ticks >= 0 && ticks < 6 ? step[ticks] * (255.0f / 128.0f - 1) : 0;
}
void nis_scene_cues_sample(const NisEventTrack *track, int tick, NisSceneCues *out) {
    float latest[NIS_SCENE_CARS][14], flash = -1;
    memset(out, 0, sizeof *out); out->flash_tick = -1;
    for (int c = 0; c < NIS_SCENE_CARS; c++) for (int k = 0; k < 14; k++) latest[c][k] = -INFINITY;
    if (!track || tick < 0) return;
    for (int i = 0; i < track->n && i < NIS_MAX_EVENTS; i++) {
        const NisEvent *e = &track->ev[i];
        if (!isfinite(e->frame) || e->frame < 0 || (double)e->frame * 2 > INT_MAX) continue;
        if (e->kind == NIS_EV_FLASH) {
            if (e->frame > tick * .5f) continue;
            if (e->frame >= flash) { flash = e->frame; out->flash_tick = e->value > 0 ? (int)(e->frame * 2) : -1; }
            continue;
        }
        if (e->car < 1 || e->car > NIS_SCENE_CARS) continue;
        int c = e->car - 1, field = -1;
        NisSceneCarCues *car = &out->car[c];
        if (e->kind == NIS_EV_NITRO && isfinite(e->value)) {
            float offsets[2] = { 2, 5 }, values[2] = { 2 * e->value, 0 };
            for (int j = 0; j < 2; j++) {
                float when = e->frame + offsets[j];
                if (when <= tick * .5f && when >= latest[c][12]) {
                    latest[c][12] = when; car->nitro = values[j];
                }
            }
            continue;
        }
        if (e->kind == NIS_EV_BURNOUT && isfinite(e->value)) {
            float offsets[7] = { 0, 3, e->value-20, e->value-15, e->value-10, e->value-5, e->value };
            float values[7] = { 5, 10, 10, 8, 6, 3, 0 };
            for (int j = 0; j < 7; j++) {
                float when = e->frame + offsets[j];
                if (when <= tick * .5f && when >= latest[c][10]) {
                    latest[c][10] = when; car->burnout_additive = values[j];
                }
            }
            continue;
        }
        switch (e->kind) {
        case NIS_EV_CAR_AUDIO: field = 0; break;
        case NIS_EV_HYD_BOUNCE: if (e->wheel >= 0 && e->wheel < 4) field = 1 + e->wheel; break;
        case NIS_EV_HYD_EXTEND: if (e->wheel >= 0 && e->wheel < 4) field = 5 + e->wheel; break;
        case NIS_EV_BURNOUT_ADDITIVE: field = 10; break;
        case NIS_EV_BRAKE_LOCK: field = 11; break;
        case NIS_EV_EFFECT:
            field = e->effect == NIS_FX_NITRO ? 12 : e->effect == NIS_FX_NOS_BLOWOFF ? 13 : -1;
            break;
        default: break;
        }
        if (field < 0 || e->frame > tick * .5f || e->frame < latest[c][field]) continue;
        latest[c][field] = e->frame;
        if (field == 0) { car->pattern = (unsigned)e->pattern; car->pattern_tick = (int)(e->frame * 2); }
        else if (field < 5) car->bounce[field-1] = e->value;
        else if (field < 9) car->extend[field-5] = e->value;
        else if (field == 10) car->burnout_additive = e->value;
        else if (field == 11) car->brake_lock = e->value;
        else if (field == 12) car->nitro = e->value;
        else car->blowoff = e->value;
    }
}
static void nis_door_advance(NisDoor *d, float frames) {
    if (d->rate <= 0 || frames <= 0) return;
    float s = d->rate * frames;
    if (d->pos < d->target) { d->pos += s; if (d->pos > d->target) d->pos = d->target; }
    else { d->pos -= s; if (d->pos < d->target) d->pos = d->target; }
}
void nis_door_step(NisDoor *d, const NisEventTrack *t, float prev_frame, float now_frame) {
    float at = prev_frame < 0 ? 0 : prev_frame;        /* motion starts at each event's own frame */
    for (int i = 0; t && i < t->n; i++) {              /* tracks are authored in frame order */
        const NisEvent *e = &t->ev[i];
        if (e->kind != NIS_EV_DOOR || !(e->frame > prev_frame && e->frame <= now_frame)) continue;
        nis_door_advance(d, e->frame - at); at = e->frame;
        d->target = e->target > 0.5f ? 1.0f : 0.0f;
        if (e->duration <= 1e-6f) { d->pos = d->target; d->rate = 0; }
        else d->rate = 1.0f / e->duration;
    }
    nis_door_advance(d, now_frame - at);
}

int nis_shop_seek(NisDoor *door, const NisEventTrack *events, float *door_frame,
                  int *tick, int end_tick) {
    /* 0x43bc30 uses a strict half-second delay on the scene clock. The
     * camera loader reads the same endpoint as the StartCountdown marker. */
    if (!door || !events || !door_frame || !tick || !nis_shop_skip_ready(*tick, end_tick)) return 0;
    float frame = end_tick * 0.5f;
    nis_door_step(door, events, *door_frame, frame);
    *door_frame = frame;
    *tick = end_tick;
    return 1;
}

/* The raw ZAM track header is 32 bytes, or 40 for type 3. The
 * constant-zero translation tracks use type zero and have no sample array. */
static int zam_track(const Bank *bank,uint32_t offset,int width,float *out,int capacity) {
    if(!in(bank,offset,16) || r16(bank->data+offset)!=15 ||
       r16(bank->data+offset+8)!=1)return 0;
    offset=r32(bank->data+offset+12);
    if(!in(bank,offset,16))return 0;
    const unsigned char *p=bank->data+offset;
    unsigned count=r32(p+12);
    if(width==3 && !r32(p+4) && !r32(p+8))return 0;
    unsigned type=r32(p+4), header=type==3?40:32;
    if((type!=2 && type!=3) || r32(p+8)!=(unsigned)width || count<2 ||
       count>(unsigned)capacity || !in(bank,offset,header+count*width*4))return 0;
    for(unsigned i=0;i<count*(unsigned)width;i++) {
        out[i]=rf(p+header+4*i);
        if(!isfinite(out[i]))return 0;
    }
    return (int)count;
}

void car_panel_load(CarPanelAnimation *animation,const unsigned char *data,
                    size_t size,const char *car,int split,int door_style,int widebody,int front_hood) {
    memset(animation,0,sizeof *animation);
    if(!data || !car)return;
    const char *name[]={"HOOD_REG","LEFT_HOOD_SPLIT","RIGHT_HOOD_SPLIT",
                        "TRUNK_REG","LEFT_DOOR_REG","RIGHT_DOOR_REG"};
    int index[]={0,2,3,12,6,9};
    char wide[2][24];
    if(front_hood) {
        name[CAR_HOOD]="HOOD_FRONT";
        index[CAR_HOOD]=1;
    }
    if(split==2) {
        name[CAR_HOOD_LEFT]="BACK_HOOD_SPLIT";
        name[CAR_HOOD_RIGHT]="FRONT_HOOD_SPLIT";
        index[CAR_HOOD_LEFT]=5;
        index[CAR_HOOD_RIGHT]=4;
    }
    if(widebody>=1 && widebody<=4) {
        snprintf(wide[0],sizeof wide[0],"LEFT_DOOR_WIDE%d",widebody);
        snprintf(wide[1],sizeof wide[1],"RIGHT_DOOR_WIDE%d",widebody);
        name[CAR_DOOR_LEFT]=wide[0];
        name[CAR_DOOR_RIGHT]=wide[1];
        index[CAR_DOOR_LEFT]=12+widebody;
        index[CAR_DOOR_RIGHT]=16+widebody;
    } else if(door_style==1 || door_style==2) {
        name[CAR_DOOR_LEFT]=door_style==1?"LEFT_DOOR_SCISSOR":"LEFT_DOOR_SUICIDE";
        name[CAR_DOOR_RIGHT]=door_style==1?"RIGHT_DOOR_SCISSOR":"RIGHT_DOOR_SUICIDE";
        index[CAR_DOOR_LEFT]+=door_style;
        index[CAR_DOOR_RIGHT]+=door_style;
    }
    const unsigned char *pivots=NULL;
    char qname[CAR_PANEL_COUNT][64],tname[CAR_PANEL_COUNT][64];
    for(int i=0;i<CAR_PANEL_COUNT;i++) {
        snprintf(qname[i],sizeof qname[i],"%s_ZAM_%s_q",car,name[i]);
        snprintf(tname[i],sizeof tname[i],"%s_ZAM_%s_t",car,name[i]);
    }
    for(size_t at=0;at+8<=size;) {
        uint32_t tag=r32(data+at), bytes=r32(data+at+4);
        size_t payload=at+8;
        if(bytes>size-payload) {
            memset(animation,0,sizeof *animation);
            return;
        }
        Bank bank;
        if(tag==0xe34010 && open_bank(data+payload,bytes,&bank)) {
            for(int i=0;i<CAR_PANEL_COUNT;i++) {
                uint32_t q=find_anim(&bank,qname[i]);
                if(q==UINT32_MAX)continue;
                CarPanelClip *clip=&animation->clip[i];
                clip->frames=zam_track(&bank,q,4,&clip->q[0][0],64);
                clip->translations=zam_track(&bank,find_anim(&bank,tname[i]),3,&clip->t[0][0],64);
            }
            free(bank.data);
        }
        if(tag==0x37100) {
            /* 0x439d84 aligns to 16, followed by a 16-byte header. */
            size_t start=((payload+15)&~(size_t)15)+16;
            if(start<=payload+bytes && 21*64<=payload+bytes-start)pivots=data+start;
        }
        at=payload+bytes;
    }
    for(int i=0;i<CAR_PANEL_COUNT;i++) {
        CarPanelClip *clip=&animation->clip[i];
        if(!pivots)clip->frames=0;
        else for(int c=0;c<3;c++) {
            clip->pivot[c]=rf(pivots+64*index[i]+48+4*c);
            if(!isfinite(clip->pivot[c]))clip->frames=0;
        }
    }
}

static void zam_sample(const float *keys,int frames,int width,float frame,float *out) {
    frame=fminf(frame,(float)(frames-1));
    int first=(int)frame, next=first+1<frames?first+1:first;
    for(int c=0;c<width;c++) {
        float a=keys[first*width+c],b=keys[next*width+c];
        out[c]=a+(b-a)*(frame-first);
    }
}

int car_panel_step(const CarPanelClip *clip,float *time,int open,float dt,float matrix[16]) {
    if(clip->frames<2)return 0;
    /* 0x434278–0x4343ba uses elapsed FE time and 30 frames per second. */
    *time=fminf((float)(clip->frames-1),fmaxf(0,*time+(open?dt:-dt)*30.f));
    if(*time==0)return 0;
    float q[4],t[3];
    zam_sample(&clip->q[0][0],clip->frames,4,*time,q);
    if(clip->translations)
        zam_sample(&clip->t[0][0],clip->translations,3,*time,t);
    else memcpy(t,clip->pivot,sizeof t);
    float x=q[0],y=q[1],z=q[2],w=q[3];
    const float rotation[16]={
        1-2*(y*y+z*z), 2*(x*y+w*z), 2*(x*z-w*y), 0,
        2*(x*y-w*z), 1-2*(x*x+z*z), 2*(y*z+w*x), 0,
        2*(x*z+w*y), 2*(y*z-w*x), 1-2*(x*x+y*y), 0,
        0,0,0,1
    };
    memcpy(matrix,rotation,sizeof rotation);
    for(int c=0;c<3;c++)
        matrix[12+c]=t[c]-rotation[c]*clip->pivot[0]-
            rotation[4+c]*clip->pivot[1]-rotation[8+c]*clip->pivot[2];
    return 1;
}

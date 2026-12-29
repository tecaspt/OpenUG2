/* Echo of the surroundings on the player's engine (docs/parity/ECHO.md): the effect graphs of SOUND/FXEDIT,
 * the zones and the map that choose one, and the fade between them. Pure; tools/echo_test.c drives it. */
#ifndef OPENUG2_ECHO_H
#define OPENUG2_ECHO_H
#include "asset_chunks.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define ECHO_RATE 44100
#define ECHO_NODES 16
#define ECHO_DELAYS 6
#define ECHO_DELAY_MAX 16384
enum { ECHO_SHOW_SMALL, ECHO_SHOW_BASS, ECHO_SHOW_BASS2, ECHO_GARAGE, ECHO_GARAGE_SMALL, ECHO_TUNNEL, ECHO_TUNNEL_SMALL,
       ECHO_HILLS_CLOSE, ECHO_HILLS, ECHO_CITY_OPEN, ECHO_CITY_DENSE, ECHO_ALLEY, ECHO_PLACES };
static const char *const ECHO_FILE[ECHO_PLACES] = { "Car_Show_Sml", "Car_Show_Bass", "Car_Show_Bass2", "Garage",
    "Garage_Sml", "Simple_Tunnel", "Simple_Tunnel_Sml", "Hills_Close", "Hills", "City_Open", "City_Dense", "Alley" };
/* Level in 1/100 dB, milliseconds to fade out of a place and into it. The original's stand in the program at
 * 0x7f3778 and are read from the player's own copy; these are the project's round values without it. */
typedef struct { int level, out, in; } EchoPlace;
#define ECHO_PLACES_BUILTIN { {-2000,130,70}, {-2000,130,70}, {-2000,130,70}, {-600,130,70}, {-600,130,70}, {0,130,70}, \
    {-300,130,70}, {-2000,130,70}, {-1500,130,70}, {-1500,130,70}, {-1200,130,120}, {-900,130,80} }

/* ---- one effect graph ---- */
enum { ECHO_IN, ECHO_LOWPASS, ECHO_FIR_LOW, ECHO_HIGHPASS, ECHO_FIR_BAND, ECHO_RESONATOR, ECHO_GAIN, ECHO_ALLPASS, ECHO_SUM, ECHO_SPLIT };
typedef struct {
    unsigned char type, lanes, delay;
    signed char from[2];                /* nodes feeding the one or two inputs */
    int length;                         /* samples of an all-pass */
    float k[5];
} EchoNode;
typedef struct { int nodes, delays; EchoNode node[ECHO_NODES]; unsigned char order[ECHO_NODES]; } EchoGraph;
typedef struct { float delay[ECHO_DELAYS][ECHO_DELAY_MAX], past[ECHO_NODES][9]; int at[ECHO_NODES]; } EchoMemory;

static inline int echo_s16(const unsigned char *p) { int v = p[0] << 8 | p[1]; return v > 32767 ? v - 65536 : v; }
static inline uint32_t echo_u32(const unsigned char *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

/* 0x72d567: whole steps of 16 ms, then 16 times the next prime. */
static inline int echo_delay(int ms, int rate) {
    int n = (ms / 16) * rate / 1000;
    if (n < 3) n = 3;
    for (;; n++) { int d = 2; while (d * d <= n && n % d) d++; if (d * d > n) return 16 * n; }
}
static inline int echo_node_read(EchoNode *n, const unsigned char *p, int rate) {
    const float pi = 3.14159265f, fs = (float)rate;
    int a = echo_s16(p + 2);
    n->type = p[0]; n->lanes = p[1];
    if (n->type == ECHO_IN || n->type == ECHO_SUM || n->type == ECHO_SPLIT) return 1;
    if (n->type == ECHO_GAIN) { n->k[0] = (float)a / 256; return 1; }
    if (n->type == ECHO_HIGHPASS) {
        float fc = fminf(2.0f * (float)a / fs, .8f), sum;
        if (a <= 0) return 0;
        for (int k = 0; k < 5; k++) {
            float s = k ? sinf((float)k * pi * fc) / ((float)k * pi) : fc;
            n->k[k] = -s * (.54f - .46f * cosf((float)(4 - k) * pi / 4));
        }
        n->k[0] += 1;
        sum = fabsf(n->k[0] + 2 * (n->k[2] + n->k[4] - n->k[1] - n->k[3]));
        if (!(sum > 1e-3f)) return 0;
        for (int k = 0; k < 5; k++) n->k[k] /= sum;
        return 1;
    }
    int b = echo_s16(p + 4), c = echo_s16(p + 6);
    if (n->type == ECHO_LOWPASS) {
        float w = 2.0f * (float)b / fs, g = (float)c / 256;
        n->k[0] = w * g; n->k[1] = (1 - w) * g;
        return b > 0 && fabsf(n->k[1]) < 1;
    }
    if (n->type == ECHO_ALLPASS) {
        n->k[0] = (float)(a >> 1) / 127; n->length = echo_delay(b, rate);
        return b >= 0 && a >= 0 && n->k[0] < 1 && n->length <= ECHO_DELAY_MAX;
    }
    if (n->type == ECHO_RESONATOR) {
        /* the series below is the program's own short stand-in for sqrt(1 + z) */
        static const float m[6] = {-.25f, -.5f, -.625f, -.7f, -.75f, -.7857f};
        float r = 1 - pi * (float)b / fs, u = 2 * r / (1 + r*r) * cosf(2 * pi * (float)a / fs), z = -u*u, t = z / 2, s = 1 + t;
        for (int i = 0; i < 6; i++) { t *= z * m[i]; s += t; }
        n->k[0] = s * (1 - r*r) * (float)c / 256; n->k[1] = 2 * r * u; n->k[2] = -r*r;
        return a > 0 && b > 0 && 2 * a < rate && r > 0;
    }
    return 0;
}
/* Reads the graph for stereo output. 0 when the file is damaged or holds a node no installed file has. */
static inline int echo_graph_read(const unsigned char *d, size_t len, int rate, EchoGraph *g) {
    static const unsigned char size[10] = {4,8,4,4,8,8,4,8,4,4};
    memset(g, 0, sizeof *g);
    if (len < 0x38 || d[0] != 'F' || d[1] != 'X' || echo_u32(d + 4) != len) return 0;
    size_t at = 0x38;
    for (int slot = 0; slot < 2; slot++) {
        uint32_t nodes = echo_u32(d + 8 + 4*slot), edges = echo_u32(d + 0x20 + 4*slot);
        if (nodes > ECHO_NODES || edges > 32) return 0;
        for (uint32_t i = 0; i < nodes; i++) {
            if (at + 4 > len || d[at] > 9 || at + size[d[at]] > len) return 0;
            if (slot == 1) {
                EchoNode *n = &g->node[i];
                if (!echo_node_read(n, d + at, rate)) return 0;
                n->from[0] = n->from[1] = -1;
                if (n->type == ECHO_ALLPASS) { if (g->delays >= ECHO_DELAYS) return 0; n->delay = (unsigned char)g->delays++; }
            }
            at += size[d[at]];
        }
        if (edges * 12 > len - at) return 0;
        for (uint32_t i = 0; i < edges; i++, at += 12) {
            uint32_t from = echo_u32(d + at), to = echo_u32(d + at + 4); int port = d[at + 9];
            if (from >= nodes || to >= nodes || port < 1 || port > 2) return 0;
            if (slot == 1) g->node[to].from[port - 1] = (signed char)from;
        }
        if (slot == 1) g->nodes = (int)nodes;
    }
    /* the files list nodes in any order: a node follows those that feed it */
    int placed[ECHO_NODES] = {0}, count = 0;
    for (int turn = 0; turn < g->nodes && count < g->nodes; turn++)
        for (int i = 0; i < g->nodes; i++) {
            const EchoNode *n = &g->node[i]; int ready = !placed[i];
            for (int k = 0; k < (n->type == ECHO_SUM ? 2 : n->type == ECHO_IN ? 0 : 1); k++)
                if (n->from[k] < 0 || !placed[n->from[k]]) ready = 0;
            if (ready) { placed[i] = 1; g->order[count++] = (unsigned char)i; }
        }
    if (!g->nodes || count != g->nodes) { memset(g, 0, sizeof *g); return 0; }
    return 1;
}
static inline void echo_step(const EchoGraph *g, EchoMemory *m, float x, float *left, float *right) {
    float y[ECHO_NODES], l = 0, r = 0;
    for (int o = 0; o < g->nodes; o++) {
        int i = g->order[o]; const EchoNode *n = &g->node[i];
        float in = n->type == ECHO_IN ? x : y[n->from[0]], *p = m->past[i], v = in;
        switch (n->type) {
        case ECHO_LOWPASS: v = p[0] = p[0] * n->k[1] + in * n->k[0]; break;
        case ECHO_GAIN: v = in * n->k[0]; break;
        case ECHO_SUM: v = in + y[n->from[1]]; break;
        case ECHO_RESONATOR: v = n->k[0] * in + n->k[1] * p[0] + n->k[2] * p[1]; p[1] = p[0]; p[0] = v; break;
        case ECHO_HIGHPASS:
            memmove(p + 1, p, 8 * sizeof *p); p[0] = in; v = n->k[0] * p[4];
            for (int k = 1; k < 5; k++) v += n->k[k] * (p[4 - k] + p[4 + k]);
            break;
        case ECHO_ALLPASS: {
            float *b = &m->delay[n->delay][m->at[i]], q = *b, w = in + n->k[0] * q;
            if (fabsf(w) < 1e-15f) w = 0;           /* silence must not run on in tiny numbers */
            v = q - n->k[0] * w; *b = w;
            if (++m->at[i] >= n->length) m->at[i] = 0;
            break; }
        default: break;
        }
        y[i] = v;
        if ((n->lanes & 15) == 1 || n->lanes >> 4 == 1) r += v;
        if ((n->lanes & 15) == 2 || n->lanes >> 4 == 2) l += v;
    }
    *left = l; *right = r;
}

/* ---- where the car is ---- */
typedef struct { unsigned char place; short points; float ceiling, box[4]; const float *xy; } EchoZone;
typedef struct {
    EchoZone *zone; float *xy; int zones;       /* tunnels first, then overpasses, then garages */
    float bounds[4]; unsigned short (*node)[4]; int nodes;
    struct { int place, level; } *row; int rows;
} EchoMap;

static inline float echo_f32(const unsigned char *p) { uint32_t u = asset_chunk_u32(p); float f; memcpy(&f, &u, 4); return f; }
typedef struct { EchoMap *m; int kind, points, bad, selected, columns, stride; long at[2]; } EchoReader;
static int echo_zone_visit(const unsigned char *d, uint32_t tag, long p, long e, void *arg) {
    static const int kinds[4] = {5, 6, 7, 20};
    static const unsigned char places[4] = {ECHO_TUNNEL, ECHO_TUNNEL_SMALL, ECHO_TUNNEL_SMALL, ECHO_GARAGE};
    EchoReader *r = arg;
    if (tag != 0x3414au) return (tag & 0x80000000u) != 0;
    while (p < e && d[p] == 0x11) p++;
    for (long step; p + 68 <= e; p += step) {
        int points = d[p + 64] | d[p + 65] << 8;
        step = d[p + 66] | d[p + 67] << 8;
        if (step < 68 || p + step > e) { r->bad = 1; break; }
        if ((int)asset_chunk_u32(d + p) != kinds[r->kind] || points < 3 || 68 + 8L*points > step) continue;
        if (r->m->zone) {
            EchoZone *z = &r->m->zone[r->m->zones];
            z->place = places[r->kind]; z->points = (short)points; z->ceiling = echo_f32(d + p + 20);
            for (int i = 0; i < 4; i++) z->box[i] = echo_f32(d + p + 32 + 4*i);
            z->xy = r->m->xy + 2*r->points;
            for (int i = 0; i < 2*points; i++) r->m->xy[2*r->points + i] = echo_f32(d + p + 68 + 4*i);
        }
        r->m->zones++; r->points += points;
    }
    return 0;
}
static int echo_map_visit(const unsigned char *d, uint32_t tag, long p, long e, void *arg) {
    EchoReader *r = arg; EchoMap *m = r->m; long n = e - p;
    if (tag == 0x3b602u) {
        r->selected = n >= 36 && asset_chunk_u32(d + p) == 0x79b2e325u;     /* "Reverb" */
        if (!r->selected) return 0;
        for (int i = 0; i < 4; i++) m->bounds[i] = echo_f32(d + p + 4 + 4*i);
        r->stride = (int)asset_chunk_u32(d + p + 28); r->columns = (int)asset_chunk_u32(d + p + 32);
    } else if (r->selected && tag == 0x3b604u && n >= 12) { r->at[0] = (long)asset_chunk_u32(d + p); r->at[1] = (long)asset_chunk_u32(d + p + 8); }
    else if (r->selected && tag == 0x3b605u && !m->row) {
        if (r->columns != 3 || r->stride != 12 || r->at[0] < 0 || r->at[0] > 8 || r->at[1] < 0 || r->at[1] > 8) return 0;
        m->rows = (int)(n / 12); m->row = malloc((size_t)(m->rows + !m->rows) * sizeof *m->row);
        if (!m->row) m->rows = 0;
        for (int i = 0; i < m->rows; i++) {
            m->row[i].place = (int)asset_chunk_u32(d + p + 12L*i + r->at[0]); m->row[i].level = (int)asset_chunk_u32(d + p + 12L*i + r->at[1]);
        }
    } else if (r->selected && (tag == 0x3b607u || tag == 0x3b608u) && !m->node) {
        int wide = tag == 0x3b608u;
        m->nodes = (int)(n / (wide ? 8 : 4)); m->node = malloc((size_t)(m->nodes + !m->nodes) * sizeof *m->node);
        if (!m->node) m->nodes = 0;
        for (int i = 0; i < 4*m->nodes; i++)
            m->node[i/4][i%4] = wide ? (unsigned short)(d[p + 2L*i] | d[p + 2L*i + 1] << 8) : d[p + i];
    }
    return (tag & 0x80000000u) != 0;
}
static inline void echo_map_free(EchoMap *m) { free(m->zone); free(m->xy); free(m->node); free(m->row); memset(m, 0, sizeof *m); }
/* track: TRACKS/L4R?.BUN; paths: any Paths*.bin of the track. Either may be missing. */
static inline void echo_map_load(EchoMap *m, const unsigned char *track, long tlen, const unsigned char *paths, long plen) {
    memset(m, 0, sizeof *m);
    EchoReader r = {.m = m};
    if (track) asset_chunks_walk(track, 0, tlen, echo_map_visit, &r);
    for (int pass = 0; paths && pass < 2; pass++) {
        if (pass) {
            m->zone = malloc((size_t)(m->zones + 1) * sizeof *m->zone); m->xy = malloc((size_t)(r.points + 1) * 2 * sizeof(float));
            if (!m->zone || !m->xy) { free(m->zone); free(m->xy); m->zone = NULL; m->xy = NULL; m->zones = 0; break; }
        }
        m->zones = r.points = 0;
        for (r.kind = 0; r.kind < 4; r.kind++) asset_chunks_walk(paths, 0, plen, echo_zone_visit, &r);
    }
}
/* Tunnel, overpass or garage at x,y,z, or -1. */
static inline int echo_zone_at(const EchoMap *m, float x, float y, float z) {
    for (int i = 0; i < m->zones; i++) {
        const EchoZone *q = &m->zone[i]; int in = 0;
        if (!(q->ceiling == 0 || q->ceiling >= z) || x < q->box[0] || y < q->box[1] || x > q->box[2] || y > q->box[3]) continue;
        for (int a = 0, b = q->points - 1; a < q->points; b = a++) {
            const float *u = q->xy + 2*a, *v = q->xy + 2*b;
            if ((u[1] > y) != (v[1] > y) && x < (v[0] - u[0]) * (y - u[1]) / (v[1] - u[1]) + u[0]) in = !in;
        }
        if (in) return q->place;
    }
    return -1;
}
static inline int echo_map_at(const EchoMap *m, float x, float y, int *level) {
    int row = 0; *level = 0;
    if (m->nodes) {
        float b[4]; memcpy(b, m->bounds, sizeof b);
        int at = 0, steps = 0;
        while (at < m->nodes && m->node[at][0] && ++steps <= m->nodes) {
            float mx = (b[0] + b[2]) / 2, my = (b[1] + b[3]) / 2;
            at = m->node[at][(x < mx ? 0 : 2) + (y < my ? 0 : 1)];
            if (x < mx) { b[2] = mx; } else b[0] = mx;
            if (y < my) { b[3] = my; } else b[1] = my;
        }
        if (at >= m->nodes || steps > m->nodes) return ECHO_CITY_OPEN;
        row = m->node[at][1];
    }
    if (row >= m->rows || m->row[row].place < 0 || m->row[row].place >= ECHO_PLACES) return ECHO_CITY_OPEN;
    *level = m->row[row].level;
    return m->row[row].place;
}

/* ---- which echo, how loud ---- */
/* 24 bytes a place: two sends (equal), each with a dry level that is always 0, then the two times. */
static inline int echo_places_read(const unsigned char *d, EchoPlace out[ECHO_PLACES]) {
    EchoPlace p[ECHO_PLACES];
    for (int i = 0; d && i < ECHO_PLACES; i++, d += 24) {
        int v[6]; for (int k = 0; k < 6; k++) v[k] = (int)asset_chunk_u32(d + 4*k);
        if (v[0] > 0 || v[0] < -10000 || v[2] != v[0] || v[1] || v[3] || v[4] < 1 || v[4] > 5000 || v[5] < 1 || v[5] > 5000) return 0;
        p[i] = (EchoPlace){v[0], v[4], v[5]};
    }
    if (d) memcpy(out, p, sizeof p);
    return d != NULL;
}
typedef struct { EchoPlace places[ECHO_PLACES]; int started, place, next, phase, in_zone, cell, offset, held; float t, from, target, level; } EchoFade;
static inline float echo_gain(int hundredths) {
    int v = hundredths > 0 ? 0 : hundredths < -10000 ? -10000 : hundredths;
    return powf(10.0f, (float)v / 2000.0f);
}
static inline void echo_fade_start(EchoFade *f, int place, int offset) {
    if (f->phase != 1) f->from = f->phase ? 0 : f->level;       /* begun again on the way in: from nothing (0x45db90) */
    f->next = place; f->held = offset; f->phase = 1; f->t = 0;
}
/* One tick at the car's place: 0x483250, 0x47c6d0, 0x4714a0. phase 0 steady, 1 out, 2 in. */
static inline void echo_fade_tick(EchoFade *f, const EchoMap *m, float x, float y, float z, float dt) {
    if (!f->started) {
        f->started = 1; f->place = f->cell = ECHO_HILLS; f->phase = f->in_zone = f->offset = 0; f->from = f->level = f->target = 0;
        echo_fade_start(f, ECHO_HILLS, 0);
    }
    int zone = echo_zone_at(m, x, y, z);
    if (zone >= 0) { if (!f->in_zone) { f->in_zone = 1; echo_fade_start(f, zone, 0); } }
    else if (f->in_zone) { f->in_zone = 0; echo_fade_start(f, f->cell, 0); }
    int before = f->cell;
    f->cell = echo_map_at(m, x, y, &f->offset);
    if (f->cell != before && !f->in_zone) echo_fade_start(f, f->cell, f->offset);
    else if (!f->phase) f->target = echo_gain(f->places[f->place].level + f->offset);
    if (f->phase) {
        float length = (float)(f->phase == 1 ? f->places[f->place].out : f->places[f->place].in) / 1000;
        if (f->t > length) {
            if (f->phase == 1) {
                f->place = f->next; f->phase = 2; f->t = 0; f->level = 0;
                f->target = echo_gain(f->places[f->place].level + f->held);
                length = (float)f->places[f->place].in / 1000;
            } else { f->phase = 0; f->level = f->target; return; }
        }
        f->t += dt;
        float part = fminf(f->t / length, 1);
        f->level = f->phase == 1 ? f->from * (1 - part) : f->target * part;
    } else f->level += fminf(fmaxf(f->target - f->level, -.25f), .25f);
}
#endif

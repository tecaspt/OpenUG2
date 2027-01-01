/* The mixing rules inside an engine bank (SOUND/ENGINE/CAR_nn_ENG_MB_*.abk), read from the player's own file.
 *
 * Every bank carries, next to its recordings, a short list of steps that turns revs and throttle into the
 * loudness and pitch of each recording. The steps differ per bank. They are stored as a straight run of
 * simple instructions over a block of values; ep_load turns them into EpStep and refuses anything else,
 * ep_tick performs them. No code from the file is ever executed. See docs/parity/AUDIO.md. */
#ifndef ENGINE_PROGRAM_H
#define ENGINE_PROGRAM_H
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define EP_TICK_MS   20.0f      /* the rules run 50 times a second */
#define EP_VALUES    4608       /* bytes; the installed banks need up to 4572 */
#define EP_STEPS     1600
#define EP_VOICES    8
#define EP_UNITY     4096.0f    /* pitch: the recorded one */
#define EP_FULL      32767.0f
/* inputs, as int index from EP_INPUT */
#define EP_START     0x18
#define EP_INPUT     0x2c
enum { EP_IN_REVS = 6, EP_IN_LOAD = 8, EP_IN_LOUDNESS = 10, EP_IN_RUN = 17, EP_IN_RAMP_MS = 22, EP_IN_FILTER = 26 };

enum { EP_PUSH, EP_LOAD_A, EP_LOAD_C, EP_STORE_A, EP_ADD, EP_SUB, EP_MUL, EP_MOVE, EP_CMP_AC, EP_A_FROM_C, EP_JG, EP_JL, EP_CALL, EP_END };
typedef struct { unsigned char op; int32_t arg; } EpStep;
typedef struct {
    unsigned char *file; int len;       /* the control part of the bank, with its curves */
    int values, size, voices, voice[EP_VOICES], steps;
    EpStep step[EP_STEPS];
} EngineProgram;
typedef struct { unsigned char mem[EP_VALUES]; uint32_t random; int bad; } EngineProgramState;
typedef struct { int recording, on; float pitch, volume; } EpVoice;

static inline int32_t ep_i32(const unsigned char *p) { int32_t v; memcpy(&v, p, 4); return v; }
static inline float ep_f32(const unsigned char *p) { float v; memcpy(&v, p, 4); return v; }

static inline void ep_free(EngineProgram *p) { if (p) { free(p->file); free(p); } }

/* Decodes one instruction; returns its length, 0 if it is not one of the known forms. */
static inline int ep_decode(const unsigned char *c, int left, EpStep *s, int *jump) {
    static const struct { unsigned char b[2], n, op; } MEM[] = {
        {{0x8b, 0x06}, 1, EP_LOAD_A}, {{0x8b, 0x0e}, 1, EP_LOAD_C}, {{0x89, 0x06}, 1, EP_STORE_A},
        {{0x03, 0x06}, 1, EP_ADD}, {{0x2b, 0x06}, 1, EP_SUB}, {{0xaf, 0x06}, 1, EP_MUL}
    };
    *jump = 0; s->arg = 0;
    if (left < 8) return 0;
    if (c[0] == 0x56) { s->op = EP_PUSH; return 1; }
    if (c[0] == 0xc3) { s->op = EP_END; return 1; }
    if (c[0] == 0x5e) { s->op = EP_MOVE; return 1; }                                      /* restores the caller's */
    if (c[0] == 0x8b && c[1] == 0x74 && c[2] == 0x24 && c[3] == 8) { s->op = EP_MOVE; return 4; }
    if (c[0] == 0x83 && c[1] == 0xc4) { s->op = EP_MOVE; return 3; }                      /* drops arguments */
    if (c[0] == 0x81 && c[1] == 0xc4) { s->op = EP_MOVE; return 6; }
    if (c[0] == 0x83 && c[1] == 0xc6) { s->op = EP_MOVE; s->arg = (int8_t)c[2]; return 3; }
    if (c[0] == 0x81 && c[1] == 0xc6) { s->op = EP_MOVE; s->arg = ep_i32(c + 2); return 6; }
    if (c[0] == 0xe8) { s->op = EP_CALL; s->arg = ep_i32(c + 1); return 5; }
    if ((c[0] == 0x3b && c[1] == 0xc1) || (c[0] == 0x39 && c[1] == 0xc8)) { s->op = EP_CMP_AC; return 2; }
    if ((c[0] == 0x8b && c[1] == 0xc1) || (c[0] == 0x89 && c[1] == 0xc8)) { s->op = EP_A_FROM_C; return 2; }
    if (c[0] == 0x7f || c[0] == 0x7c) { s->op = c[0] == 0x7f ? EP_JG : EP_JL; *jump = 1; s->arg = (int8_t)c[1]; return 2; }
    int pre = c[0] == 0x0f && c[1] == 0xaf;
    for (unsigned k = 0; k < sizeof MEM / sizeof *MEM; k++) {
        if (c[pre] != MEM[k].b[0] || (MEM[k].op == EP_MUL) != pre) continue;
        int m = c[pre + 1], mode = m & 0xc0;
        if ((m & 0x3f) != MEM[k].b[1]) continue;
        s->op = MEM[k].op;
        if (mode == 0x00) return pre + 2;
        if (mode == 0x40) { s->arg = (int8_t)c[pre + 2]; return pre + 3; }
        if (mode == 0x80) { s->arg = ep_i32(c + pre + 2); return pre + 6; }
    }
    return 0;
}

/* `d` is the whole bank file. NULL: this bank's rules are missing or not understood. */
static inline EngineProgram *ep_load(const unsigned char *d, long len) {
    static const uint64_t known = 1ull<<0|1ull<<1|1ull<<4|1ull<<7|1ull<<10|1ull<<13|1ull<<15|1ull<<17|1ull<<21|1ull<<25|
                                  1ull<<27|1ull<<28|1ull<<29|1ull<<30|1ull<<31|1ull<<35;
    if (len < 0x80 || memcmp(d, "ABKC", 4)) return NULL;
    int32_t part = ep_i32(d + 0x18), mod = ep_i32(d + 0x1c);
    if (part < 0x80 || part > len || part > 1 << 20 || mod < 0 || mod > part - 0x60) return NULL;
    int code = ep_i32(d + mod + 0x28), values = ep_i32(d + mod + 0x2c), size = ep_i32(d + mod + 0x30), voices = d[mod + 0x24];
    if (code < 0 || code > part - 8 || values <= code || size < EP_INPUT + 31 * 4 || size > EP_VALUES || values > part - size ||
        voices < 1 || voices > EP_VOICES) return NULL;
    EngineProgram *p = (EngineProgram *)calloc(1, sizeof *p);
    int *at = (int *)malloc((size_t)(values - code) * sizeof *at);
    int to[EP_STEPS];
    if (!p || !at) { free(at); free(p); return NULL; }
    p->values = values; p->size = size; p->voices = voices; p->len = part;
    int ok = 1, end = 0;
    for (int k = 0; k < voices; k++) {
        p->voice[k] = ep_i32(d + mod + 0x3c + 4 * k);
        if (p->voice[k] < 0 || p->voice[k] > size - 0x34) ok = 0;
    }
    for (int k = 0; k < values - code; k++) at[k] = -1;
    for (int c = code; ok && !end; ) {
        int jump, n = p->steps < EP_STEPS && c < values ? ep_decode(d + c, part - c, &p->step[p->steps], &jump) : 0;
        EpStep *s = &p->step[p->steps];
        if (!n || (s->op == EP_CALL && (s->arg < 0 || s->arg > 63 || !(known >> s->arg & 1)))) { ok = 0; break; }
        at[c - code] = p->steps;
        to[p->steps] = jump ? c + n + s->arg - code : -1;
        end = s->op == EP_END; p->steps++; c += n;
    }
    for (int k = 0; ok && k < p->steps; k++) {     /* only forward jumps: the rules always finish */
        if (to[k] == -1) continue;
        if (to[k] < 0 || to[k] >= values - code || at[to[k]] <= k) ok = 0; else p->step[k].arg = at[to[k]];
    }
    free(at);
    if (ok) p->file = (unsigned char *)malloc((size_t)part);
    if (!p->file) { ep_free(p); return NULL; }
    memcpy(p->file, d, (size_t)part);
    return p;
}

static inline int32_t ep_get(EngineProgramState *s, const EngineProgram *p, int a) {
    if (a < 0 || a > p->size - 4) { s->bad = 1; return 0; }
    return ep_i32(s->mem + a);
}
static inline void ep_put(EngineProgramState *s, const EngineProgram *p, int a, int32_t v) {
    if (a < 0 || a > p->size - 4) { s->bad = 1; return; }
    memcpy(s->mem + a, &v, 4);
}
static inline float ep_getf(EngineProgramState *s, const EngineProgram *p, int a) { int32_t v = ep_get(s, p, a); float f; memcpy(&f, &v, 4); return f; }
static inline void ep_putf(EngineProgramState *s, const EngineProgram *p, int a, float f) { int32_t v; memcpy(&v, &f, 4); ep_put(s, p, a, v); }
static inline int32_t ep_round(double v) { return v > 2147483000.0 ? INT32_MAX : v < -2147483000.0 ? INT32_MIN : v == v ? (int32_t)lrint(v) : 0; }

static inline int32_t ep_curve(const EngineProgram *p, int c, int32_t x) {
    if (c < 0 || c > p->len - 16) return 0;
    const unsigned char *h = p->file + c;
    int wide = h[0] == 1 ? 1 : h[0] == 2 ? 2 : 4, n = h[2] | h[3] << 8;
    int32_t lo = ep_i32(h + 4), hi = ep_i32(h + 8);
    if (n < 1 || n > (p->len - 16 - c) / wide) return 0;
    x = x < lo ? lo : x > hi ? hi : x;
    double y = ((double)x - lo) * ep_f32(h + 12);
    int j = y > 0 ? (y < n - 1 ? (int)y : n - 1) : 0, next = j + 1 < n ? j + 1 : j;
    int32_t v[2];
    for (int k = 0; k < 2; k++) {
        const unsigned char *q = h + 16 + (k ? next : j) * wide;
        v[k] = wide == 1 ? (int8_t)q[0] : wide == 2 ? (int16_t)(q[0] | q[1] << 8) : ep_i32(q);
    }
    return ep_round(v[0] + ((double)v[1] - v[0]) * (y - j));
}

static inline int32_t ep_call(EngineProgramState *s, const EngineProgram *p, int which, int a) {
#define G(o) ep_get(s, p, a + (o))
#define F(o) ep_getf(s, p, a + (o))
    int count = G(0) & 255;
    switch (which) {
    case 0: { int32_t v = G(16); ep_put(s, p, a + 16, 0); return v; }
    case 1: return G(20);
    case 7:                                                         /* a new random number when asked */
        if (G(12) && G(4) > 0) {
            s->random = s->random * 1664525u + 1013904223u;
            ep_put(s, p, a + 8, (int32_t)((uint32_t)G(0) + (s->random >> 16) % (uint32_t)G(4)));
        }
        return G(8);
    case 10: {                                                      /* on in one range, off in another */
        int32_t v = G(20), f = G(16), on = f & 255;
        if (v >= G(0) && v <= G(4)) { if (!on) ep_put(s, p, a + 16, (f & ~0xffff) | 0x101); return 1; }
        if (v >= G(8) && v <= G(12)) { ep_put(s, p, a + 16, f & ~0xffff); return 0; }
        return on;
    }
    case 13: for (int k = 0; k < count; k++) if (G(4 + 4 * k)) return 1; return 0;
    case 15: if (G(12) != G(4)) { ep_put(s, p, a + 4, G(12)); ep_put(s, p, a + 8, ep_curve(p, G(0), G(12))); } return G(8);
    case 17: { int32_t v = G(4); return v > 0 && v <= count ? G(4 + 4 * v) : 0; }
    case 21: { double v = G(8); for (int k = 0; k + 1 < count; k++) v *= G(12 + 4 * k); return ep_round(v * F(4)); }
    case 25: { int32_t v = G(4); return v ? (int32_t)((int64_t)G(0) / v) : 0; }
    case 28: {                                                      /* a slow wave: sine, square, saw, triangle */
        int32_t period = G(8); if (period <= 0) return 0;
        float amp = (float)G(12), at = F(4), v;
        at = at > 1e6f || at != at ? 0 : at >= 1 ? at - floorf(at) : at;
        v = count == 0 ? amp * sinf(6.2831853f * at) : count == 1 ? (at < 0.5f ? amp : 0) : count == 2 ? amp * at :
            at < 0.5f ? 2 * amp * at : 2 * amp * (1 - at);
        ep_putf(s, p, a + 4, at + EP_TICK_MS / (float)period);
        return ep_round(v);
    }
    case 29: {                                                      /* moves to the target in the given time */
        int32_t to = G(24), ms = G(16); float now = F(0);
        if (now == (float)to) return to;
        if (to != G(8) || ms != G(12)) {
            ep_put(s, p, a + 8, to); ep_put(s, p, a + 12, ms);
            if (ms <= 0) { ep_putf(s, p, a, (float)to); return to; }
            ep_putf(s, p, a + 4, ((float)to - now) / (float)ms * EP_TICK_MS / 4096.0f);
        }
        float step = F(4); now += (float)G(20) * step;
        if (step < 0 ? now < (float)to : now > (float)to) now = (float)to;
        ep_putf(s, p, a, now);
        return ep_round(now);
    }
    case 30: { int64_t v = 0; for (int k = 0; k < count; k++) v += G(8 + 4 * k); return v < G(4) ? (int32_t)v : G(4); }
    case 31: { int64_t v = (int64_t)G(4) - G(8); return v > G(0) ? (int32_t)v : G(0); }
    case 35: return ep_round((double)G(8) * G(4) * F(0));
    case 27: return G(24) > 0;                                      /* a voice; read by ep_voice */
    default: return 0;
    }
#undef G
#undef F
}

static inline void ep_input(EngineProgramState *s, const EngineProgram *p, int k, int32_t v) { ep_put(s, p, EP_INPUT + 4 * k, v); }

static inline void ep_tick(EngineProgramState *s, const EngineProgram *p) {
    int at = EP_START, pushed = EP_START; uint32_t a = 0, c = 0; int32_t cmp = 0;
    for (int k = 0; k < p->steps; k++) {
        const EpStep *t = &p->step[k];
        switch (t->op) {
        case EP_PUSH: pushed = at; break;
        case EP_LOAD_A: a = (uint32_t)ep_get(s, p, at + t->arg); break;
        case EP_LOAD_C: c = (uint32_t)ep_get(s, p, at + t->arg); break;
        case EP_STORE_A: ep_put(s, p, at + t->arg, (int32_t)a); break;
        case EP_ADD: a += (uint32_t)ep_get(s, p, at + t->arg); break;
        case EP_SUB: a -= (uint32_t)ep_get(s, p, at + t->arg); break;
        case EP_MUL: a *= (uint32_t)ep_get(s, p, at + t->arg); break;
        case EP_MOVE: if (t->arg >= -EP_VALUES && t->arg <= EP_VALUES && abs(at) < 1 << 20) at += t->arg; else s->bad = 1; break;
        case EP_CMP_AC: cmp = ((int32_t)a > (int32_t)c) - ((int32_t)a < (int32_t)c); break;
        case EP_A_FROM_C: a = c; break;
        case EP_JG: if (cmp > 0) k = t->arg - 1; break;
        case EP_JL: if (cmp < 0) k = t->arg - 1; break;
        case EP_CALL: a = (uint32_t)ep_call(s, p, t->arg, pushed); break;
        default: return;
        }
    }
}

static inline void ep_reset(EngineProgramState *s, const EngineProgram *p) {
    memset(s, 0, sizeof *s);
    memcpy(s->mem, p->file + p->values, (size_t)p->size);
    s->random = 1;
    ep_input(s, p, EP_IN_RUN, 1); ep_input(s, p, EP_IN_RAMP_MS, 150); ep_input(s, p, EP_IN_FILTER, 24000);
}

static inline EpVoice ep_voice(EngineProgramState *s, const EngineProgram *p, int k) {
    int a = p->voice[k];
    EpVoice v = { ep_get(s, p, a + 20), ep_get(s, p, a + 24) > 0, (float)ep_get(s, p, a + 0x24) / EP_UNITY, (float)ep_get(s, p, a + 0x30) / EP_FULL };
    if (!(v.volume > 0)) v.volume = 0;
    if (v.volume > 1) v.volume = 1;
    if (!(v.pitch > 0)) v.pitch = 0;
    if (v.pitch > 16) v.pitch = 16;
    return v;
}
#endif

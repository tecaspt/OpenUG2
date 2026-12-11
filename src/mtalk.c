/* MicroTalk packet framing and mono revision 3 decoder. */
#include "mtalk.h"

#include <string.h>

static uint32_t le32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

int mtalk_scdl(const unsigned char *payload, size_t payload_len,
               uint32_t *frames, const unsigned char **body, size_t *body_len)
{
    uint32_t n;
    size_t len;

    if (!payload || payload_len < MTALK_SCDL_HDR + MTALK_UNIT) return 0;
    n = le32(payload);
    if (le32(payload + 4) != 0) return 0;      /* the mono channel offset is 0 in these streams */
    len = payload_len - MTALK_SCDL_HDR;
    if (n == 0 || len % MTALK_UNIT != 0) return 0;

    /* Variable bitrate precludes deriving a body size from the sample count. */
    if (frames) *frames = n;
    if (body) *body = payload + MTALK_SCDL_HDR;
    if (body_len) *body_len = len;
    return 1;
}

void mtalk_unit_hist(const unsigned char *body, size_t body_len, unsigned int *hist,
                     unsigned long *units)
{
    size_t n = body_len / MTALK_UNIT;

    if (hist) memset(hist, 0, sizeof *hist * MTALK_HIST_BINS);
    if (units) *units = 0;
    if (!body) return;
    for (size_t u = 0; u < n; u++)
        if (hist) hist[body[u * MTALK_UNIT]]++;
    if (units) *units = (unsigned long)n;
}

#include <math.h>

typedef struct Bits {
    const unsigned char *data;
    size_t size, bit;
    int error;
} Bits;

static unsigned bits(Bits *b, unsigned count)
{
    unsigned value = 0;
    for (unsigned i = 0; i < count; ++i) {
        if (b->bit / 8 >= b->size) { b->error = 1; return 0; }
        value |= ((b->data[b->bit / 8] >> (b->bit % 8)) & 1u) << i;
        ++b->bit;
    }
    return value;
}

/* Reflection quantizer: symmetric, with increasingly fine steps at the extremes. */
static float reflection(unsigned index)
{
    static const float neg[33] = {
        0, .996776f, .990327f, .983879f, .977431f, .970982f, .964534f, .958085f,
        .951637f, .930754f, .904960f, .879167f, .853373f, .827579f, .801786f, .775992f,
        .750198f, .724405f, .698611f, .670635f, .619048f, .567460f, .515873f, .464286f,
        .412698f, .361111f, .309524f, .257937f, .206349f, .154762f, .103175f, .051587f, 0
    };
    return index <= 32 ? -neg[index] : neg[64-index];
}

void mtalk_init(MtalkDecoder *d) { memset(d, 0, sizeof *d); }

/* Decode the two prefix-code models directly as trees, avoiding lookup tables. */
static void residual(Bits *b, float *x, int stride, int multi)
{
    int pos = 0, large = 0;
    while (pos < 108 && !b->error) {
        int value = 0, run = 1;
        if (!multi) {
            if (bits(b, 1)) value = bits(b, 1) ? 2 : -2;
        } else if (!bits(b, 1)) {
            if (bits(b, 1)) {
                if (large) value = bits(b, 1) ? 1 : -1;
                else value = -1;
            } else value = 0;
            large = 0;
        } else if (!large && !bits(b, 1)) {
            value = 1; large = 0;
        } else {
            int magnitude = 2;
            while (magnitude <= 6 && bits(b, 1)) ++magnitude;
            if (magnitude <= 6) {
                value = bits(b, 1) ? magnitude : -magnitude;
                large = 1;
            } else if (bits(b, 1)) {
                run = 7 + (int)bits(b, 6); large = 0;
            } else {
                magnitude = 7;
                while (!b->error && bits(b, 1)) ++magnitude;
                value = bits(b, 1) ? magnitude : -magnitude;
                large = 1;
            }
        }
        while (run-- && pos < 108) { x[pos] = (float)value; pos += stride; }
    }
}

/* Step-up recursion converts reflection coefficients to all-pole filter weights. */
static void synthesis(MtalkDecoder *d, float *x, int count)
{
    float a[12] = {0}, old[12];
    for (int i = 0; i < 12; ++i) {
        memcpy(old, a, sizeof a);
        for (int j = 0; j < i; ++j) a[j] = old[j] + d->rc[i] * old[i-1-j];
        a[i] = -d->rc[i];
    }
    for (int i = 0; i < count; ++i) {
        float v = x[i];
        for (int j = 0; j < 12; ++j) v += a[j] * d->history[j];
        memmove(d->history + 1, d->history, 11 * sizeof(float));
        d->history[0] = v;
        x[i] = v;
    }
}

int mtalk_decode(MtalkDecoder *d, const unsigned char *body, size_t length,
                 int16_t *out, size_t samples)
{
    Bits b = {body, length, 0, 0};
    if (!d || !body || !out || !samples) return 0;
    for (size_t done = 0; done < samples; done += 432) {
        float delta[12], frame[432];
        unsigned marker = bits(&b, 8);
    if (!d->initialized) {
        d->reduced = (int)bits(&b, 1);
        d->threshold = 32 - (int)bits(&b, 4);
        d->gain[0] = 8.0f * (1 + bits(&b, 4));
        float scale = 1.04f + .001f * bits(&b, 6);
        for (int i = 1; i < 64; ++i) d->gain[i] = d->gain[i-1] * scale;
        d->initialized = 1;
    }
        unsigned first = bits(&b, 6);
        int multi = first < (unsigned)d->threshold;
        for (int i = 0; i < 12; ++i) {
            unsigned index = i == 0 ? first : i < 4 ? bits(&b, 6) : 16 + bits(&b, 5);
            delta[i] = (reflection(index) - d->rc[i]) * .25f;
        }
        for (int sub = 0; sub < 4; ++sub) {
            int lag = (int)bits(&b, 8);
            float pitch = bits(&b, 4) / 15.0f;
            float gain = d->gain[bits(&b, 6)];
            float temp[118] = {0};
            float *ex = temp + 5;
            int align = 0, zero = 0;
            if (d->reduced) { align = (int)bits(&b, 1); zero = (int)bits(&b, 1); }
            residual(&b, ex + align, d->reduced ? 2 : 1, multi);
            if (d->reduced && !zero) {
                for (int j = 1 - align; j < 108; j += 2)
                    ex[j] = .01803268f * (ex[j-5] + ex[j+5])
                          - .11459156f * (ex[j-3] + ex[j+3])
                          + .59738597f * (ex[j-1] + ex[j+1]);
                gain *= .5f;
            }
            for (int j = 0; j < 108; ++j) {
                int offset = sub * 108 + 216 - lag + j;
                if (offset < 0) offset = 0;
                d->excitation[324 + sub*108+j] = gain * ex[j] + pitch * d->excitation[offset];
            }
        }
        memcpy(frame, d->excitation + 324, sizeof frame);
        memmove(d->excitation, d->excitation + 432, 324 * sizeof(float));
        for (int part = 0; part < 4; ++part) {
            for (int j = 0; j < 12; ++j) d->rc[j] += delta[j];
            synthesis(d, frame + part*12, part == 3 ? 396 : 12);
        }
        b.bit = (b.bit + 7) & ~(size_t)7;
        if (marker == 0xee) {
            unsigned offset = bits(&b, 8) << 8; offset |= bits(&b, 8);
            unsigned patch = bits(&b, 8) << 8; patch |= bits(&b, 8);
            if (offset > 432 || patch > 432 - offset) return 0;
            for (unsigned j = 0; j < patch; ++j) {
                unsigned value = bits(&b, 8) << 8; value |= bits(&b, 8);
                frame[offset+j] = (int16_t)value;
            }
        }
        if (b.error) return 0;
        size_t count = samples - done < 432 ? samples - done : 432;
        for (size_t j = 0; j < count; ++j) {
            float v = frame[j];
            if (!isfinite(v)) return 0;
            if (v > 32767) v = 32767;
            if (v < -32768) v = -32768;
            out[done+j] = (int16_t)(v >= 0 ? v + .5f : v - .5f);
        }
    }
    return !b.error;
}

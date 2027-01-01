#include "data_path.h"
/* car_rating: port of the retail rating model (see reports/parity/lot/RATING.md). Car record chunk 0x34600
 * (0x890-byte records), range table chunk 0x34A32 (15 min/max pairs, loader 0x599440). */
#include "car_rating.h"
#include "drivetrain.h"
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REC 0x890
#define CR_MAXG 10
enum {
    WEIGHT, TRANSMISSION, NITROUS, ENGINE, TURBO, SUSPENSION, BRAKES, ECU, TIRES, AERO,
    CATEGORY_COUNT
};
enum { PART_COUNT = 68, PACKAGE_BYTES = 380, DESCRIPTOR_BYTES = 92 };
enum { SCORE_ROWS_MAX = 64, SCORE_CARS_MAX = 256 };

typedef struct {
    float score;
    unsigned char mask[9];
} ScoreRow;

typedef struct {
    unsigned count;
    ScoreRow row[SCORE_ROWS_MAX];
} ScoreTable;

typedef struct {
    unsigned id;
    float share[4];
    int32_t exclude[5], require[2];
} PartShare;

typedef struct {
    unsigned count;
    PartShare part[4];
} Package;

struct CratData {
    unsigned char *rec;
    int n;
    float range[30];
    int have_packages;
    Package package[CATEGORY_COUNT][3];
    ScoreTable *score_table;
    CratRoadProfile road[4];
    unsigned road_valid;
};

static float rf(const unsigned char *a, int o) { float v; memcpy(&v, a + o, 4); return v; }
static int ri(const unsigned char *a, int o) { int v; memcpy(&v, a + o, 4); return v; }
static unsigned rd32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }

/* recursive chunk search, exact id match (container chunks have the high bit set) */
static int find_chunk(const unsigned char *d, size_t off, size_t end, unsigned id, size_t *o, size_t *sz) {
    while (off + 8 <= end) {
        unsigned cid = rd32(d + off), s = rd32(d + off + 4);
        if (off + 8 + s > end) break;
        if (cid == id) { *o = off + 8; *sz = s; return 1; }
        if ((cid & 0x80000000u) && s >= 8 && find_chunk(d, off + 8, off + 8 + s, id, o, sz)) return 1;
        off += 8 + (size_t)s;
    }
    return 0;
}

static void read_road_profiles(CratData *d, const unsigned char *buf, size_t len) {
    size_t off, size;
    if (!find_chunk(buf, 0, len, 0x80034A30u, &off, &size)) return;
    size_t end = off + size;
    int seen = 0;
    while (off < end) {
        if (end - off < 8) { d->road_valid = 0; return; }
        unsigned tag = rd32(buf + off), bytes = rd32(buf + off + 4);
        off += 8;
        if (bytes > end - off) { d->road_valid = 0; return; }
        if (tag == 0x34A33u) {
            if (seen++ || bytes != 1072) { d->road_valid = 0; return; }
            for (int c = 0; c < 4; c++) {
                const unsigned char *p = buf + off + c * 268;
                CratRoadProfile *r = &d->road[c];
                r->cap_mps = rf(p, 0);
                int valid = isfinite(r->cap_mps) && r->cap_mps > 0;
                for (int i = 0; i < 64; i++) {
                    r->acceleration[i] = rf(p, 12 + i * 4);
                    if (!isfinite(r->acceleration[i]) || r->acceleration[i] < 0) valid = 0;
                }
                if (valid) d->road_valid |= 1u << c;
            }
        }
        off += bytes;
    }
}

const CratRoadProfile *crat_road_profile(const CratData *d, int class_id) {
    return d && class_id >= 0 && class_id < 4 && (d->road_valid & (1u << class_id)) ?
           &d->road[class_id] : NULL;
}

float crat_road_acceleration(const CratRoadProfile *p, float speed_mps) {
    if (!p || !isfinite(speed_mps) || !isfinite(p->cap_mps) || p->cap_mps <= 0) return NAN;
    for (int i = 0; i < 64; i++)
        if (!isfinite(p->acceleration[i]) || p->acceleration[i] < 0) return NAN;
    if (speed_mps <= 0) return p->acceleration[0];
    if (speed_mps >= p->cap_mps) return p->acceleration[63];
    double x = 63.0 * speed_mps / p->cap_mps;
    int i = (int)x;
    return (float)(p->acceleration[i] + (x - i) * ((double)p->acceleration[i+1] - p->acceleration[i]));
}

static int read_packages(CratData *d, const unsigned char *buf, size_t len) {
    size_t off, size;
    if (!find_chunk(buf, 0, len, 0x34A15u, &off, &size) ||
        size != CATEGORY_COUNT * 3 * PACKAGE_BYTES) return 0;
    uint32_t seen = 0;
    for (size_t i = 0; i < size; i += PACKAGE_BYTES) {
        const unsigned char *row = buf + off + i;
        unsigned cat = rd32(row), level = rd32(row + 4), count = rd32(row + 8);
        if (cat >= CATEGORY_COUNT || level < 1 || level > 3 || count > 4) return 0;
        uint32_t bit = UINT32_C(1) << (3 * cat + level - 1);
        if (seen & bit) return 0;
        seen |= bit;
        Package *pkg = &d->package[cat][level - 1];
        pkg->count = count;
        for (unsigned j = 0; j < count; j++) {
            const unsigned char *desc = row + 12 + j * DESCRIPTOR_BYTES;
            PartShare *part = &pkg->part[j];
            part->id = rd32(desc);
            if (part->id >= PART_COUNT) return 0;
            for (int a = 0; a < 4; a++) {
                part->share[a] = rf(desc, 48 + a * 4);
                if (a < 3 && !isfinite(part->share[a])) return 0;
            }
            for (int a = 0; a < 5; a++) part->exclude[a] = ri(desc, 64 + a * 4);
            for (int a = 0; a < 2; a++) part->require[a] = ri(desc, 84 + a * 4);
        }
    }
    return 1;
}

/* Category-9 search used after a performance-package change. */
static int aero_has(const uint32_t mask[3], unsigned id) {
    return (mask[id / 32] & (UINT32_C(1) << (id % 32))) != 0;
}
static void aero_bit(uint32_t mask[3], unsigned id, int value) {
    uint32_t bit = UINT32_C(1) << (id % 32);
    if (value) mask[id / 32] |= bit; else mask[id / 32] &= ~bit;
}
static void aero_clear(const CratData *d, uint32_t mask[3]) {
    for (int level = 0; level < 3; ++level) {
        const Package *p = &d->package[AERO][level];
        for (unsigned i = 0; i < p->count; ++i) aero_bit(mask, p->part[i].id, 0);
    }
}
static int aero_known_id(const CratData *d, unsigned id) {
    for (int cat = 0; cat < CATEGORY_COUNT; ++cat)
        for (int level = 0; level < 3; ++level) {
            const Package *p = &d->package[cat][level];
            for (unsigned i = 0; i < p->count; ++i) if (p->part[i].id == id) return 1;
        }
    return 0;
}
/* Returns 1 for an installation, 0 for an unmet prerequisite, -1 for
 * data outside the representable component range. */
static int aero_install(const CratData *d, uint32_t mask[3], const PartShare *part) {
    if (aero_has(mask, part->id)) return 0;
    for (int i = 0; i < 2; ++i) {
        int32_t id = part->require[i];
        if (id == -1) continue;
        if (id < 0 || id >= PART_COUNT) return -1;
        if (!aero_has(mask, (unsigned)id)) return 0;
    }
    for (int i = 0; i < 5; ++i) {
        int32_t id = part->exclude[i];
        if (id == -1) continue;
        if (id < 0 || id >= PART_COUNT) return -1;
        if (aero_known_id(d, (unsigned)id)) aero_bit(mask, (unsigned)id, 0);
    }
    aero_bit(mask, part->id, 1);
    return 1;
}
static int aero_rank(const PartShare *part, double *out) {
    int count = 0;
    double sum = 0;
    for (int i = 0; i < 4; ++i) {
        if (!isfinite(part->share[i])) return 0;
        if (part->share[i] != -1.0f) ++count;
    }
    if (!count) return 0;
    for (int i = 0; i < count; ++i) sum += part->share[i];
    *out = sum / count;
    return 1;
}
static double aero_fraction(const CratData *d, const uint32_t mask[3]) {
    float axis[2] = {0, 0};
    for (int level = 0; level < 3; ++level) {
        const Package *p = &d->package[AERO][level];
        for (unsigned i = 0; i < p->count; ++i) {
            const PartShare *part = &p->part[i];
            if (!aero_has(mask, part->id)) continue;
            for (int a = 0; a < 2; ++a) if (part->share[a] != -1.0f) axis[a] += part->share[a];
        }
    }
    double result = ((double)axis[0] + axis[1]) * 0.5;
    if (result < 0 || result > 1) {
        for (int a = 0; a < 2; ++a) {
            if (axis[a] < 0) axis[a] = 0;
            if (axis[a] > 1) axis[a] = 1;
        }
        result = ((double)axis[0] + axis[1]) * 0.5;
    }
    return result;
}
int crat_aero_package(const CratData *d, float target, CratParts *parts) {
    if (!d || !parts || !d->have_packages || !isfinite(target) || target < 0 || target > 1) return 0;
    uint32_t base[3], best[3], work[3];
    memcpy(base, parts->components, sizeof base);
    aero_clear(d, base);
    memcpy(best, base, sizeof best);
    double first_value = aero_fraction(d, base);
    float best_value = (float)first_value;
    if (!isfinite(first_value) || !isfinite(best_value)) return 0;
    int max_level = (int)(3.0 * target + 0.5) + 1;
    if (max_level > 3) max_level = 3;
    int done = fabs(first_value - target) < (double)0.05f;
    for (int level = 0; level < max_level && !done; ++level) {
        const Package *pkg = &d->package[AERO][level];
        for (int phase = 0; phase < 3 && !done; ++phase) {
            int direction = phase != 0;
            memcpy(work, base, sizeof work);
            for (int steps = 0; ; ++steps) {
                const PartShare *choice = NULL;
                double best_rank = 0;
                for (unsigned i = 0; i < pkg->count; ++i) {
                    const PartShare *p = &pkg->part[i];
                    if (aero_has(work, p->id)) continue;
                    double rank;
                    if (!aero_rank(p, &rank)) return 0;
                    float candidate_rank = (float)rank;
                    if (!isfinite(candidate_rank)) return 0;
                    if (!choice || (direction ? best_rank > candidate_rank : best_rank < candidate_rank)) {
                        choice = p; best_rank = rank;
                    }
                }
                if (!choice) break;
                if (steps >= 256 || aero_install(d, work, choice) != 1) return 0;
                double value = aero_fraction(d, work);
                if (!isfinite(value)) return 0;
                double error = fabs(value - target);
                if (error < fabs((double)best_value - target)) {
                    best_value = (float)value;
                    memcpy(best, work, sizeof best);
                    if ((float)error < 0.05f) { done = 1; break; }
                }
                if (phase == 2) direction = !direction;
            }
        }
        if (!done && level + 1 < max_level) {
            aero_clear(d, base);
            for (int grade = 0; grade <= level; ++grade) {
                const Package *p = &d->package[AERO][grade];
                for (unsigned i = 0; i < p->count; ++i)
                    if (aero_install(d, base, &p->part[i]) < 0) return 0;
            }
        }
    }
    memcpy(parts->components, best, sizeof best);
    return 1;
}

/* 0x34A31 children are ordered by car index. A malformed optional table
 * disables this selector without preventing the ordinary rating bars. */
static void read_score_tables(CratData *d, const unsigned char *buf, size_t len) {
    size_t off, size, pos, end;
    int car = 0;
    ScoreTable *tables;
    if (d->n > SCORE_CARS_MAX ||
        !find_chunk(buf, 0, len, 0x80034A30u, &off, &size)) return;
    tables = calloc((size_t)d->n, sizeof *tables);
    if (!tables) return;
    end = off + size;
    for (pos = off; pos < end;) {
        unsigned id, sz, count;
        if (end - pos < 8) goto invalid;
        id = rd32(buf + pos); sz = rd32(buf + pos + 4);
        pos += 8;
        if ((size_t)sz > end - pos) goto invalid;
        if (id == 0x34A31u) {
            if (car >= d->n || sz < 4) goto invalid;
            count = rd32(buf + pos);
            if (!count || count > SCORE_ROWS_MAX || sz != 4 + count * 16) goto invalid;
            tables[car].count = count;
            for (unsigned j = 0; j < count; j++) {
                const unsigned char *row = buf + pos + 4 + j * 16;
                ScoreRow *dst = &tables[car].row[j];
                dst->score = rf(row, 0);
                if (!isfinite(dst->score) || (j && dst->score < tables[car].row[j - 1].score))
                    goto invalid;
                memcpy(dst->mask, row + 5, sizeof dst->mask);
            }
            car++;
        }
        pos += sz;
    }
    if (car != d->n) goto invalid;
    d->score_table = tables;
    return;
invalid:
    free(tables);
}

int crat_parse(CratData **out, const unsigned char *buf, size_t len) {
    size_t o, sz, r, rs;
    *out = NULL;
    if (!find_chunk(buf, 0, len, 0x34600u, &o, &sz) || sz < 8) return 0;
    if (!find_chunk(buf, 0, len, 0x34A32u, &r, &rs) || rs < 120) return 0;
    size_t beg = o + 8, end = o + sz;
    int n = (int)((end - beg) / REC);
    if (n <= 0) return 0;
    CratData *d = calloc(1, sizeof *d);
    if (!d) return 0;
    d->rec = malloc((size_t)n * REC);
    if (!d->rec) { free(d); return 0; }
    memcpy(d->rec, buf + beg, (size_t)n * REC);
    d->n = n;
    memcpy(d->range, buf + r, sizeof d->range);
    d->have_packages = read_packages(d, buf, len);
    read_score_tables(d, buf, len);
    read_road_profiles(d, buf, len);
    *out = d;
    return 1;
}

int crat_load(CratData **out, const char *root) {
    char path[1024];
    *out = NULL;
    snprintf(path, sizeof path, "%s/GLOBAL/GLOBALB.BUN", root);
    FILE *f = n2_data_fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *b = len > 0 ? malloc((size_t)len) : NULL;
    int ok = 0;
    if (b && fread(b, 1, (size_t)len, f) == (size_t)len) ok = crat_parse(out, b, (size_t)len);
    free(b);
    fclose(f);
    return ok;
}

void crat_free(CratData *d) { if (d) { free(d->score_table); free(d->rec); free(d); } }
int crat_count(const CratData *d) { return d->n; }
const char *crat_name(const CratData *d, int i) { return (i >= 0 && i < d->n) ? (const char *)d->rec + (size_t)i * REC : NULL; }

static const ScoreTable *score_table_for_car(const CratData *d, const char *car_name) {
    int car;
    if (!d || !car_name || !d->score_table) return NULL;
    for (car = 0; car < d->n; car++)
        if (strncmp((const char *)d->rec + (size_t)car * REC, car_name, 32) == 0) break;
    return car == d->n ? NULL : &d->score_table[car];
}

int crat_package_score_bounds(const CratData *d, const char *car_name, float *low, float *high) {
    const ScoreTable *table = score_table_for_car(d, car_name);
    if (!table || !low || !high) return 0;
    *low = table->row[0].score;
    *high = table->row[table->count - 1].score;
    return 1;
}

int crat_package_targets(const CratData *d, const char *reference_car, float value,
                         float *score, float *handling) {
    float low, high;
    double fraction, raw_score, raw_handling;
    if (!score || !handling || !isfinite(value) ||
        !crat_package_score_bounds(d, reference_car, &low, &high) ||
        !isfinite(d->range[28]) || !isfinite(d->range[29])) return 0;
    if (value < 0.0f) value = 0.0f;
    if (value > 10.0f) value = 10.0f;
    fraction = (double)value * (double)0.1f;
    raw_score = (double)low + ((double)high - low) * fraction;
    raw_handling = (double)d->range[28] + ((double)d->range[29] - d->range[28]) * fraction;
    if (!isfinite(raw_score) || raw_score > FLT_MAX || raw_score < -FLT_MAX ||
        !isfinite(raw_handling) || raw_handling > FLT_MAX || raw_handling < -FLT_MAX) return 0;
    *score = (float)raw_score;
    *handling = (float)raw_handling;
    return 1;
}

int crat_package_for_score(const CratData *d, const char *car_name, float score, CratParts *out) {
    const ScoreTable *table = score_table_for_car(d, car_name);
    unsigned row = 0;
    if (!table || !out || !isfinite(score)) return 0;
    while (row + 1 < table->count && score >= table->row[row + 1].score) row++;
    if (row + 1 < table->count &&
        (double)table->row[row + 1].score - score <= (double)score - table->row[row].score)
        row++;
    memset(out->components, 0, sizeof out->components);
    for (unsigned i = 0; i < PART_COUNT; i++)
        if (table->row[row].mask[i / 8] & (0x80u >> (i % 8)))
            out->components[i / 32] |= UINT32_C(1) << (i % 32);
    return 1;
}

int crat_apply_package_for_score(const CratData *d, const char *car_name, float score, CratParts *parts) {
    CratParts selected = {{0}, 0};
    if (!d || !parts || !d->have_packages || !crat_package_for_score(d, car_name, score, &selected)) return 0;
    for (int cat = 0; cat < CATEGORY_COUNT; cat++) {
        for (int level = 0; level < 3; level++) {
            const Package *pkg = &d->package[cat][level];
            for (unsigned j = 0; j < pkg->count; j++) {
                unsigned id = pkg->part[j].id;
                parts->components[id / 32] &= ~(UINT32_C(1) << (id % 32));
            }
        }
    }
    for (int i = 0; i < 3; i++) parts->components[i] |= selected.components[i];
    return 1;
}

/* 0x5b6cb0-0x5b6cea: one correction after the first rebuilt package. */
int crat_apply_handling_correction(const CratData *d, const char *car_name,
                                   float score, float target_handling,
                                   float selected_handling, CratParts *parts) {
    if (!d || !parts || !d->have_packages || !score_table_for_car(d, car_name) ||
        !isfinite(score) || !isfinite(target_handling)) return 0;
    if (target_handling < 0) return 1;
    if (!isfinite(selected_handling)) return 0;
    long double adjusted = (long double)score +
        ((long double)target_handling - selected_handling) * 150.0f;
    if (!isfinite(adjusted) || adjusted > FLT_MAX || adjusted < -FLT_MAX) return 0;
    CratParts next = *parts;
    if (!crat_apply_package_for_score(d, car_name, (float)adjusted, &next)) return 0;
    *parts = next;
    return 1;
}

/* ---- float32 curve: {count, x0, x1, 1/(x1-x0) scale, data} (0x5764d0) ---- */
typedef struct { int cnt; float x0, x1, inv; const float *data; } Curve;
static float sample(const Curve *c, float x) {
    float fx = (x - c->x0) * c->inv;
    int i = (int)fx; /* truncation */
    if (i < 0 || fx < 0) return c->data[0];
    if (i >= c->cnt - 1) return c->data[c->cnt - 1];
    float fi = (float)i;
    if (fi > fx) fi -= 1;
    float fr = fx - fi;
    return (1 - fr) * c->data[i] + fr * c->data[i + 1];
}

#define STEP 1.3410818576812744f
#define KRPM 9.549304008483887
#define VMAX 44.702728271484375f

typedef struct {
    float m, rd, cd, P;
    double rF, rR, fdF, fdR, idle, red, lim, vlim, ratio[8];
    int cnt;
    float tq[9];
} Phys;

static void phys(const unsigned char *at, const float torque[9], Phys *p) {
    p->m = rf(at, 0x220); p->rd = rf(at, 0x2d0);
    p->rF = rf(at, 0x130); p->rR = rf(at, 0x190);
    const unsigned char *G = at + 0x2c0;
    p->fdF = rf(G, 8); p->fdR = rf(G, 0xc); p->cnt = ri(G, 0x18);
    for (int i = 0; i < 8; i++) p->ratio[i] = rf(G, 0x20 + 4 * i);
    p->idle = rf(at, 0x300); p->red = rf(at, 0x304); p->lim = rf(at, 0x308);
    memcpy(p->tq, torque, sizeof p->tq);
    p->cd = rf(at, 0x370); p->vlim = rf(at, 0x3a0);
    p->P = (float)((double)rf(at, 0x3b0) * rf(at, 0x3bc));
}

/* 64-point acceleration table (0x5b5ab0); out must hold 64 floats; returns vend */
static float accel_curve(const Phys *p, float *out) {
    float rd = p->rd;
    float R = (float)(rd * p->rR + (1 - rd) * p->rF);
    float FD = (float)((1 - rd) * p->fdF + rd * p->fdR);
    int cnt = p->cnt;
    float shift[CR_MAXG + 2];
    for (int g = 0; g < CR_MAXG + 2; g++) shift[g] = (float)(p->red - 100.0);
    shift[cnt + 1] = (float)(p->lim + 500.0);
    Curve tq = { 9, (float)p->idle, (float)p->lim, (float)(8.0 / (p->lim - p->idle)), p->tq };
    float invR = (float)(1.0 / R), v = 0, tab[92];
    int n = 0, g = 2;
    for (int i = 0; i < 92; i++) tab[i] = 0;
    for (;;) {
        float rpm = (float)(invR * (double)v * p->ratio[g] * FD * KRPM);
        if (!(rpm < shift[g])) {
            g++;
            if (g >= cnt + 2) break;
        }
        float T = sample(&tq, rpm);
        tab[n] = (float)(T * p->ratio[g] * FD * invR / p->m);
        n++;
        v = v + STEP;
        if (n >= 92) break;
    }
    float vend = v;
    for (int k = n - 1; k < 92; k++) if (k >= 0) tab[k] = 0;
    Curve tmp = { n, 0, vend, (float)(n - 1) / vend, tab };
    for (int i = 0; i < 64; i++) out[i] = sample(&tmp, (float)i * vend / 63);
    return vend;
}

static float accel_raw(const Phys *p, const Curve *c) {
    float s = 0, v = 0;
    for (;;) {
        float a = sample(c, v), d = v * p->cd * v / p->m;
        if (a < d) return s;
        s = s + (a - d) * STEP;
        v = v + STEP;
        if (!(v < VMAX)) return s;
    }
}

/* 0x5b4e31–0x5b4ef1 uses the full acceleration curve with the fitted
 * combined torque, ending when drag exceeds acceleration. */
static float shift_score(const Phys *p) {
    float table[64];
    float end=accel_curve(p,table);
    Curve curve={64,0,end,63/end,table};
    float score=0.0f;
    for(float speed=0.0f;speed<=end;speed+=STEP) {
        float resistance=speed*p->cd*speed/p->m;
        float acceleration=sample(&curve,speed);
        if(acceleration<resistance)break;
        score+=(acceleration-resistance)*STEP;
    }
    return score;
}

static Phys driven_phys(const DrvCar *car,float drag) {
    Phys p = {.m=car->mass,.rd=car->rear_share,.cd=drag,
              .rF=car->wheel_radius[0],.rR=car->wheel_radius[2],
              .fdF=car->final_front,.fdR=car->final_rear,
              .idle=car->idle_rpm,.red=car->shift_rpm,.lim=car->max_rpm,.cnt=car->gear_count};
    memcpy(p.tq,car->torque,sizeof p.tq);
    for(int i=0;i<8;i++)p.ratio[i]=car->ratio[i];
    return p;
}

float crat_shift_score(const DrvCar *car,float drag) {
    Phys p=driven_phys(car,drag);
    return shift_score(&p);
}

static int opponent_scale(float low,float high,float score,float *out) {
    if(!out || !isfinite(low) || !isfinite(high) || high<=low || !isfinite(score))return 0;
    float normalized=(float)(((double)score-low)/(high-low));
    if(!isfinite(normalized))return 0;
    *out=normalized;
    return 1;
}

int crat_normalize_opponent_score(const unsigned char *buf,size_t len,float score,float *out) {
    size_t off,n;
    if(!buf || !find_chunk(buf,0,len,0x34A32u,&off,&n) || n<120)return 0;
    return opponent_scale(rf(buf+off,40),rf(buf+off,44),score,out);
}

int crat_stock_opponent_score(const CratData *d,const char *name,float *out) {
    if(!d || !name || !out)return 0;
    for(int i=0;i<d->n;i++) {
        const unsigned char *at=d->rec+(size_t)i*REC;
        if(strncmp((const char *)at,name,32))continue;
        /* Nonzero flags use a different rebuild branch. */
        if(ri(at,0x844))return 0;
        float torque[9]; Phys p;
        for(int j=0;j<9;j++)torque[j]=(float)((double)rf(at,0x310+4*j)+rf(at,0x334+4*j));
        phys(at,torque,&p);
        return opponent_scale(d->range[10],d->range[11],shift_score(&p),out);
    }
    return 0;
}

static float top_raw(const Phys *p, const Curve *c) {
    float v = c->x0;
    while (v <= c->x1) {
        float a = sample(c, v), d = v * p->cd * v / p->m;
        if (d > a) break;
        v = v + STEP;
    }
    if (p->vlim > 0) {
        float l = (float)(p->vlim * 0.4470272660255432f);
        if (l < v) return l;
    }
    return v;
}

float crat_top_speed(const DrvCar *car,float drag,float governor_mph) {
    Phys p=driven_phys(car,drag);
    p.vlim=governor_mph;
    float table[64],end=accel_curve(&p,table);
    Curve curve={64,0,end,63/end,table};
    return top_raw(&p,&curve);
}

static double nrm(const CratData *d, double x, int k) {
    double lo = d->range[2 * k], hi = d->range[2 * k + 1];
    return (x - lo) / (hi - lo);
}
static float clampr(double x) { return x <= 0.03 ? 0.03f : (x > 1.0 ? 1.0f : (float)x); }

static float handling(const CratData *d, const unsigned char *at) {
    static const double W[9] = { 0.14, 0.10, 0.15, 0.15, 0.10, 0.15, 0.15, 0.08, 0.08 };
    double m = rf(at, 0x220), im = 1.0 / m, t[9];
    double S = (double)rf(at, 0x1ec) + rf(at, 0x1f0) + rf(at, 0x20c) + rf(at, 0x210);
    t[0] = nrm(d, S * 0.5 * im * 0.5, 7);
    t[1] = nrm(d, (0.65 * rf(at, 0x384) + 0.35 * rf(at, 0x388)) * im, 8);
    double C = (double)rf(at, 0x2a4) * rf(at, 0x2a0) + rf(at, 0x2b0);
    double D = (double)rf(at, 0x284) * rf(at, 0x280) + rf(at, 0x290);
    t[2] = nrm(d, (C + D) * 0.5 * im * 0.5, 6);
    t[3] = 1 - nrm(d, m, 9);
    double rd = rf(at, 0x2d0);
    t[4] = rd > 0.6 ? (1 - rd) * 2.5 : (rd + 0.2) * 1.25;
    t[5] = 1 - nrm(d, rf(at, 0x118), 10);
    t[6] = 1 - nrm(d, rf(at, 0x270), 11);
    t[7] = nrm(d, rf(at, 0x374), 12);
    t[8] = nrm(d, rf(at, 0x378), 13);
    double s = 0;
    for (int i = 0; i < 9; i++) s += W[i] * t[i];
    return clampr(s);
}

static float unit(double share) {
    return share < 0 ? 0 : share > 1 ? 1 : (float)share;
}

/* 0x5a6580 sums in package order. The category level uses the mean axis
 * share, while the builders can also consume each axis individually. */
static float part_shares(const CratData *d, const CratParts *parts, int cat, int axes, float share[3]) {
    for (int level = 0; level < 3; level++) {
        const Package *pkg = &d->package[cat][level];
        for (unsigned j = 0; j < pkg->count; j++) {
            const PartShare *p = &pkg->part[j];
            if (!(parts->components[p->id / 32] & (UINT32_C(1) << (p->id % 32)))) continue;
            for (int a = 0; a < axes; a++) {
                if (p->share[a] != -1) share[a] += p->share[a];
            }
        }
    }
    double sum = 0;
    for (int a = 0; a < axes; a++) sum += share[a];
    if (sum < 0 || sum > axes) {
        sum = 0;
        for (int a = 0; a < axes; a++) {
            share[a] = unit(share[a]);
            sum += share[a];
        }
    }
    return (float)(3 * sum / axes);
}

/* The editor reads cached levels before rebuilding the edited vehicle. */
int crat_aero_preview(const CratData *d, const CratParts *previous, CratParts *edited) {
    if (!d || !previous || !edited || !d->have_packages) return 0;
    float a0[3] = {0}, a5[3] = {0}, a8[3] = {0};
    float v0 = part_shares(d, previous, WEIGHT, 1, a0);
    float v5 = part_shares(d, previous, SUSPENSION, 3, a5);
    float v8 = part_shares(d, previous, TIRES, 1, a8);
    if (!isfinite(v0) || !isfinite(v5) || !isfinite(v8)) return 0;
    const float third = 0x1.555556p-2f;
    float first = (float)((double)v8 * third);
    float pair = (float)((double)v5 * third + first);
    float target = (float)(((double)v0 * third + pair) * third);
    if (!isfinite(target)) return 0;
    if (target < 0) target = 0;
    if (target > 1) target = 1;
    return crat_aero_package(d, target, edited);
}

static void put_float(unsigned char *at, int offset, float value) {
    memcpy(at + offset, &value, sizeof value);
}

static void add_float(unsigned char *at, int offset, double delta) {
    put_float(at, offset, (float)(rf(at, offset) + delta));
}

static double lerp(double stock, double target, float share) {
    return stock + (target - stock) * share;
}

static void blend(unsigned char *at, int offset, int target, float share) {
    put_float(at, offset, (float)lerp(rf(at, offset), rf(at, target), share));
}

/* Apply only the fields read by the three rating routines. Offsets here
 * refer to the car record, including its 0x110-byte header. */
static int upgrade_record(const CratData *d, const CratParts *parts, unsigned char *at,
                          float torque[9]) {
    static const int axes[CATEGORY_COUNT] = { 1, 3, 2, 1, 1, 3, 1, 1, 1, 2 };
    float u[CATEGORY_COUNT][3] = {{0}};
    float level[CATEGORY_COUNT];
    for (int cat = 0; cat < CATEGORY_COUNT; cat++)
        level[cat] = part_shares(d, parts, cat, axes[cat], u[cat]);

    put_float(at, 0x220, (float)(rf(at, 0x220) * lerp(1, rf(at, 0x450), u[WEIGHT][0])));
    blend(at, 0x270, 0x458, u[WEIGHT][0]);

    int gear_level = (int)(3.0 * u[TRANSMISSION][2] + 0.5);
    if (level[TRANSMISSION] > 0 && gear_level >= 1 && gear_level <= 3) {
        int gear = 0x460 + 0x40 * (gear_level - 1);
        memcpy(at + 0x2c8, at + gear + 8, 12);
        memcpy(at + 0x2e0, at + gear + 0x20, 32);
        int count = 0;
        while (count < 6 && rf(at, 0x2e8 + count * 4) != 0) count++;
        memcpy(at + 0x2d8, &count, sizeof count);
    }

    blend(at, 0x3b0, 0x690, u[NITROUS][0]);
    blend(at, 0x3bc, 0x69c, u[NITROUS][1]);

    for (int i = 0; i < 9; i++) {
        int o = i * 4;
        double turbo = lerp(rf(at, 0x334 + o), rf(at, 0x620 + o), u[TURBO][0]);
        float engine = (float)(rf(at, 0x310 + o) + (double)u[ENGINE][0] * rf(at, 0x530 + o));
        float combined = (float)(engine + turbo);
        torque[i] = (float)(combined + (double)u[ECU][0] * rf(at, 0x5f0 + o));
    }

    add_float(at, 0x118, -(double)u[SUSPENSION][0] * rf(at, 0x710));
    for (int axle = 0; axle < 2; axle++) {
        int o = axle * 0x20;
        blend(at, 0x280 + o, 0x6d0 + o, u[SUSPENSION][0]);
        blend(at, 0x284 + o, 0x6d4 + o, u[SUSPENSION][0]);
        blend(at, 0x290 + o, 0x6e0 + o, u[SUSPENSION][1]);
        blend(at, 0x1ec + o, 0x65c + o, u[TIRES][0]);
        blend(at, 0x1f0 + o, 0x660 + o, u[TIRES][0]);
    }
    blend(at, 0x384, 0x6c0, u[BRAKES][0]);
    blend(at, 0x388, 0x6c4, u[BRAKES][0]);

    if (parts->components[1] & ((UINT32_C(1) << (45 - 32)) |
                                (UINT32_C(1) << (46 - 32)) |
                                (UINT32_C(1) << (51 - 32))))
        put_float(at, 0x3a0, 0);
    int ecu_level = (int)(level[ECU] + 0.5);
    if (ecu_level >= 1 && ecu_level <= 3) {
        for (int o = 0; o < 12; o += 4)
            add_float(at, 0x300 + o, rf(at, 0x560 + 0x40 * (ecu_level - 1) + o));
    }

    add_float(at, 0x374, (double)u[AERO][0] * ((double)rf(at, 0x6a0) + rf(at, 0x6b0)));
    add_float(at, 0x378, (double)u[AERO][1] * ((double)rf(at, 0x6a4) + rf(at, 0x6b4)));
    return (int)(level[TRANSMISSION] + 0.5);
}

static void apply_uniques(unsigned char *at, unsigned unique, float torque[9]) {
    if (unique & CRAT_UNIQUE_WEIGHT)
        put_float(at, 0x220, (float)(rf(at, 0x220) * (1.0 - rf(at, 0x3c0))));
    if (unique & CRAT_UNIQUE_TRANSMISSION) put_float(at, 0x2d0, rf(at, 0x3c4));
    if (unique & CRAT_UNIQUE_NITROUS) add_float(at, 0x3bc, rf(at, 0x3c8));
    if (unique & CRAT_UNIQUE_BRAKES) add_float(at, 0x384, rf(at, 0x3cc));
    if (unique & CRAT_UNIQUE_TIRES) {
        add_float(at, 0x1ec, rf(at, 0x3d0));
        add_float(at, 0x20c, rf(at, 0x3d4));
        add_float(at, 0x1f0, rf(at, 0x3d8));
        add_float(at, 0x210, rf(at, 0x3dc));
    }
    for (int i = 0; i < 9; i++) {
        int o = i * 4;
        double add = 0;
        if (unique & CRAT_UNIQUE_ENGINE) add += rf(at, 0x3e0 + o);
        if (unique & CRAT_UNIQUE_ECU) add += rf(at, 0x404 + o);
        if (unique & CRAT_UNIQUE_TURBO) add += rf(at, 0x428 + o);
        torque[i] = (float)(torque[i] + add);
    }
}

int crat_rating_parts(const CratData *d, const char *car_name, const CratParts *parts, float out[3]) {
    if (parts && !d->have_packages &&
        (parts->components[0] || parts->components[1] || parts->components[2])) return 0;
    for (int i = 0; i < d->n; i++) {
        const unsigned char *at = d->rec + (size_t)i * REC;
        if (strncmp((const char *)at, car_name, 32) != 0) continue;
        unsigned char upgraded[REC];
        float torque[9];
        int transmission = 0;
        if (parts) {
            memcpy(upgraded, at, sizeof upgraded);
            transmission = upgrade_record(d, parts, upgraded, torque);
            apply_uniques(upgraded, parts->unique, torque);
            at = upgraded;
        } else {
            for (int j = 0; j < 9; j++)
                torque[j] = (float)((double)rf(at, 0x310 + 4 * j) + rf(at, 0x334 + 4 * j));
        }
        Phys p;
        float tab[64];
        phys(at, torque, &p);
        float vend = accel_curve(&p, tab);
        Curve c = { 64, 0, vend, 63 / vend, tab };
        float ar = accel_raw(&p, &c), tr = top_raw(&p, &c);
        out[0] = clampr(nrm(d, ar, 1) * (1 - (0.08 + 0.1)) + nrm(d, p.P, 4) * 0.1 +
                       transmission * (0.08 / 3));
        out[1] = clampr(nrm(d, tr, 0) * (1 - 0.085) + nrm(d, p.P, 4) * 0.085);
        out[2] = handling(d, at);
        return 1;
    }
    return 0;
}

int crat_engine_peaks(const CratData *d, const char *car_name, const CratParts *parts, float peak[2], float bar[2]) {
    if (!d || !car_name || !parts || !peak || !bar) return 0;
    if (!d->have_packages && (parts->components[0] || parts->components[1] || parts->components[2])) return 0;
    for (int i = 0; i < d->n; i++) {
        const unsigned char *at = d->rec + (size_t)i * REC;
        if (strncmp((const char *)at, car_name, 32) != 0) continue;
        unsigned char upgraded[REC];
        float torque[9];
        memcpy(upgraded, at, sizeof upgraded);
        upgrade_record(d, parts, upgraded, torque);
        apply_uniques(upgraded, parts->unique, torque);
        float idle = rf(upgraded, 0x300), limit = rf(upgraded, 0x308), best[2] = {0, 0};
        if (!isfinite(idle) || !isfinite(limit) || limit <= idle || limit - idle > 100000) return 0;
        for (float rpm = idle; rpm < limit; rpm += 50) {
            float at9 = (rpm - idle) * 8 / (limit - idle);
            int k = at9 >= 7 ? 7 : (int)at9;
            float t = torque[k] + (torque[k + 1] - torque[k]) * (at9 - k), p = t * 1000 * rpm * 0.000104712039f;
            if (t > best[0]) best[0] = t;
            if (p > best[1]) best[1] = p;
        }
        for (int k = 0; k < 2; k++) {   /* 0x86b3e0 torque in kNm, 0x86b3e8 power in kW */
            double share = nrm(d, best[k], 2 + k);
            if (!isfinite(share)) return 0;
            bar[k] = unit(share);
        }
        peak[0] = best[0] * 1000;
        peak[1] = best[1];
        return 1;
    }
    return 0;
}

int crat_rating(const CratData *d, const char *car_name, float out[3]) {
    return crat_rating_parts(d, car_name, NULL, out);
}

/* scenery_cull.h -- which scenery placements each view may draw.
 *
 * The original tests every placement against data the world artists baked:
 * the section list of the zone the camera is in, view flags, and one bit per
 * 32 m cell saying "hidden from here" (docs/parity/SCENERY-CULLING.md). Our
 * placements are merged into batches, so a batch keeps the index range of every
 * piece and each view draws the ranges it may see. Everything is read from the user's files at load time.
 *
 * Header-only and GL-free: tools/scenery_cull_test.c drives it directly. */
#ifndef OPENUG2_SCENERY_CULL_H
#define OPENUG2_SCENERY_CULL_H

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Views, as bits of N2Batch.scenery_hidden. */
enum { SCV_MAIN = 1, SCV_REFLECTION = 2, SCV_MIRROR = 4, SCV_CUBE = 8, SCV_ALL = 15,
       SCV_KEEP_BODIES = 0x10,   /* request only: see scenery_pair_parts */
       SCV_EVERYWHERE = 0x80 };   /* placements only: no zone list and no hidden cell applies */
/* Placement flags (0x34103 +0x1a), tested at 0x5d65bc. */
enum { SCF_NOT_MAIN = 0x02, SCF_OFF = 0x10, SCF_MIRROR = 0x20, SCF_OFFSCREEN = 0x40, SCF_ROAD = 0x400 };
/* Eyes that cull on their own position. The road reflection shares the main one. */
enum { SCE_MAIN, SCE_MIRROR, SCE_CUBE, SCE_COUNT };

#define SCENERY_SECTIONS 4096
#define SCENERY_ROW 128            /* 32 x 32 cells, one bit each */
#define SCENERY_ALWAYS_LO 2600     /* sections drawn from every zone (0x5e9724) */
#define SCENERY_ALWAYS_HI 2700
#define SCENERY_ZONE_SLACK 0.1f    /* how far outside a zone still counts (0x784358) */

typedef struct { uint16_t section; uint8_t views; } SceneryPlacement;
typedef struct { int placement, next; } SceneryNode;   /* next: 1-based node, 0 = end */
typedef struct {
    int id, nxy;
    float bb[4];
    float *xy;
    uint32_t sections[SCENERY_SECTIONS / 32];
} SceneryZone;

/* One piece of a building made of a body and separate window sheets. */
typedef struct { int at[3], placement, sheet; } SceneryPart;

typedef struct {
    SceneryPlacement *place;
    unsigned char *rows;           /* SCENERY_ROW bytes per placement; all zero = never hidden */
    int nplace, placecap;
    SceneryNode *node;             /* node[0] unused; N2Mesh.scenery_node starts a list */
    int nnode, nodecap;
    SceneryZone *zone;
    int nzone, zonecap;
    SceneryPart *part;             /* after pairing: sorted by place, body and sheet both present */
    int npart, partcap;
    unsigned char ignore_rows[2048];   /* 128 x 128 cells where the hidden bits are not used */
} SceneryRecords;

/* Views a placement can appear in at all: flags, plus the model each view draws.
 * The off-screen views use the third model, or the second for road pieces; the
 * road reflection never draws road pieces (0x5d6b8b). */
static inline unsigned scenery_views(unsigned flags, int has_second, int has_third) {
    unsigned v = flags & SCF_NOT_MAIN ? 0 : SCV_MAIN;
    int road = (flags & SCF_ROAD) != 0;
    if (!(flags & SCF_OFFSCREEN) || !(road ? has_second : has_third)) return v;
    v |= SCV_CUBE;
    if (!road) v |= SCV_REFLECTION;
    if (flags & SCF_MIRROR) v |= SCV_MIRROR;
    return v;
}

/* World animations (doors, planes, crane arms, the searchlights): switched off as
 * scenery and in no scenery group, because the animation system draws them. The
 * retail captures have them in the main view only, from any zone. */
#define SCENERY_ANIMATED_VIEWS (SCV_MAIN | SCV_EVERYWHERE)

static inline void scenery_records_free(SceneryRecords *r) {
    if (!r) return;
    for (int i = 0; i < r->nzone; i++) free(r->zone[i].xy);
    free(r->place); free(r->rows); free(r->node); free(r->zone); free(r->part);
    memset(r, 0, sizeof *r);
}

/* Returns the placement index, or -1 without memory. row may be NULL. */
static inline int scenery_add_placement(SceneryRecords *r, unsigned section, unsigned views,
                                        const unsigned char *row) {
    if (r->nplace == r->placecap) {
        int cap = r->placecap ? r->placecap * 2 : 4096;
        SceneryPlacement *p = (SceneryPlacement *)realloc(r->place, (size_t)cap * sizeof *p);
        if (!p) return -1;
        r->place = p;
        unsigned char *b = (unsigned char *)realloc(r->rows, (size_t)cap * SCENERY_ROW);
        if (!b) return -1;
        r->rows = b;
        r->placecap = cap;
    }
    r->place[r->nplace].section = (uint16_t)section;
    r->place[r->nplace].views = (uint8_t)views;
    if (row) memcpy(r->rows + (size_t)r->nplace * SCENERY_ROW, row, SCENERY_ROW);
    else memset(r->rows + (size_t)r->nplace * SCENERY_ROW, 0, SCENERY_ROW);
    return r->nplace++;
}

/* Puts placement in front of list `next`; returns the new list, 0 without memory
 * (and a mesh without a list is always drawn). */
static inline int scenery_add_node(SceneryRecords *r, int placement, int next) {
    if (r->nnode + 1 >= r->nodecap) {
        int cap = r->nodecap ? r->nodecap * 2 : 8192;
        SceneryNode *n = (SceneryNode *)realloc(r->node, (size_t)cap * sizeof *n);
        if (!n) return 0;
        r->node = n; r->nodecap = cap;
    }
    int i = ++r->nnode;
    r->node[i].placement = placement; r->node[i].next = next;
    return i;
}

/* Remembers a building piece. A building is several placements at one spot: XB_
 * bodies, and lit window sheets with Window in the name. Pieces at the world
 * origin carry their place in the vertices and cannot be paired. */
static inline int scenery_add_part(SceneryRecords *r, int placement, const char *name, float x, float y, float z) {
    if (strncmp(name, "XB_", 3) || (x == 0 && y == 0 && z == 0) ||
        !(fabsf(x) < 1e6f && fabsf(y) < 1e6f && fabsf(z) < 1e6f)) return 1;
    if (r->npart == r->partcap) {
        int cap = r->partcap ? r->partcap * 2 : 1024;
        SceneryPart *p = (SceneryPart *)realloc(r->part, (size_t)cap * sizeof *p);
        if (!p) return 0;
        r->part = p; r->partcap = cap;
    }
    r->part[r->npart++] = (SceneryPart){ { (int)lrintf(x * 10), (int)lrintf(y * 10), (int)lrintf(z * 10) },
                                         placement, strstr(name, "Window") != NULL };
    return 1;
}

static inline int scenery_part_cmp(const void *a, const void *b) {
    const SceneryPart *p = (const SceneryPart *)a, *q = (const SceneryPart *)b;
    for (int i = 0; i < 3; i++) if (p->at[i] != q->at[i]) return p->at[i] < q->at[i] ? -1 : 1;
    return (p->placement > q->placement) - (p->placement < q->placement);
}

/* Keeps the pieces of buildings that have both a body and a sheet. Some zones list
 * a sheet without any body of its building, so the windows hang in the air.
 * SCV_KEEP_BODIES draws the bodies there; the original has no such rule. */
static inline void scenery_pair_parts(SceneryRecords *r) {
    int out = 0;
    if (r->npart) qsort(r->part, (size_t)r->npart, sizeof *r->part, scenery_part_cmp);
    for (int a = 0, b; a < r->npart; a = b) {
        int kinds = 0;
        for (b = a; b < r->npart && !memcmp(r->part[b].at, r->part[a].at, sizeof r->part[a].at); b++)
            kinds |= 1 << r->part[b].sheet;
        if (kinds == 3) for (int i = a; i < b; i++) r->part[out++] = r->part[i];
    }
    r->npart = out;
}

/* One mesh stands for two identical ones: the union of their placements. A mesh
 * without a list is always drawn, so the union with it is too. The lists must
 * not share nodes. */
static inline int scenery_join(SceneryRecords *r, int a, int b) {
    if (!a || !b || !r->node) return 0;
    int end = a;
    while (r->node[end].next) end = r->node[end].next;
    r->node[end].next = b;
    return a;
}

/* Zone polygon with its section list; ids outside the table are ignored. */
static inline int scenery_add_zone(SceneryRecords *r, int id, const float *xy, int nxy,
                                   const unsigned char *sections, int count) {
    if (nxy < 3) return 1;
    if (r->nzone == r->zonecap) {
        int cap = r->zonecap ? r->zonecap * 2 : 64;
        SceneryZone *z = (SceneryZone *)realloc(r->zone, (size_t)cap * sizeof *z);
        if (!z) return 0;
        r->zone = z; r->zonecap = cap;
    }
    SceneryZone *z = r->zone + r->nzone;
    memset(z, 0, sizeof *z);
    z->xy = (float *)malloc((size_t)nxy * 2 * sizeof *z->xy);
    if (!z->xy) return 0;
    memcpy(z->xy, xy, (size_t)nxy * 2 * sizeof *z->xy);
    z->id = id; z->nxy = nxy;
    z->bb[0] = z->bb[2] = xy[0]; z->bb[1] = z->bb[3] = xy[1];
    for (int i = 1; i < nxy; i++) {
        z->bb[0] = fminf(z->bb[0], xy[2*i]); z->bb[2] = fmaxf(z->bb[2], xy[2*i]);
        z->bb[1] = fminf(z->bb[1], xy[2*i+1]); z->bb[3] = fmaxf(z->bb[3], xy[2*i+1]);
    }
    for (int s = SCENERY_ALWAYS_LO; s < SCENERY_ALWAYS_HI; s++) z->sections[s >> 5] |= 1u << (s & 31);
    for (int i = 0; i < count; i++) {
        int s = (int16_t)(sections[2*i] | sections[2*i+1] << 8);
        if (s >= 0 && s < SCENERY_SECTIONS) z->sections[s >> 5] |= 1u << (s & 31);
    }
    r->nzone++;
    return 1;
}

/* 32 m cell of a world position on a 128 x 128 torus; the hidden bits use its low
 * five bits per axis. Truncates toward zero like the original (0x75bed4). */
static inline int scenery_cell(float x, float y) {
    return (((int)y >> 5) & 127) << 7 | (((int)x >> 5) & 127);
}
static inline int scenery_row_bit(int cell) { return (cell >> 7 & 31) << 5 | (cell & 31); }

/* Cells of PrecullerBooBooScript.hoo (0x5db110): lines
 * "BOOBOO: TRACK ZONE SET|CLR Pos = X, Y, Z ...". */
static inline void scenery_read_ignored(SceneryRecords *r, const char *text, long len, const char *track) {
    for (long p = 0; text && p < len;) {
        long e = p;
        while (e < len && text[e] != '\n') e++;
        char line[256], name[32], word[8]; float x, y;
        long n = e - p < (long)sizeof line - 1 ? e - p : (long)sizeof line - 1;
        memcpy(line, text + p, (size_t)n); line[n] = 0;
        p = e + 1;
        if (sscanf(line, " BOOBOO: %31s %*s %7s", name, word) != 2 || strcmp(name, track)) continue;
        const char *pos = strstr(line, "Pos");
        pos = pos ? strchr(pos, '=') : NULL;
        if (!pos || sscanf(pos + 1, " %f , %f", &x, &y) != 2 ||
            !(fabsf(x) < 1e6f) || !(fabsf(y) < 1e6f)) continue;
        int cell = scenery_cell(x, y), bit = 1 << (cell & 7);
        if (!strcmp(word, "SET")) r->ignore_rows[cell >> 3] |= (unsigned char)bit;
        else if (!strcmp(word, "CLR")) r->ignore_rows[cell >> 3] &= (unsigned char)~bit;
    }
}

static inline int scenery_in_zone(const SceneryZone *z, float x, float y, float slack) {
    if (x < z->bb[0] - slack || x > z->bb[2] + slack || y < z->bb[1] - slack || y > z->bb[3] + slack) return 0;
    int inside = 0;
    for (int i = 0, j = z->nxy - 1; i < z->nxy; j = i++) {
        float ax = z->xy[2*i], ay = z->xy[2*i+1], bx = z->xy[2*j], by = z->xy[2*j+1];
        if ((ay > y) != (by > y) && x < (bx - ax) * (y - ay) / (by - ay) + ax) inside = !inside;
        if (slack > 0) {
            float ux = bx - ax, uy = by - ay, d = ux*ux + uy*uy;
            float t = d > 0 ? ((x - ax)*ux + (y - ay)*uy) / d : 0;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            float dx = ax + t*ux - x, dy = ay + t*uy - y;
            if (dx*dx + dy*dy < slack*slack) return 1;
        }
    }
    return inside;
}

/* Zone index at (x, y), -1 for none. `last` is tried first, as the original
 * keeps the most recent zone at the head of its list (0x5e0166). */
static inline int scenery_find_zone(const SceneryRecords *r, float x, float y, int last) {
    if (last >= 0 && last < r->nzone && scenery_in_zone(r->zone + last, x, y, 0)) return last;
    for (int i = 0; i < r->nzone; i++) if (scenery_in_zone(r->zone + i, x, y, 0)) return i;
    for (int i = 0; i < r->nzone; i++) if (scenery_in_zone(r->zone + i, x, y, SCENERY_ZONE_SLACK)) return i;
    return -1;
}

/* ---- per batch ---- */
/* A run of a batch's indices whose pieces stand for the same placements. */
typedef struct { int first, count; unsigned char hidden; } SceneryRange;

typedef struct {
    int nbatch, nrange;
    int *start;                    /* ranges of batch b: range[start[b]..start[b+1]) */
    SceneryRange *range;
    int *first, *member;           /* placements of range r: member[first[r]..first[r+1]), none = always drawn */
    unsigned char *seen;           /* scratch, one per placement */
    unsigned char *hidden;         /* per batch: SCV_* views that see none of it */
    unsigned char *partial;        /* per batch: SCV_* views that see only some ranges */
    struct { int zone, cell, keep; } eye[SCE_COUNT];   /* zone -1: everything visible */
    int untracked;                 /* ranges without a placement */
} SceneryBatches;

static inline void scenery_batches_free(SceneryBatches *s) {
    if (!s) return;
    free(s->start); free(s->range); free(s->first); free(s->member);
    free(s->seen); free(s->hidden); free(s->partial);
    memset(s, 0, sizeof *s);
    for (int i = 0; i < SCE_COUNT; i++) s->eye[i].zone = s->eye[i].cell = -1;
}

static inline int scenery_int_cmp(const void *a, const void *b) {
    int x = *(const int *)a, y = *(const int *)b;
    return x < y ? -1 : x > y;
}

/* list[m] is the placement list of mesh m, batch[m] its batch (-1: none) and
 * nidx[m] its index count. A batch holds its meshes in ascending order.
 * Returns 0 without memory, leaving an empty set that hides nothing. */
static inline int scenery_batches_build(SceneryBatches *s, const SceneryRecords *r, const int *list,
                                        const int *batch, const int *nidx, int nmesh, int nbatch) {
    memset(s, 0, sizeof *s);
    for (int i = 0; i < SCE_COUNT; i++) s->eye[i].zone = s->eye[i].cell = -1;
    if (nbatch <= 0 || nmesh <= 0 || r->nplace <= 0) return 1;
    size_t total = 1;
    int used = 0, *order = (int *)malloc((size_t)nmesh * sizeof *order);
    int *at = (int *)calloc((size_t)nbatch + 1, sizeof *at);
    if (!order || !at) goto fail;
    for (int m = 0; m < nmesh; m++) {
        if (batch[m] < 0 || batch[m] >= nbatch) continue;
        at[batch[m] + 1]++; used++;
        for (int n = list[m]; n; n = r->node[n].next) total++;
    }
    for (int b = 0; b < nbatch; b++) at[b+1] += at[b];
    for (int m = 0; m < nmesh; m++)
        if (batch[m] >= 0 && batch[m] < nbatch) order[at[batch[m]]++] = m;   /* at[b] is now the end of b */
    s->start = (int *)calloc((size_t)nbatch + 1, sizeof *s->start);
    s->range = (SceneryRange *)calloc((size_t)used + 1, sizeof *s->range);
    s->first = (int *)calloc((size_t)used + 1, sizeof *s->first);
    s->member = (int *)malloc(total * sizeof *s->member);
    s->seen = (unsigned char *)calloc((size_t)r->nplace, 1);
    s->hidden = (unsigned char *)calloc((size_t)nbatch, 1);
    s->partial = (unsigned char *)calloc((size_t)nbatch, 1);
    if (!s->start || !s->range || !s->first || !s->member || !s->seen || !s->hidden || !s->partial) goto fail;
    int nr = 0, out = 0, k = 0;
    for (int b = 0; b < nbatch; b++) {
        s->start[b] = nr;
        for (int index = 0; k < at[b]; k++) {
            int m = order[k], a = out;
            for (int n = list[m]; n; n = r->node[n].next) s->member[out++] = r->node[n].placement;
            qsort(s->member + a, (size_t)(out - a), sizeof *s->member, scenery_int_cmp);
            int e = a;
            for (int i = a; i < out; i++) if (i == a || s->member[i] != s->member[i-1]) s->member[e++] = s->member[i];
            out = e;
            /* Material slices of one piece follow each other: one range. */
            int prev = nr > s->start[b] ? s->first[nr-1] : -1;
            if (prev >= 0 && a - prev == out - a &&
                !memcmp(s->member + prev, s->member + a, (size_t)(out - a) * sizeof *s->member)) {
                s->range[nr-1].count += nidx[m]; out = a;
            } else {
                if (a == out) s->untracked++;
                s->first[nr] = a; s->range[nr].first = index; s->range[nr].count = nidx[m];
                nr++;
            }
            index += nidx[m];
        }
    }
    s->start[nbatch] = nr; s->first[nr] = out;
    s->nbatch = nbatch; s->nrange = nr;
    free(order); free(at);
    return 1;
fail:
    free(order); free(at);
    scenery_batches_free(s);
    return 0;
}

static inline unsigned scenery_eye_views(int eye) {
    return eye == SCE_MAIN ? SCV_MAIN | SCV_REFLECTION : eye == SCE_MIRROR ? SCV_MIRROR : SCV_CUBE;
}

/* Brings the views of one eye up to date. on = 0, or a position outside every
 * zone, shows everything; on with SCV_KEEP_BODIES also completes buildings whose
 * window sheets are listed alone (main view). Returns 1 when `hidden` was rewritten, which only
 * happens when the zone or the cell changed. No allocation. */
static inline int scenery_batches_update(SceneryBatches *s, const SceneryRecords *r, int eye,
                                         float x, float y, int on) {
    if (s->nbatch <= 0) return 0;
    int zone = -1, cell = -1;
    if (on && fabsf(x) < 1e6f && fabsf(y) < 1e6f) zone = scenery_find_zone(r, x, y, s->eye[eye].zone);
    if (zone >= 0) cell = scenery_cell(x, y);
    int bodies = eye == SCE_MAIN && (on & SCV_KEEP_BODIES);
    if (zone == s->eye[eye].zone && cell == s->eye[eye].cell && bodies == s->eye[eye].keep) return 0;
    s->eye[eye].zone = zone; s->eye[eye].cell = cell; s->eye[eye].keep = bodies;
    unsigned mask = scenery_eye_views(eye), keep = SCV_ALL & ~mask;
    if (zone < 0) {
        for (int b = 0; b < s->nbatch; b++) { s->hidden[b] &= (unsigned char)keep; s->partial[b] &= (unsigned char)keep; }
        return 1;
    }
    const uint32_t *listed = r->zone[zone].sections;
    int use_rows = !(r->ignore_rows[cell >> 3] >> (cell & 7) & 1);
    int bit = scenery_row_bit(cell), byte = bit >> 3, shift = bit & 7;
    for (int i = 0; i < r->nplace; i++) {
        unsigned sec = r->place[i].section, v = r->place[i].views & mask;
        if (v && !(r->place[i].views & SCV_EVERYWHERE) && (sec >= SCENERY_SECTIONS || !(listed[sec >> 5] >> (sec & 31) & 1) ||
                  (use_rows && r->rows[(size_t)i * SCENERY_ROW + (size_t)byte] >> shift & 1))) v = 0;
        s->seen[i] = (unsigned char)v;
    }
    for (int a = 0, b; bodies && a < r->npart; a = b) {
        int sheet = 0, body = 0;
        for (b = a; b < r->npart && !memcmp(r->part[b].at, r->part[a].at, sizeof r->part[a].at); b++)
            if (s->seen[r->part[b].placement] & SCV_MAIN) *(r->part[b].sheet ? &sheet : &body) = 1;
        if (!sheet || body) continue;
        for (int i = a; i < b; i++)
            if (!r->part[i].sheet) s->seen[r->part[i].placement] |= r->place[r->part[i].placement].views & SCV_MAIN;
    }
    for (int b = 0; b < s->nbatch; b++) {
        unsigned any = 0, all = mask;
        for (int q = s->start[b]; q < s->start[b+1]; q++) {
            int m = s->first[q], e = s->first[q+1];
            unsigned v = m == e ? mask : 0;
            for (; m < e && v != mask; m++) v |= s->seen[s->member[m]];
            s->range[q].hidden = (unsigned char)((s->range[q].hidden & keep) | (mask & ~v));
            any |= v; all &= v;
        }
        s->hidden[b] = (unsigned char)((s->hidden[b] & keep) | (mask & ~any));
        s->partial[b] = (unsigned char)((s->partial[b] & keep) | (any & ~all));
    }
    return 1;
}

#endif

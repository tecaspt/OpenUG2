/* split_view.h -- pure helpers for the two-player split screen: the view layout, the streaming centre for the
 * legacy streaming centre, union selection, and the per-view performance budget. No SDL, no GL, no world types. */
#ifndef OPENUG2_SPLIT_VIEW_H
#define OPENUG2_SPLIT_VIEW_H
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Effects updated before drawing consume their tick budget in the first world pass. */
static inline int sv_effect_ticks(int view, int ticks) { return view ? 0 : ticks; }
/* Only the first view can emit a fresh burst. Off discards the event. */
static inline float sv_effect_burst(int view, int particles, float burst) {
    return !view && particles ? burst : 0;
}
/* Effects drawn before aging finish their tick budget after the last view. */
static inline int sv_effect_age_ticks(int view, int views, int ticks) {
    return views < 2 || view ? ticks : 0;
}

typedef struct SvRect { int x, y, w, h; } SvRect;

/* Lays out `views` (1 or 2; other values are clamped) views in a w x h target. One view fills it. Two views are
 * stacked, player 1 on top: both are w x (h / 2), the top at y 0 and the bottom flush with the bottom edge, so an odd h
 * leaves a one pixel divider row between them. Returns the number of views written, 0 for a non-positive size. */
int sv_layout(int views, int w, int h, SvRect out[2]);

typedef struct SvStream {
    float center[2];        /* where the resident disc should be centred, snapped to the cell grid */
    int uncovered_mask;     /* bit i set: player i lies outside the coverage radius of `center` */
    float separation;       /* distance between the players */
} SvStream;

/* Streaming centre for two players p1, p2 (x,y in world units). coverage is the radius the resident disc covers
 * (resident - cell - safety), cell the snap grid. While both players are inside coverage of the snapped midpoint,
 * that is the centre. Otherwise the centre moves toward the leader (0 = player 1, 1 = player 2, decided by the caller
 * from race progress): the leader plus up to coverage - cell along the line to the trailer, snapped; the trailer is then
 * reported in uncovered_mask when still out of reach. Returns 1 when both are covered, else 0. Never fails on
 * non-finite input: it returns 0 with the mask set to both players and the centre at p1. */
int sv_stream_center(const float p1[2], const float p2[2], int leader, float coverage, float cell, SvStream *out);

/* Bounds/disc membership used by the loader and its regression tests. */
static inline int sv_bounds_need(const float bb[4], const float center[2], float radius) {
    float dx = center[0] < bb[0] ? bb[0] - center[0] : center[0] > bb[2] ? center[0] - bb[2] : 0;
    float dy = center[1] < bb[1] ? bb[1] - center[1] : center[1] > bb[3] ? center[1] - bb[3] : 0;
    return dx*dx + dy*dy <= radius*radius;
}
/* Pass zero keeps the old order; pass one appends only the second disc's additions. */
static inline int sv_union_pass(const float bb[4], const float first[2], const float second[2],
                                float radius, int pass) {
    int primary = sv_bounds_need(bb, first, radius);
    return pass ? !primary && second && sv_bounds_need(bb, second, radius) : primary;
}
/* Subtraction avoids overflow. A rejected item consumes no budget. */
static inline int sv_budget_take(size_t *remaining, size_t bytes) {
    if (bytes > *remaining) return 0;
    *remaining -= bytes;
    return 1;
}

enum { SV_PLATFORM_DESKTOP = 0, SV_PLATFORM_PI = 1, SV_PLATFORM_IOS = 2 };

/* Per-view cost cuts applied only while two views are drawn. */
typedef struct SvBudget {
    int mirror;             /* rear-view mirror drawn */
    int road_reflections;
    int headlight_shadows;
    int vista;              /* far vista pass */
    float view_distance;    /* cap in metres */
    int traffic_max;        /* traffic cars alive */
    float render_scale;     /* per-view render scale */
} SvBudget;

SvBudget sv_budget_default(int platform);

#ifdef __cplusplus
}
#endif

#endif

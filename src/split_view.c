/* split_view.c -- see split_view.h. */
#include "split_view.h"

#include <math.h>

int sv_layout(int views, int w, int h, SvRect out[2]) {
    if (w <= 0 || h <= 0 || !out) return 0;
    if (views <= 1) { out[0].x = 0; out[0].y = 0; out[0].w = w; out[0].h = h; return 1; }
    int vh = h / 2;
    if (vh <= 0) { out[0].x = 0; out[0].y = 0; out[0].w = w; out[0].h = h; return 1; }
    out[0].x = 0; out[0].y = 0; out[0].w = w; out[0].h = vh;
    out[1].x = 0; out[1].y = h - vh; out[1].w = w; out[1].h = vh;
    return 2;
}

static float snap(float v, float cell) { return floorf(v / cell + 0.5f) * cell; }

static int outside(const float c[2], const float p[2], float r) {
    float dx = p[0] - c[0], dy = p[1] - c[1];
    return dx * dx + dy * dy > r * r;
}

int sv_stream_center(const float p1[2], const float p2[2], int leader, float coverage, float cell, SvStream *out) {
    if (!out) return 0;
    out->center[0] = p1 ? p1[0] : 0.0f; out->center[1] = p1 ? p1[1] : 0.0f;
    out->uncovered_mask = 3; out->separation = 0.0f;
    if (!p1 || !p2 || !isfinite(p1[0]) || !isfinite(p1[1]) || !isfinite(p2[0]) || !isfinite(p2[1]) ||
        !isfinite(coverage) || !isfinite(cell) || coverage <= 0.0f || cell <= 0.0f) return 0;
    float dx = p2[0] - p1[0], dy = p2[1] - p1[1];
    float sep = sqrtf(dx * dx + dy * dy);
    out->separation = sep;
    float mid[2] = { snap((p1[0] + p2[0]) * 0.5f, cell), snap((p1[1] + p2[1]) * 0.5f, cell) };
    float c[2] = { mid[0], mid[1] };
    if (outside(c, p1, coverage) || outside(c, p2, coverage)) {
        const float *lead = leader ? p2 : p1, *trail = leader ? p1 : p2;
        float tx = trail[0] - lead[0], ty = trail[1] - lead[1];
        float step = coverage - cell;
        if (step < 0.0f) step = 0.0f;
        if (step > sep) step = sep;
        float k = sep > 0.0f ? step / sep : 0.0f;
        c[0] = snap(lead[0] + tx * k, cell);
        c[1] = snap(lead[1] + ty * k, cell);
    }
    out->center[0] = c[0]; out->center[1] = c[1];
    out->uncovered_mask = (outside(c, p1, coverage) ? 1 : 0) | (outside(c, p2, coverage) ? 2 : 0);
    return out->uncovered_mask == 0;
}

SvBudget sv_budget_default(int platform) {
    SvBudget b;
    b.mirror = 0;
    b.road_reflections = 0;
    b.headlight_shadows = 0;
    b.vista = platform == SV_PLATFORM_PI ? 0 : 1;
    b.view_distance = 600.0f;
    b.traffic_max = 4;
    b.render_scale = platform == SV_PLATFORM_PI ? 0.75f : 1.0f;
    return b;
}

/* split_view_test -- the pure two-player helpers of src/split_view.c. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "split_view.h"

static int g_checks, g_fail;
#define CHECK(cond) do { g_checks++; if (!(cond)) { g_fail++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static void smoke_players(void) {
    for (int ticks = 0; ticks <= 3; ticks++) {
        CHECK(sv_effect_ticks(0, ticks) + sv_effect_ticks(1, ticks) == ticks);
        CHECK(sv_effect_age_ticks(0, 2, ticks) == 0);
        CHECK(sv_effect_age_ticks(1, 2, ticks) == ticks);
        CHECK(sv_effect_age_ticks(0, 1, ticks) == ticks);
    }
}

static void section_union(void) {
    const float first[2]={0,0}, second[][2]={{0,0},{5,0},{100,0},{-100,0}};
    const float sections[][4]={{-1,-1,1,1},{4,-1,6,1},{99,-1,101,1},{-101,-1,-99,1}};
    const int expected[][4]={{0,1,-1,-1},{0,1,-1,-1},{0,1,2,-1},{0,1,3,-1}};
    for(int k=0;k<4;k++) {
        int order[4]={-1,-1,-1,-1}, n=0;
        for(int pass=0;pass<2;pass++)for(int i=0;i<4;i++)
            if(sv_union_pass(sections[i],first,second[k],10,pass))order[n++]=i;
        CHECK(!memcmp(order,expected[k],sizeof order));
        /* One view executes precisely the original pass, with no second pass. */
        for(int i=0;i<4;i++) {
            CHECK(sv_union_pass(sections[i],first,NULL,10,0)==sv_bounds_need(sections[i],first,10));
            CHECK(!sv_union_pass(sections[i],first,NULL,10,1));
        }
    }
    size_t bytes=12;
    CHECK(sv_budget_take(&bytes,8) && bytes==4);
    CHECK(!sv_budget_take(&bytes,5) && bytes==4);
    CHECK(sv_budget_take(&bytes,4) && bytes==0);
    CHECK(!sv_budget_take(&bytes,(size_t)-1) && bytes==0);
    const float edge[4]={10,0,10,0};
    CHECK(sv_bounds_need(edge,first,10));
}

int main(void) {
    smoke_players();
    section_union();
    SvRect r[2];
    CHECK(sv_layout(1, 1280, 720, r) == 1 && r[0].x == 0 && r[0].y == 0 && r[0].w == 1280 && r[0].h == 720);
    CHECK(sv_layout(2, 1280, 720, r) == 2);
    CHECK(r[0].y == 0 && r[0].h == 360 && r[1].y == 360 && r[1].h == 360 && r[0].w == 1280 && r[1].w == 1280);
    CHECK(sv_layout(2, 1281, 721, r) == 2 && r[0].h == 360 && r[1].h == 360 && r[1].y == 361 && r[0].h + r[1].h <= 721);
    CHECK(r[1].y + r[1].h == 721);
    CHECK(sv_layout(0, 100, 100, r) == 1 && r[0].h == 100);
    CHECK(sv_layout(7, 100, 100, r) == 2);
    CHECK(sv_layout(2, 0, 100, r) == 0 && sv_layout(2, 100, -1, r) == 0);
    CHECK(sv_layout(2, 100, 1, r) == 1 && r[0].h == 1);

    const float C = 933.0f, CELL = 400.0f;
    SvStream s;
    float a[2] = { 0, 0 }, b[2] = { 600, 0 };
    CHECK(sv_stream_center(a, b, 0, C, CELL, &s) == 1 && s.uncovered_mask == 0);
    CHECK(s.center[0] == 400.0f && s.center[1] == 0.0f && fabsf(s.separation - 600.0f) < 1e-3f);
    float c1[2] = { 0, 0 }, c2[2] = { 1700, 0 };                  /* near the 2C limit, snapped midpoint 800 or 1200 */
    int both = sv_stream_center(c1, c2, 0, C, CELL, &s);
    CHECK(both == (s.uncovered_mask == 0));
    float d2[2] = { 3000, 0 };                                    /* far beyond 2C: the leader stays covered */
    CHECK(sv_stream_center(a, d2, 0, C, CELL, &s) == 0);
    CHECK(s.uncovered_mask == 2);
    CHECK(sqrtf((s.center[0] - a[0]) * (s.center[0] - a[0]) + s.center[1] * s.center[1]) <= C);
    CHECK(s.center[0] > 0.0f && s.center[0] <= 533.0f + CELL / 2);            /* moved toward the trailer, within coverage - cell */
    CHECK(sv_stream_center(a, d2, 1, C, CELL, &s) == 0 && s.uncovered_mask == 1);
    CHECK(s.center[0] >= 3000.0f - C && s.center[0] <= 3000.0f);
    CHECK(sv_stream_center(a, a, 1, C, CELL, &s) == 1 && s.uncovered_mask == 0 && s.center[0] == 0.0f);
    float nanp[2] = { NAN, 0 };
    CHECK(sv_stream_center(nanp, b, 0, C, CELL, &s) == 0 && s.uncovered_mask == 3);
    CHECK(sv_stream_center(a, b, 0, 0.0f, CELL, &s) == 0 && s.uncovered_mask == 3);
    for (int sepx = 0; sepx <= 1866; sepx += 37) {                 /* an exact-midpoint pair within 2C - cell is always covered */
        float p[2] = { 100, 50 }, q[2] = { 100 + (float)sepx, 50 };
        int ok = sv_stream_center(p, q, 0, C, CELL, &s);
        if (sepx <= 2 * 933 - 2 * 283) CHECK(ok == 1);
    }

    SvBudget pi = sv_budget_default(SV_PLATFORM_PI), ios = sv_budget_default(SV_PLATFORM_IOS), dt = sv_budget_default(SV_PLATFORM_DESKTOP);
    CHECK(!pi.mirror && !pi.road_reflections && !pi.headlight_shadows && !pi.vista && pi.view_distance == 600.0f && pi.traffic_max == 4 && pi.render_scale == 0.75f);
    CHECK(!ios.mirror && ios.vista && ios.render_scale == 1.0f && ios.traffic_max == 4 && ios.view_distance == 600.0f);
    CHECK(!dt.mirror && dt.vista && dt.render_scale == 1.0f);

    printf("split_view_test: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}

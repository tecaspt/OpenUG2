/* fe_backdrop_test.c -- cover zoom and the cover quad of src/fe_backdrop.h (task AY). Synthetic only. */
#include <math.h>
#include <stdio.h>
#include "../src/fe_backdrop.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
#define NEAR(a, b) (fabsf((a) - (b)) < 1e-4f)

int main(void) {
    CHECK(NEAR(febd_cover_zoom(640, 480), 1.0f));
    CHECK(NEAR(febd_cover_zoom(1024, 768), 1.0f));
    CHECK(NEAR(febd_cover_zoom(1280, 720), (16.0f / 9.0f) / (4.0f / 3.0f)));
    CHECK(NEAR(febd_cover_zoom(2000, 1390), (2000.0f / 1390.0f) / (4.0f / 3.0f)));
    CHECK(NEAR(febd_cover_zoom(480, 640), 16.0f / 9.0f));   /* portrait: height-limited fit, width covers */
    CHECK(febd_cover_zoom(0, 480) == 1.0f && febd_cover_zoom(640, -1) == 1.0f);
    for (int w = 200; w <= 3000; w += 137) for (int h = 200; h <= 2000; h += 113) {
        float z = febd_cover_zoom(w, h), fit = fminf(w / 640.0f, h / 480.0f);
        CHECK(z >= 1.0f);
        CHECK(640.0f * fit * z + 1e-2f >= w && 480.0f * fit * z + 1e-2f >= h);   /* the zoomed layout covers the window */
        CHECK(fabsf(640.0f * fit * z - w) < 1e-2f || fabsf(480.0f * fit * z - h) < 1e-2f);   /* and touches one pair of edges */
    }
    UgCanvas cv; ug_cv_init(&cv); ug_cv_clear(&cv);
    febd_draw_cover(&cv, 0, 1280, 720, 255, 0.0f); CHECK(cv.n == 0);   /* missing texture: nothing drawn */
    febd_draw_cover(&cv, 5, 1280, 720, 150, 0.95f); CHECK(cv.n == 0);   /* absurd crop refused */
    static const int sizes[][2] = { {1280, 720}, {1024, 768}, {2000, 1390}, {1000, 695}, {480, 640}, {3440, 1440} };
    for (unsigned k = 0; k < sizeof sizes / sizeof *sizes; k++) {
        int w = sizes[k][0], h = sizes[k][1];
        ug_cv_clear(&cv);
        febd_draw_cover(&cv, 5, w, h, 150, 0.36f);
        CHECK(cv.n == 6 && cv.v[0].tex == 5);
        float fit = fminf(w / 640.0f, h / 480.0f), wl = w / fit, hl = h / fit;
        float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
        for (int i = 0; i < cv.n; i++) {
            if (cv.v[i].x < minx) { minx = cv.v[i].x; }
            if (cv.v[i].x > maxx) { maxx = cv.v[i].x; }
            if (cv.v[i].y < miny) { miny = cv.v[i].y; }
            if (cv.v[i].y > maxy) { maxy = cv.v[i].y; }
        }
        CHECK(minx <= -wl / 2 + 1e-2f && maxx >= wl / 2 - 1e-2f);      /* covers the window in x ... */
        CHECK(miny <= -hl / 2 + 1e-2f && NEAR(maxy, hl / 2));          /* ... and y, bottom-anchored */
        CHECK(NEAR((maxx - minx) / (maxy - miny), 640.0f / (480.0f * 0.64f)));   /* source aspect kept */
    }
    ug_cv_clear(&cv);
    ug_cv_image(&cv, -10, -20, 10, 20, 0, 0, 1, 1, 3, UG_RGBA(255, 255, 255, 255));
    febd_zoom_vertices(&cv, 0, 1.5f, 0.0f);
    CHECK(cv.n == 6 && NEAR(cv.v[0].x * cv.v[0].x, 225.0f) && NEAR(fabsf(cv.v[0].y), 30.0f));
    febd_zoom_vertices(&cv, 0, 1.0f, 7.0f);
    CHECK(NEAR(cv.v[0].y, -23.0f) || NEAR(cv.v[0].y, 37.0f));
    CHECK(febd_cover_shift_y(1024, 768) == 0.0f && febd_cover_shift_y(480, 640) == 0.0f);
    CHECK(NEAR(febd_cover_shift_y(1280, 720), 0.4f * 240.0f * ((16.0f / 9.0f) / (4.0f / 3.0f) - 1.0f)));
    /* the shifted cover still covers the window: shift <= the vertical excess (240*(z-1)) */
    for (int w = 640; w <= 3000; w += 97) CHECK(febd_cover_shift_y(w, 480) <= 240.0f * (febd_cover_zoom(w, 480) - 1.0f) + 1e-3f);
    ug_cv_free(&cv);
    if (fails) { fprintf(stderr, "fe_backdrop_test: %d FAILED\n", fails); return 1; }
    printf("fe_backdrop_test: all checks passed\n");
    return 0;
}

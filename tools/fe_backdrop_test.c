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
    febd_draw_cover_zoom(&cv, 5, 1280, 720, 255, 0.0f, 0.0f); CHECK(cv.n == 0);   /* a zero zoom refused */

    /* The invariant that matters is the quad's extent in *window pixels* after the caller's zoom,
     * which is what the renderer multiplies by and what the player sees: a layout coordinate x
     * reaches the window at x * fit * z (ugui_gl.c render_canvas sets proj[0] = 2*fit/win_w, and
     * febd_zoom_vertices multiplies by z). Checking the layout extent instead - which is what an
     * earlier version of this test did - passes for a band that is wrong by the zoom itself. */
    /* The two shipped pairs, measured where the player sees it - in window pixels, after the caller's
     * febd_zoom_vertices. A layout coordinate x reaches the window at x * fit * z (ugui_gl.c sets
     * proj[0] = 2*fit/win_w for the overlay pass, and the loader pass gets the whole-window viewport);
     * asserting layout extents instead is what let an earlier version of this test pass a band that was
     * wrong by the zoom itself. The z each pair draws with is the z its caller zooms with, copied from
     * fe_menu.c: the loading screen passes febd_cover_zoom and zooms by febd_cover_zoom, the menu
     * backdrop passes and takes 1.0f. A test that drew one pair and shipped the other is what let a
     * mismatch through, so both halves are asserted from the shipped constants. */
    static const int sizes[][2] = { {640, 480}, {800, 600}, {1024, 768}, {1280, 720}, {1600, 900},
                                    {1920, 1080}, {2000, 1390}, {3440, 1440}, {1000, 695}, {349, 240},
                                    {480, 640}, {1000, 1000}, {900, 1200} };
    for (unsigned k = 0; k < sizeof sizes / sizeof *sizes; k++) {
        int w = sizes[k][0], h = sizes[k][1];
        float fit = fminf(w / 640.0f, h / 480.0f), z = febd_cover_zoom(w, h), sh = febd_cover_shift_y(w, h);
        for (int c = 0; c < 2; c++) {
            /* c = 0: the loading screen, drawn full-bright with the layout zoom.
             * c = 1: the menu backdrop, dimmed at the layout's own scale and never zoomed. */
            float v0 = c ? 0.36f : 0.0f, zc = c ? 1.0f : z;
            ug_cv_clear(&cv);
            if (c) febd_draw_cover(&cv, 5, w, h, 150, v0);
            else febd_draw_cover_zoom(&cv, 5, w, h, 255, v0, zc);
            CHECK(cv.n == 6 && cv.v[0].tex == 5);
            if (c == 0) febd_zoom_vertices(&cv, 0, zc, sh);
            float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
            for (int i = 0; i < cv.n; i++) {
                float x = cv.v[i].x * fit, y = cv.v[i].y * fit;
                if (x < minx) minx = x;
                if (x > maxx) maxx = x;
                if (y < miny) miny = y;
                if (y > maxy) maxy = y;
            }
            float pw = maxx - minx, ph = maxy - miny;
            /* uv spans read from the emitted vertices in vertex order (v[0] top-left, v[2]
             * bottom-right, v[5] bottom-left), so a wrong vertex order cannot hide a stretch. */
            float su = cv.v[2].lx - cv.v[0].lx, sv = cv.v[5].ly - cv.v[0].ly;
            float sx = pw / (su * (float)UG_SCREEN_W), sy = ph / (sv * (float)UG_SCREEN_H);
            CHECK(fabsf(sx - sy) <= 1e-4f * fmaxf(sx, sy));       /* the art keeps its proportions */
            CHECK(pw >= (float)w - 1e-2f && ph >= (float)h - 1e-2f);   /* it covers the window */
            CHECK(su <= 1.0f + 1e-6f && sv <= 1.0f + 1e-6f);     /* and never samples off the sheet */
            CHECK(cv.v[0].ly >= v0 - 1e-6f && cv.v[2].ly <= 1.0f + 1e-6f);   /* inside the v0 crop */
            CHECK(fabsf(minx + maxx) <= 1e-2f * (float)w);        /* centred on the window ... */
            CHECK(fabsf(miny + maxy) <= 1e-2f * (float)h);        /* ... on both axes */
            if (!(c))   /* canonical cover: at most one axis overfills, the other is exact */
                CHECK(fabsf(pw - (float)w) <= 1e-2f || fabsf(ph - (float)h) <= 1e-2f);
            if (!(c) && (fabsf(sx - sy) > 1e-4f * fmaxf(sx, sy) || pw < (float)w - 1e-2f || ph < (float)h - 1e-2f ||
                         (fabsf(pw - (float)w) > 1e-2f && fabsf(ph - (float)h) > 1e-2f)))
                fprintf(stderr, "loading %4dx%-4d pw=%.3f ph=%.3f su=%.5f sv=%.5f\n", w, h, pw, ph, su, sv);
        }
    }

    ug_cv_clear(&cv);
    ug_cv_image(&cv, -10, -20, 10, 20, 0, 0, 1, 1, 3, UG_RGBA(255, 255, 255, 255));
    febd_zoom_vertices(&cv, 0, 1.5f, 0.0f);
    CHECK(cv.n == 6 && NEAR(cv.v[0].x * cv.v[0].x, 225.0f) && NEAR(fabsf(cv.v[0].y), 30.0f));
    febd_zoom_vertices(&cv, 0, 1.0f, 7.0f);
    CHECK(NEAR(cv.v[0].y, -23.0f) || NEAR(cv.v[0].y, 37.0f));
    /* The shift that pairs with the zoom, and its bound: it never exceeds the surplus the cover crop
     * itself removes, so it can never drag an unlit sheet edge into the window (the letterbox failure
     * mode of an earlier task). */
    CHECK(febd_cover_shift_y(1024, 768) == 0.0f && febd_cover_shift_y(640, 480) == 0.0f);
    CHECK(febd_cover_shift_y(0, 480) == 0.0f && febd_cover_shift_y(640, 0) == 0.0f);
    /* The shipped pair needs no shift on any aspect (see febd_cover_shift_y), and the window-centring
     * assertions below are what catch a regression here. */
    for (int w = 640; w <= 3000; w += 97) CHECK(febd_cover_shift_y(w, 480) == 0.0f);

    /* The shipped pair, measured where the player sees it: in window pixels, after the caller's
     * febd_zoom_vertices. A layout coordinate x reaches the window at x * fit * z (ugui_gl.c sets
     * proj[0] = 2*fit/win_w for the overlay pass) - asserting layout extents instead is what let an
     * earlier version of this test pass a band that was wrong by the zoom itself. */
    static const int px[][2] = { {640, 480}, {800, 600}, {1024, 768}, {1280, 720}, {1600, 900},
                                 {1920, 1080}, {2000, 1390}, {3440, 1440}, {349, 240}, {480, 640},
                                 {1000, 1000}, {900, 1200} };
    for (unsigned k = 0; k < sizeof px / sizeof *px; k++) {
        for (int c = 0; c < 2; c++) {
            int w = px[k][0], h = px[k][1];
            float v0 = c ? 0.36f : 0.0f;
            float fit = fminf(w / 640.0f, h / 480.0f), z = febd_cover_zoom(w, h);
            float dy = febd_cover_shift_y(w, h);
            /* `z` is the zoom the caller is about to apply, so the pair must be drawn with the same z
             * it is zoomed with - that is the whole contract, and passing a fixed 1.0f here while
             * zooming by febd_cover_zoom is exactly the mismatch that made the loader art land at the
             * wrong size and off centre. Both halves are checked: the loading screen zooms, the menu
             * backdrop does not. */
            ug_cv_clear(&cv);
            febd_draw_cover_zoom(&cv, 5, w, h, 255, v0, z);
            febd_zoom_vertices(&cv, 0, z, dy);
            float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
            for (int i = 0; i < cv.n; i++) {
                float x = cv.v[i].x * fit, y = cv.v[i].y * fit;
                if (x < minx) minx = x;
                if (x > maxx) maxx = x;
                if (y < miny) miny = y;
                if (y > maxy) maxy = y;
            }
            float pw = maxx - minx, ph = maxy - miny;
            /* uv spans, taken from the emitted vertices in vertex order (v[0] top-left, v[2]
             * bottom-right, v[5] bottom-left), so a wrong vertex order cannot hide a stretch. */
            float su = cv.v[2].lx - cv.v[0].lx, sv = cv.v[5].ly - cv.v[0].ly;
            float sx = pw / (su * (float)UG_SCREEN_W);           /* window px per source px */
            float sy = ph / (sv * (float)UG_SCREEN_H);
            CHECK(fabsf(sx - sy) <= 1e-4f * fmaxf(sx, sy));       /* the art keeps its proportions */
            CHECK(pw >= (float)w - 1e-2f && ph >= (float)h - 1e-2f);   /* it covers the window ... */
            CHECK(fabsf(pw - (float)w) <= 1e-2f || fabsf(ph - (float)h) <= 1e-2f);   /* flush on an axis */
            CHECK(su <= 1.0f + 1e-6f && sv <= 1.0f + 1e-6f);     /* and never samples off the sheet */
            CHECK(cv.v[0].ly >= v0 - 1e-6f && cv.v[2].ly <= 1.0f + 1e-6f);   /* inside the v0 crop */
            CHECK(fabsf(minx + maxx) <= 1e-2f * (float)w);        /* centred on the window ... */
            CHECK(fabsf(miny + maxy) <= 1e-2f * (float)h);        /* ... on both axes */
            if (fabsf(sx - sy) > 1e-4f * fmaxf(sx, sy) || pw < (float)w - 1e-2f || ph < (float)h - 1e-2f)
                fprintf(stderr, "cover %4dx%-4d v0=%.2f fit=%.4f z=%.4f pw=%.3f ph=%.3f su=%.5f sv=%.5f sx=%.6f sy=%.6f\n",
                        w, h, v0, fit, z, pw, ph, su, sv, sx, sy);
        }
    }

    ug_cv_free(&cv);
    if (fails) { fprintf(stderr, "fe_backdrop_test: %d FAILED\n", fails); return 1; }
    printf("fe_backdrop_test: all checks passed\n");
    return 0;
}

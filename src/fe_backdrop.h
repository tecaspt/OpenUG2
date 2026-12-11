/* fe_backdrop.h -- front-end full-window presentation helpers (task AY).
 *
 * Retail draws the 640x480 front-end layout at a uniform scale. Two things need the whole window
 * instead of the centred 4:3 viewport: the loading screen (the PC_load art covers the window; the
 * layout around it follows the same zoom) and the backdrop behind the plain menu screens.
 * Everything here is pure arithmetic plus canvas calls; header-only so every target that already
 * links fe_menu.c keeps linking. */
#ifndef FE_BACKDROP_H
#define FE_BACKDROP_H

#include "ugui/ugui_canvas.h"

/* Zoom that turns the "fit" scale (min(w/640,h/480), what the overlay renderer applies) into the
 * "cover" scale (max(...)): 1.0 at exactly 4:3, 1.333 at 16:9; always >= 1. */
static inline float febd_cover_zoom(int w, int h) {
    if (w <= 0 || h <= 0) return 1.0f;
    float sx = (float)w / UG_SCREEN_W, sy = (float)h / UG_SCREEN_H;
    float lo = sx < sy ? sx : sy, hi = sx < sy ? sy : sx;
    return hi / lo;
}

/* Zoom a caller that applies febd_zoom_vertices(z) to the whole front end must pass to
 * febd_draw_cover_zoom, so the art band lands exactly on the window. Derived by requiring the zoomed
 * band to be square-pixel over the source it samples: z = (UG_SCREEN_H / (1 - v0)) / h, which is
 * 1.0 at h = 480 with no crop and 2.083 at h = 230 (the 1x Retina case), and never below 1 -
 * the front end is never drawn smaller than the layout. It depends on height and
 * `v0` only, never on width: width is what the source crop absorbs. A 4:3 window with no crop shows
 * the sheet whole at the fit scale, where x is already exact, so the y-derived z is the right one for
 * every aspect. Hardcoding an aspect ratio here is what made the art stretch: at 1280x720 the band
 * came out 1.78x too tall, and at 4:3 - where nothing is trimmed at all - 2.44x. */
/* Downward shift, in layout units, to pair with a whole-layout zoom. Zero, and it has to stay zero:
 * both the art band and the authored layout are centred on the layout origin, which is the point the
 * zoom scales about, so the zoomed result is already centred on the window. An earlier version shifted
 * by half the surplus the zoom pushed past each edge, which re-centres an off-origin band - on a
 * centred one it only drags the top edge inward, and at 1280x720 that opened a 160 px gap along the
 * top: a letterbox bar, the failure mode that made an earlier task re-bar this screen. Kept as a
 * function so the pairing with febd_cover_zoom stays explicit at the call site and the reasoning sits
 * where a future reader of the caller will find it. */
static inline float febd_cover_shift_y(int w, int h) {
    (void)w; (void)h;
    return 0.0f;
}

/* The authored scene draw installs absolute node transforms, so a whole-screen zoom is applied to the
 * emitted vertices (positions only; shape-local coordinates are untouched) from index `first`. */
static inline void febd_zoom_vertices(UgCanvas *cv, int first, float z, float dy) {
    if (!cv || (z == 1.0f && dy == 0.0f)) return;
    for (int i = first < 0 ? 0 : first; i < cv->n; i++) {
        cv->v[i].x *= z;
        cv->v[i].y = cv->v[i].y * z + dy;
    }
}

/* Draws the part of library texture `tex` (index + 1; its 0..1 image is the whole 640x480 layout
 * sheet) that a window of `w` x `h` shows of it, so that the caller's febd_zoom_vertices(z) puts the
 * art edge to edge over the window. Centred on the layout origin, because that is the point
 * febd_zoom_vertices scales about: a band anchored anywhere else is exact before the zoom and far off
 * after it (at 1280x720 the bottom-anchored band that fitted exactly landed 280 px too low).
 *
 * `z` is the zoom the caller is about to apply, and the two shipped callers genuinely differ, which
 * is why it is an argument: the loading screen scales the whole layout to cover the window and passes
 * febd_cover_zoom(w, h), while the dimmed backdrop behind the menu screens is drawn at the layout's
 * own fit scale and passes 1.0f through febd_draw_cover below.
 *
 * `v0` drops the top `v0` fraction of the sheet before the cover runs (the PC_load art keeps its logo
 * up there, which the front-end screens already draw themselves). The rest is a plain cover crop: the
 * source rectangle keeps the sheet's aspect, the drawn rectangle keeps the window's, and a single
 * `scale` ties them, applied to both axes so the art is never stretched. Whatever the window cannot
 * show falls off evenly - columns each side, rows top and bottom of what v0 left. `shade` 255 = as
 * authored. Call on a cleared canvas before the screen's own widgets. */
static inline void febd_draw_cover_zoom(UgCanvas *cv, int tex, int w, int h, unsigned char shade, float v0, float z) {
    if (!cv || tex <= 0 || w <= 0 || h <= 0 || !(v0 >= 0.0f && v0 < 0.9f) || !(z > 0.0f)) return;
    float fit = (float)w / UG_SCREEN_W < (float)h / UG_SCREEN_H ? (float)w / UG_SCREEN_W : (float)h / UG_SCREEN_H;
    float f = 1.0f - v0;
    /* The quad is the *pre-zoom* window, centred on the layout origin, because the caller's
     * febd_zoom_vertices(z) scales about that origin and lands it edge to edge on the window. Sizing
     * it from the post-zoom window instead leaves the art z times too small (a 640x480 window got a
     * 360 x 480 band). */
    float cw = (float)w / fit / z, ch = (float)h / fit / z;
    /* The source rectangle is the largest crop of the sheet's rows v0..1 that still fits the sheet and
     * has the quad's own aspect. Cropping the *source* - rather than resizing the quad to the sheet's
     * aspect - is the only way to be undistorted and covering at once: crop and quad then share an
     * aspect by construction, and the quad *is* the window. An earlier cut did the opposite and got a
     * 1.78x vertical stretch at 1280x720, 2.44x at 4:3. What the window cannot show comes off evenly:
     * rows top and bottom of what v0 left when the window is wider than the crop, columns each side
     * when it is taller. */
    float a = cw / ch, sheet = UG_SCREEN_W / (f * UG_SCREEN_H), uspan = 1.0f, vspan = 1.0f;
    if (a > sheet) vspan = sheet / a;
    else uspan = a / sheet;
    float v_lo = v0 + f * (1.0f - vspan) * 0.5f;
    ug_cv_image(cv, -cw * 0.5f, -ch * 0.5f, cw * 0.5f, ch * 0.5f, (1.0f - uspan) * 0.5f, v_lo,
                (1.0f + uspan) * 0.5f, v_lo + f * vspan, tex, UG_RGBA(shade, shade, shade, 255));
}

/* The menu backdrop's entry point: the same cover drawn at the layout's own fit scale, which the
 * caller does not zoom, hence z = 1. */
static inline void febd_draw_cover(UgCanvas *cv, int tex, int w, int h, unsigned char shade, float v0) {
    febd_draw_cover_zoom(cv, tex, w, h, shade, v0, 1.0f);
}

#endif

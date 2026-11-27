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

/* Wider than 4:3 the cover crop removes rows; the PC_load art keeps its logo in the top third, so the
 * loading screen's crop is biased 3:7 (top:bottom) instead of centred. Downward shift in layout units. */
static inline float febd_cover_shift_y(int w, int h) {
    if (w <= 0 || h <= 0 || (float)w * UG_SCREEN_H <= (float)h * UG_SCREEN_W) return 0.0f;
    return 0.4f * 240.0f * (febd_cover_zoom(w, h) - 1.0f);
}

/* The authored scene draw installs absolute node transforms, so a whole-screen zoom is applied to the
 * emitted vertices (positions only; shape-local coordinates are untouched) from index `first`. */
static inline void febd_zoom_vertices(UgCanvas *cv, int first, float z, float dy) {
    if (!cv || (z == 1.0f && dy == 0.0f)) return;
    for (int i = first < 0 ? 0 : first; i < cv->n; i++) { cv->v[i].x *= z; cv->v[i].y = cv->v[i].y * z + dy; }
}

/* Draws the part of library texture `tex` (index + 1; its 0..1 image is the 640x480 layout) below
 * row fraction `v0` so it covers the entire window at any aspect: uniform scale, bottom-anchored,
 * the excess clipped by the window. The PC_load art keeps its logo in the top third, which the
 * front-end screens already draw themselves, hence v0 > 0 for the menu backdrop. `shade` 255 = as
 * authored. Call on a cleared canvas before the screen's own widgets. */
static inline void febd_draw_cover(UgCanvas *cv, int tex, int w, int h, unsigned char shade, float v0) {
    if (!cv || tex <= 0 || w <= 0 || h <= 0 || !(v0 >= 0.0f && v0 < 0.9f)) return;
    float fit = (float)w / UG_SCREEN_W < (float)h / UG_SCREEN_H ? (float)w / UG_SCREEN_W : (float)h / UG_SCREEN_H;
    float wl = (float)w / fit, hl = (float)h / fit;                 /* the window in layout units */
    float f = 1.0f - v0, sx = wl / UG_SCREEN_W, sy = hl / (UG_SCREEN_H * f);
    float s = sx > sy ? sx : sy, hw = 320.0f * s, hh = 240.0f * f * s, cy = hl * 0.5f - hh;
    ug_cv_image(cv, -hw, cy - hh, hw, cy + hh, 0, v0, 1, 1, tex, UG_RGBA(shade, shade, shade, 255));
}

#endif

#ifndef FE_COVER_COMPOSE_H
#define FE_COVER_COMPOSE_H
#include <stddef.h>
#include <stdint.h>

/* Award setup maps the first choice to the separate background package and
 * the next three to reward-screen images (0x54b0ef-0x54b146,
 * 0x55b3dd-0x55b495). Their exact draw order and the captured car remain
 * unresolved. The host uses its reward scene's equal-depth file order. */
enum { FE_COVER_BACK, FE_COVER_MAST, FE_COVER_MODEL, FE_COVER_EXTRA, FE_COVER_LAYERS };
/* Return whether the sampled crop contains any nontransparent pixels. */
static inline int fe_cover_compose_layer(uint8_t *out, int width, int height,
                                         const uint8_t *pixels, int sw, int sh, int left, int top) {
    if (!out || !pixels || width <= 0 || height <= 0 || left < 0 || top < 0 || sw < width || sh < height ||
        left > sw - width || top > sh - height ||
        (size_t)sw > (size_t)PTRDIFF_MAX / 4 / (size_t)sh ||
        (size_t)width > (size_t)PTRDIFF_MAX / 4 / (size_t)height) return 0;
    int visible = 0;
    for (int y = 0; y < height; y++) for (int x = 0; x < width; x++) {
        const uint8_t *p = pixels + ((size_t)(y + top) * (size_t)sw + (size_t)(x + left)) * 4;
        uint8_t *q = out + ((size_t)y * (size_t)width + (size_t)x) * 4;
        unsigned alpha = p[3];
        visible |= alpha != 0;
        for (int c = 0; c < 3; c++) q[c] = (uint8_t)((p[c] * alpha + q[c] * (255 - alpha) + 127) / 255);
    }
    return visible;
}
/* Map an authored rectangle to its texture. Streaming packs may supply a
 * lower-resolution image for the same 512x512 reward node. */
static inline int fe_cover_compose_mapped(uint8_t *out, int width, int height,
                                          const uint8_t *pixels, int sw, int sh,
                                          int left, int top, int logical_w, int logical_h) {
    if (!out || !pixels || width <= 0 || height <= 0 || sw <= 0 || sh <= 0 ||
        logical_w <= 0 || logical_h <= 0 || left < 0 || top < 0 ||
        width > logical_w || height > logical_h || left > logical_w - width || top > logical_h - height ||
        (size_t)sw > (size_t)PTRDIFF_MAX / 4 / (size_t)sh ||
        (size_t)width > (size_t)PTRDIFF_MAX / 4 / (size_t)height) return 0;
    int visible = 0;
    for (int y = 0; y < height; y++) for (int x = 0; x < width; x++) {
        size_t sx = (size_t)(x + left) * (size_t)sw / (size_t)logical_w;
        size_t sy = (size_t)(y + top) * (size_t)sh / (size_t)logical_h;
        const uint8_t *p = pixels + (sy * (size_t)sw + sx) * 4;
        uint8_t *q = out + ((size_t)y * (size_t)width + (size_t)x) * 4;
        unsigned alpha = p[3];
        visible |= alpha != 0;
        for (int c = 0; c < 3; c++) q[c] = (uint8_t)((p[c] * alpha + q[c] * (255 - alpha) + 127) / 255);
    }
    return visible;
}
/* The reward overlays are 512x512 at (84,35) relative to the screen
 * centre. The 640x480 capture begins at (150,20), hence offset (2,1)
 * within those overlays (0x5c3152-0x5c31e1). The background node bound at
 * 0x54b0ef-0x54b125 has the same rectangle in the authored package.
 * The reward package lists the three equally deep overlay nodes in choice
 * order 3, 2, 1. This matches the host scene's tie ordering; retail ordering
 * and the captured car remain unresolved (0x55b3dd-0x55b495). */
typedef struct { const uint8_t *pixels; int width, height; } FeCoverLayer;
static inline int fe_cover_compose_sized(uint8_t *out, int width, int height,
                                         const FeCoverLayer layers[FE_COVER_LAYERS],
                                         int logical_w, int logical_h) {
    if (!out || !layers || width <= 0 || height <= 0 ||
        (size_t)width > (size_t)PTRDIFF_MAX / 4 / (size_t)height) return 0;
    size_t count = (size_t)width * (size_t)height;
    for (size_t i = 0; i < count; i++) {
        out[4*i] = out[4*i+1] = out[4*i+2] = 0;
        out[4*i+3] = 255;
    }
    int present = 0;
    static const int order[] = { FE_COVER_BACK, FE_COVER_EXTRA, FE_COVER_MODEL, FE_COVER_MAST };
    for (unsigned j = 0; j < sizeof order / sizeof order[0]; j++) {
        int i = order[j];
        present |= fe_cover_compose_mapped(out, width, height, layers[i].pixels,
                                           layers[i].width, layers[i].height, 2, 1, logical_w, logical_h);
    }
    return present;
}
static inline int fe_cover_compose(uint8_t *out, int width, int height,
                                   const FeCoverLayer layers[FE_COVER_LAYERS]) {
    return fe_cover_compose_sized(out, width, height, layers, 512, 512);
}
#endif

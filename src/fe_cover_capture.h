#ifndef OPENUG2_FE_COVER_CAPTURE_H
#define OPENUG2_FE_COVER_CAPTURE_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Source rectangle used by the 320x432 cover capture (0x5c3152-0x5c31e1).
 * Coordinates are top-left based, as is the host readback. */
static inline int fe_cover_crop_rgb(unsigned char *rgb, int *width, int *height)
{
    if (!rgb || !width || !height || *width <= 0 || *height <= 0 ||
        *width > 1048576 || *height > 1048576) return 0;
    int w = *width, h = *height;
    if ((size_t)w > (size_t)PTRDIFF_MAX / 3 / (size_t)h) return 0;
    int half_w = (int)(320.0 * w * 0.0015625000232830644) / 2;
    int half_h = (int)(432.0 * h * 0.0020833334419876337) / 2;
    int left = w / 2 - half_w - 10, right = w / 2 + half_w + 3;
    int top = h / 2 - half_h - 4, bottom = h / 2 + half_h - 6;
    /* A tiny host surface can put the retail rectangle outside the image. */
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > w) right = w;
    if (bottom > h) bottom = h;
    if (right <= left || bottom <= top) return 0;
    int out_w = right - left, out_h = bottom - top;
    for (int y = 0; y < out_h; y++)
        memmove(rgb + (size_t)y * out_w * 3,
                rgb + ((size_t)(top + y) * w + left) * 3, (size_t)out_w * 3);
    *width = out_w;
    *height = out_h;
    return 1;
}
#endif

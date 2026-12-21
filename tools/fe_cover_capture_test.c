#include "fe_cover_capture.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static void check_crop(int w, int h, int left, int top, int right, int bottom)
{
    unsigned char *p = malloc((size_t)w * h * 3);
    assert(p);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        size_t i = ((size_t)y * w + x) * 3;
        p[i] = x & 255; p[i + 1] = y & 255; p[i + 2] = (x + y) & 255;
    }
    int cw = w, ch = h;
    assert(fe_cover_crop_rgb(p, &cw, &ch));
    assert(cw == right - left && ch == bottom - top);
    for (int y = 0; y < ch; y++) for (int x = 0; x < cw; x++) {
        size_t i = ((size_t)y * cw + x) * 3;
        assert(p[i] == ((x + left) & 255));
        assert(p[i + 1] == ((y + top) & 255));
        assert(p[i + 2] == ((x + y + left + top) & 255));
    }
    free(p);
}

int main(void)
{
    check_crop(640, 480, 150, 20, 483, 450);
    check_crop(641, 481, 150, 20, 483, 450);
    check_crop(1280, 720, 310, 32, 963, 678);
    check_crop(40, 40, 0, 0, 33, 32);
    int w = 0, h = 480; unsigned char pixel[3] = {0};
    assert(!fe_cover_crop_rgb(pixel, &w, &h));
    puts("fe_cover_capture_test: PASS");
    return 0;
}

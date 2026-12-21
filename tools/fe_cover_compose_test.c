#include "fe_cover_compose.h"
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <string.h>

int main(void) {
    uint8_t out[8] = {0};
    const uint8_t back[12] = {10,20,30,255, 40,50,60,255, 99,99,99,255};
    const uint8_t front[8] = {110,120,130,128, 200,100,50,0};
    if (fe_cover_compose_layer(out, 2, 1, back, 1, 1, 0, 0) ||
        fe_cover_compose_layer(out, 2, 1, back, 3, 1, -1, 0) ||
        fe_cover_compose_layer(out, 2, 1, back, 3, 1, 2, 0) ||
        !fe_cover_compose_layer(out, 2, 1, back, 3, 1, 0, 0) ||
        !fe_cover_compose_layer(out, 2, 1, front, 2, 1, 0, 0) ||
        memcmp(out, (uint8_t[]){60,70,80,0,40,50,60,0}, 8)) {
        fprintf(stderr, "cover composition failed\n"); return 1;
    }
    /* Reject dimensions whose byte offsets cannot be represented, before reading pixels. */
    if (fe_cover_compose_layer(out, 1, 1, back, INT_MAX, INT_MAX, 0, 0)) return 1;
    /* The same authored rectangle can use a half-resolution streaming texture. */
    const uint8_t small[] = {10,20,30,255, 40,50,60,255};
    memset(out, 0, sizeof out);
    if (!fe_cover_compose_mapped(out, 2, 1, small, 2, 1, 1, 0, 4, 2) ||
        memcmp(out, (uint8_t[]){10,20,30,0,40,50,60,0}, 8) ||
        fe_cover_compose_mapped(out, 2, 1, small, 2, 1, 3, 0, 4, 2)) return 1;
    const uint8_t overlay[32] = {0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,
                                 0,0,0,0, 0,0,0,0, 110,120,130,128, 200,100,50,0};
    const uint8_t background[32] = {0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,
                                    0,0,0,0, 0,0,0,0, 10,20,30,255, 40,50,60,255};
    /* Small synthetic textures stand in for the authored 512-square images. */
    FeCoverLayer layers[4] = {{background,4,2}, {overlay,4,2}, {NULL,0,0}, {NULL,0,0}};
    memset(out, 0xff, sizeof out);
    if (!fe_cover_compose_sized(out, 2, 1, layers, 4, 2) ||
        memcmp(out, (uint8_t[]){60,70,80,255,40,50,60,255}, 8)) return 1;
    /* The host reward scene draws the equal-depth overlays in package order:
     * extra, model, then masthead. Opaque overlap distinguishes every layer. */
    const uint8_t last[32] = {0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,
                              0,0,0,0, 0,0,0,0, 7,8,9,255, 0,0,0,0};
    layers[3] = (FeCoverLayer){last,4,2};
    if (!fe_cover_compose_sized(out, 2, 1, layers, 4, 2) ||
        memcmp(out, (uint8_t[]){59,64,70,255,40,50,60,255}, 8)) return 1;
    layers[2] = (FeCoverLayer){background,4,2};
    if (!fe_cover_compose_sized(out, 2, 1, layers, 4, 2) ||
        memcmp(out, (uint8_t[]){60,70,80,255,40,50,60,255}, 8)) return 1;
    layers[2].pixels = NULL;
    layers[3].pixels = NULL;
    layers[0].pixels = NULL;
    layers[1].pixels = NULL;
    if (fe_cover_compose_sized(out, 2, 1, layers, 4, 2) ||
        memcmp(out, (uint8_t[]){0,0,0,255,0,0,0,255}, 8) ||
        fe_cover_compose(NULL, 2, 1, layers)) return 1;
    /* A fully transparent crop has no usable artwork; do not cache a black cover. */
    const uint8_t transparent[32] = {0};
    layers[0] = (FeCoverLayer){transparent, 4, 2};
    if (fe_cover_compose_sized(out, 2, 1, layers, 4, 2)) return 1;
    uint8_t *low = calloc(256u * 256u, 4), *cover = malloc(333u * 430u * 4);
    if (!low || !cover) { free(low); free(cover); return 1; }
    /* Logical (2,1) and (3,1) sample adjacent positions in a 256-square pack. */
    memcpy(low + 4, (uint8_t[]){25,50,75,255}, 4);
    FeCoverLayer scaled[4] = {{low,256,256}};
    int ok = fe_cover_compose(cover, 333, 430, scaled) &&
             !memcmp(cover, (uint8_t[]){25,50,75,255,25,50,75,255}, 8);
    free(low); free(cover);
    if (!ok) return 1;
    puts("cover composition passed"); return 0;
}

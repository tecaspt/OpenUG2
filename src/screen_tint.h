#ifndef SCREEN_TINT_H
#define SCREEN_TINT_H
#include <stddef.h>
#include <stdint.h>

/* The bundle buffer must remain alive while the curves are in use.
 * Sample coordinates are retail world X/Y, the same as OpenUG2 world X/Y. */
typedef struct {
    float bounds[4], value[16], last_x, last_y;
    unsigned channels;
    const unsigned char *types, *offsets, *palette, *nodes;
    size_t palette_size, nodes_size;
    int ready, sampled;
} ScreenTintCurve;
typedef struct { ScreenTintCurve sunrise, night; } ScreenTint;
int screen_curve_load(ScreenTintCurve *c, const void *bundle, size_t size, uint32_t name_hash, unsigned channels);
int screen_curve_sample(ScreenTintCurve *c, float x, float y, float distance, float *out);
void screen_fog_blend(const float normal[8], const float night[8], float factor, float rgb[3], float *start, float *floor_visibility);
int screen_tint_load(ScreenTint *t, const void *bundle, size_t size);
int screen_tint_sample(ScreenTint *t, float x, float y, float night_factor, float out[7]);
#endif

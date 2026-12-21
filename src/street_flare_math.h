#ifndef STREET_FLARE_MATH_H
#define STREET_FLARE_MATH_H

#include "lamp_flare_math.h"

/* The traced district callers use mode 0 for the scene and mode 1 for
   environment faces. Other district types and object-list records are unknown. */
static inline int street_flare_mode(int environment, int type) {
    return type == 9 ? (environment ? 1 : 0) : -1;
}

/* Type 9 layer at 0x7f3b90. Sizes are full extents before the mode 0
   view transformation; mode 2 stretches one axis by the supplied scale. */
typedef struct { float width, height, alpha; } StreetFlareLayer;

static inline StreetFlareLayer street_flare_layer(float distance_squared,
        float comparison_x, float depth_scale, float streak_scale, int mode,
        int half_streak) {
    StreetFlareLayer layer;
    float scale = comparison_x >= 0.001f ? 0.001f : depth_scale;
    if (scale > 0.1f) scale = 0.1f;
    float half = 30.0f * scale;
    layer.width = 2.0f * half;
    layer.height = layer.width * (mode == 2 ? streak_scale * (half_streak ? 0.5f : 1.0f) : 1.0f);
    layer.alpha = mode == 2 ? 1.0f : lamp_flare_alpha(110.0f, 1.0f,
        mode == 1 ? lamp_flare_mode1_fade(distance_squared) : lamp_flare_mode0_fade(distance_squared));
    if (distance_squared >= (mode == 1 ? 4000.0f : 40000.0f)) layer.alpha = 0.0f;
    return layer;
}
#endif

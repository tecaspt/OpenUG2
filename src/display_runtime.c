#include "display_runtime.h"

DisplayRuntime display_runtime(const StGraphics *graphics) {
    /* Filter 2 keeps the existing configured anisotropy and hardware cap,
       including the existing iPad performance policy. */
    DisplayRuntime out = {.fog = 1, .tint = 1, .rain = 1, .texture_filter = 2,
                          .particles = 1, .horizon = 1, .depth_of_field = 1};
    if (!graphics || graphics->v[ST_GFX_PERF_LEVEL] <= 0) return out;
    out.fog = graphics->v[ST_GFX_FOG] != 0;
    out.tint = graphics->v[ST_GFX_TINTING] != 0;
    out.particles = graphics->v[ST_GFX_PARTICLES] != 0;
    out.rain = graphics->v[ST_GFX_RAIN] != 0 && out.particles;
    out.horizon = graphics->v[ST_GFX_HORIZON_FOG] != 0;
    out.depth_of_field = graphics->v[ST_GFX_DEPTH_OF_FIELD] != 0;
    int filter = graphics->v[ST_GFX_TEXTURE_FILTERING];
    out.texture_filter = filter < 0 ? 0 : filter > 2 ? 2 : filter;
    out.car_low = graphics->v[ST_GFX_CAR_LOD] <= 0;
    out.world_low = graphics->v[ST_GFX_WORLD_LOD] < 2;
    return out;
}

void display_runtime_tint(DisplayRuntime display, float tint[4]) {
    if (!display.tint && tint) {
        for (int i = 0; i < 3; i++) tint[i] = 0.0f;
    }
}

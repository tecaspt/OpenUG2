#include "display_runtime.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    StGraphics g = {{0}};
    DisplayRuntime d = display_runtime(NULL);
    assert(d.particles && d.depth_of_field);
    assert(d.fog && d.tint && d.rain && d.texture_filter == 2 && !d.car_low && !d.world_low);
    d = display_runtime(&g);
    assert(d.fog && d.tint && d.rain && d.texture_filter == 2 && !d.car_low && !d.world_low);
    g.v[ST_GFX_PERF_LEVEL] = 3;
    d = display_runtime(&g);
    assert(!d.particles && !d.horizon && !d.depth_of_field);
    g.v[ST_GFX_DEPTH_OF_FIELD] = 1; assert(display_runtime(&g).depth_of_field);
    g.v[ST_GFX_HORIZON_FOG] = 1; assert(display_runtime(&g).horizon && display_runtime(NULL).horizon);
    assert(!d.fog && !d.tint && !d.rain && d.texture_filter == 0 && d.car_low && d.world_low);
    g.v[ST_GFX_FOG] = g.v[ST_GFX_TINTING] = g.v[ST_GFX_RAIN] = 1;
    g.v[ST_GFX_CAR_LOD] = 1; g.v[ST_GFX_WORLD_LOD] = 2;
    g.v[ST_GFX_TEXTURE_FILTERING] = 1;
    d = display_runtime(&g);
    assert(d.fog && d.tint && !d.rain && d.texture_filter == 1 && !d.car_low && !d.world_low);
    g.v[ST_GFX_PARTICLES] = 1; g.v[ST_GFX_TEXTURE_FILTERING] = 9;
    g.v[ST_GFX_WORLD_LOD] = 3;
    d = display_runtime(&g);
    assert(d.particles && d.rain && d.texture_filter == 2 && !d.world_low);
    g.v[ST_GFX_RAIN] = 0;
    d = display_runtime(&g);
    assert(d.particles && !d.rain);
    g.v[ST_GFX_PARTICLES] = 0;
    d = display_runtime(&g);
    assert(!d.particles && !d.rain);
    g.v[ST_GFX_WORLD_LOD] = 1; g.v[ST_GFX_TEXTURE_FILTERING] = -1;
    d = display_runtime(&g);
    assert(d.world_low && d.texture_filter == 0);
    float tint[4] = {0.1f, 0.2f, 0.3f, 0.4f};
    g.v[ST_GFX_TINTING] = 1;
    d = display_runtime(&g); display_runtime_tint(d, tint);
    assert(tint[0] == 0.1f && tint[3] == 0.4f);
    g.v[ST_GFX_TINTING] = 0;
    d = display_runtime(&g); display_runtime_tint(d, tint);
    assert(tint[0] == 0 && tint[1] == 0 && tint[2] == 0 && tint[3] == 0.4f);
    puts("display runtime: ok");
    return 0;
}

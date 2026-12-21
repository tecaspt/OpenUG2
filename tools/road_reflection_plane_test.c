#include "road_reflection_plane.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

int main(void)
{
    /* Plane is the ground height under the car (0x620e5b..0x620eb9). */
    assert(fabsf(road_reflection_plane_z(23.9f) - 23.9f) < 1e-6f);
    /* A body point 0.09 m above the road mirrors to 0.09 m below it: 2h - z. */
    assert(fabsf(road_reflection_mirror_z(23.9f, 23.99f) - 23.81f) < 1e-5f);
    assert(fabsf(road_reflection_mirror_z(-5.0f, -4.0f) - -6.0f) < 1e-6f);
    puts("road reflection plane: PASS");
    return 0;
}

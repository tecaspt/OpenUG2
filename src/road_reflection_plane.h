#ifndef OPENUG2_ROAD_REFLECTION_PLANE_H
#define OPENUG2_ROAD_REFLECTION_PLANE_H

/* Retail race reflection (0x620e5b..0x620eb9): the reflected car's translation Z becomes
 * 2h - z, where h is the ground height under the car position returned by 0x5e7e70, so the
 * mirror plane is the road surface under the car. ground_z is that height (world_ground_z). */
static inline float road_reflection_plane_z(float ground_z)
{
    return ground_z;
}
/* Mirrored height of a point about the plane (retail 0x620ea8..0x620eac). */
static inline float road_reflection_mirror_z(float ground_z, float z)
{
    return ground_z - (z - ground_z);
}
#endif

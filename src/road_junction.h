#ifndef OPENUG2_ROAD_JUNCTION_H
#define OPENUG2_ROAD_JUNCTION_H

#include "road_speed.h"

/* Apply to a private event route after road_speed_compute. Only the type
 * nibble in raw_flags changes. GPS flags and the road records stay intact.
 * A point-to-point race has zero loop length. */
int road_junction_prepare(GpsRetailNetwork *network, const RoadSpeedGraph *g,
                          float loop_length, uint32_t track_flags);

#endif

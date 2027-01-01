#ifndef OPENUG2_ROAD_SPEED_H
#define OPENUG2_ROAD_SPEED_H

#include "car_rating.h"
#include "road_speed_graph.h"

/* Bound the speed of each directed race line. Units are m/s, m/s² and g.
 * The graph is scratch space. The file records and GPS links stay intact. */
int road_speed_compute(RoadSpeedGraph *graph, const CratRoadProfile *profile,
                       float braking, float lateral_g);

#endif

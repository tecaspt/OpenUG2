#ifndef OPENUG2_LAN_CROSSING_H
#define OPENUG2_LAN_CROSSING_H

#include <math.h>
#include <stdint.h>

/* Maximum network race length, including every finish-line crossing.
 * The transport does not depend on world.h. */
enum { LAN_COURSE_LAPS = 10, LAN_CROSSING_LIMIT = 40 * LAN_COURSE_LAPS };

static inline int lan_crossing_position(float x,float y) {
    return isfinite(x) && isfinite(y) && fabsf(x)<=1e5f && fabsf(y)<=1e5f;
}

/* Adjacent physics positions used by the local gate test. The number
 * starts at one for each player on each attempt. The host supplies the
 * lap, gate and finish decision from its own course. */
typedef struct {
    uint32_t number, tick;
    float from[2], to[2];
} LanCrossing;

#endif

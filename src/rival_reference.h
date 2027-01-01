/* Reference speed for an opponent's sound gearbox, in m/s. */
#ifndef OPENUG2_RIVAL_REFERENCE_H
#define OPENUG2_RIVAL_REFERENCE_H
#include "drive_stage1.h"
#include "car_rating.h"
#include <math.h>

static inline float rival_reference_read(const unsigned char *data, long len, const char *name,
                                         DrvCar *drive, ResCar *aero) {
    if (!data || len <= 0 || !name || !*name || !drive || !aero ||
        !stage1_car_read(data, len, name, drive) || !stage2_car_read(data, len, name, aero)) return 0;
    float speed = crat_top_speed(drive, aero->drag, aero->limit_mph);
    return isfinite(speed) && speed > 0 ? speed : 0;
}

static inline float rival_reference_speed(const unsigned char *data, long len, const char *name) {
    DrvCar drive;
    ResCar aero;
    return rival_reference_read(data,len,name,&drive,&aero);
}
#endif

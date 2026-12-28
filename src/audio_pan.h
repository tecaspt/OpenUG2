/* Camera-relative equal-power angular pan, normalized to unity at the centre. */
#ifndef OPENUG2_AUDIO_PAN_H
#define OPENUG2_AUDIO_PAN_H
#include <math.h>

/* bearing is positive toward the listener's right, in radians. */
static inline void audio_pan_gains(float bearing, float *left, float *right)
{
    const float pi = 3.14159265358979323846f;
    if (!isfinite(bearing)) bearing = 0;
    bearing = remainderf(bearing, 2 * pi);
    if (bearing > pi * .5f) bearing = pi - bearing;
    if (bearing < -pi * .5f) bearing = -pi - bearing;
    if (fabsf(bearing) < 1e-7f) { *left = *right = 1; return; }
    float angle = pi * .25f + bearing * .5f;
    *left = 1.4142135623730951f * cosf(angle);
    *right = 1.4142135623730951f * sinf(angle);
}
#endif

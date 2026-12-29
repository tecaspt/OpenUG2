#ifndef OPENUG2_DISPLAY_RUNTIME_H
#define OPENUG2_DISPLAY_RUNTIME_H

#include "settings.h"

typedef struct {
    int fog, tint, rain;
    int texture_filter; /* 0 bilinear, 1 trilinear, 2 anisotropic */
    int car_low, world_low; /* world_low awaits visual-only instance selection */
    int particles; /* Applied at startup before any menu needs to be built. */
    int horizon;   /* coloured glow in the sky over far districts */
    int depth_of_field;
} DisplayRuntime;

DisplayRuntime display_runtime(const StGraphics *graphics);
void display_runtime_tint(DisplayRuntime display, float tint[4]);

#endif

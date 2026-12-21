#ifndef FE_DYNO_GEAR_H
#define FE_DYNO_GEAR_H
#include <stdint.h>
/* The six installed rule-1 descriptors use offsets from the untuned ratios. */
typedef struct {
    float base[6], value[6], delta_low[6], delta_high[6], numerator, final_drive;
    int count, valid;
} FeDynoGear;
int fe_dyno_gear_configure(FeDynoGear *g, int count, float numerator,
                           const float base[6], const float value[6],
                           const float delta_low[6], const float delta_high[6]);
int fe_dyno_gear_step(FeDynoGear *g, float final_drive, int index, int direction,
                      uint8_t bytes[6]);
/* Current speed and editable/full speed bounds for a forward-gear slider. */
int fe_dyno_gear_slider(const FeDynoGear *g, int index, uint8_t value,
                        float *speed, float *input_low, float *input_high,
                        float *display_low, float *display_high);
int fe_dyno_gear_display(const FeDynoGear *g, int index, uint8_t value, int imperial, float *out);
#endif

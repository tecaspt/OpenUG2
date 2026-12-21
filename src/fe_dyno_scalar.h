#ifndef FE_DYNO_SCALAR_H
#define FE_DYNO_SCALAR_H
#include <stdint.h>
typedef struct {
    float low, high, base, width;
    float car_low, car_high, display_low, display_high;
    int valid, display_valid, display_default;
} FeDynoScalar;
/* Bounds are stored in normalized-byte coordinates around the captured base. */
int fe_dyno_scalar_configure(FeDynoScalar *s, float base, float low, float high);
float fe_dyno_scalar_position(const FeDynoScalar *s, uint8_t value);
int fe_dyno_scalar_step(const FeDynoScalar *s, float *position, uint8_t *value, int direction);
int fe_dyno_scalar_display_configure(FeDynoScalar *s, float car_low, float car_high,
                                     float display_low, float display_high, int defaults);
int fe_dyno_scalar_display(const FeDynoScalar *s, int id, int imperial, uint8_t value, float *out);
/* Editable and full car bounds in the same coordinates as the slider. */
int fe_dyno_scalar_slider_bounds(const FeDynoScalar *s, float *input_low, float *input_high,
                                 float *display_low, float *display_high);
int fe_dyno_scalar_fill(const FeDynoScalar *s, uint8_t value,
                        float *left, float *right, float *offset);
#endif

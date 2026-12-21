#ifndef FE_DYNO_NOS_H
#define FE_DYNO_NOS_H
#include <stdint.h>
typedef struct { float base[2], low[2], high[2]; int valid; } FeDynoNos;
typedef struct {
    float value[2], car_low[2], car_high[2];
    float x, y, x0, y0, x1, y1;
} FeDynoNosGraph;
/* Rule-4 nitrous descriptors: physical depletion and torque bounds. */
int fe_dyno_nos_configure(FeDynoNos *n, float base0, float low0, float high0,
                          float base1, float low1, float high1);
float fe_dyno_nos_position(const FeDynoNos *n, uint8_t depletion);
int fe_dyno_nos_step(const FeDynoNos *n, float *position, uint8_t *depletion,
                     uint8_t *torque, int direction);
int fe_dyno_nos_graph(const FeDynoNos *n, uint8_t depletion, uint8_t torque, FeDynoNosGraph *out);
typedef struct {
    float input_low, input_high, display_low, display_high;
    float x, y, x_low, x_high, y_low, y_high;
} FeDynoNosView;
/* Slider bounds use normalized coordinates; graph coordinates use the
 * authored origin and the reloaded bytes, not the fractional slider value. */
int fe_dyno_nos_view(const FeDynoNos *n, uint8_t depletion, uint8_t torque, FeDynoNosView *out);
#endif

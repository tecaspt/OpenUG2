#ifndef FE_DYNO_GRAPH_H
#define FE_DYNO_GRAPH_H
#include <stdint.h>
typedef struct { float base[9], low[9], high[9], value[9], display[9]; int valid; } FeDynoGraph;
int fe_dyno_graph_configure(FeDynoGraph *g, const float base[9], const float low[9],
                            const float high[9], const float value[9]);
int fe_dyno_graph_step(FeDynoGraph *g, int point, int direction, uint8_t bytes[9]);
void fe_dyno_graph_load(FeDynoGraph *g, const uint8_t bytes[9]);
#endif

#ifndef OPENUG2_CAR_AUX_PAINT_H
#define OPENUG2_CAR_AUX_PAINT_H

#include "career_data.h"
#include "render_params.h"
#ifndef CAR_AUX_PAINT_NO_DRAW
#include "render.h"
#endif

typedef struct CarAuxPaint {
    const CdPaint *caliper, *muffler, *hose;
} CarAuxPaint;

/* The engine flag is true only for the engine model, when it is drawn. */
const CdPaint *car_aux_paint_select(const CarAuxPaint *paint, uint32_t material,
                                    int brake, int engine);
/* No paint leaves the entire parameter block untouched. */
void car_aux_paint_apply(UG2Params *params, const CdPaint *paint);
uint32_t car_aux_paint_material(uint32_t original, const CdPaint *paint);
#ifndef CAR_AUX_PAINT_NO_DRAW
void car_aux_paint_draw_brake(const RProg *rp, const UG2CarPipelines *cpipe,
                              GpuMesh *mesh, RhiTexture tex, int mode);
#endif
#endif

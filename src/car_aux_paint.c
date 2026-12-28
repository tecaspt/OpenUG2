#include "car_aux_paint.h"

/* Material identifiers are hashes of their names in the car assets. */
static uint32_t material_hash(const char *s) {
    uint32_t h = 0xffffffffu;
    while (*s) h = h * 33u + (unsigned char)*s++;
    return h;
}

const CdPaint *car_aux_paint_select(const CarAuxPaint *paint, uint32_t material,
                                    int brake, int engine) {
    if (!paint) return NULL;
    if (brake && (material == material_hash("CALIPER") || material == material_hash("CALLIPER")))
        return paint->caliper && paint->caliper->group == CD_PAINT_CALIPER ? paint->caliper : NULL;
    if (material == material_hash("EXHAUST_TIP"))
        return paint->muffler && paint->muffler->group == CD_PAINT_MUFFLER ? paint->muffler : NULL;
    if (engine && material == material_hash("HOSES"))
        return paint->hose && paint->hose->group == CD_PAINT_HOSE ? paint->hose : NULL;
    return NULL;
}

void car_aux_paint_apply(UG2Params *p, const CdPaint *paint) {
    if (!p || !paint) return;
    for (int i = 0; i < 3; i++) p->uColor[i] = paint->rgb[i] / 255.0f;
    p->uAlpha = paint->gloss / 255.0f;
    p->uDecal = 0;
    p->uPaintMask = 0;
    p->uRimTint = p->uUseTex > 0.5f ? 1.0f : 0.0f;
}

uint32_t car_aux_paint_material(uint32_t original, const CdPaint *paint) {
    return paint && paint->material ? paint->material : original;
}

#ifndef CAR_AUX_PAINT_NO_DRAW
/* Keep the selected diffuse texture and paint parameters on a brake slice. */
void car_aux_paint_draw_brake(const RProg *rp, const UG2CarPipelines *cpipe,
                                    GpuMesh *mesh, RhiTexture tex, int mode) {
    UG2Params saved=*rp->p;
    RhiStateSnapshot state; rhi_cmd_save_state(&state);
    int draw=mesh->draw_mode ? mesh->draw_mode : mode;
    rp->p->uUseTex=tex.id?1.f:0.f;
    rp->p->uAlphaTest=tex.id && draw==N2_DRAW_CUTOUT;
    rp->p->uTextureAlpha=tex.id && draw==N2_DRAW_BLEND;
    rp->p->uVColor=mesh->cbo.id?2.f:0.f;
    rhi_cmd_bind_texture(0,tex);
    rhi_cmd_bind_pipeline(rp->p->uTextureAlpha ? cpipe->glass : cpipe->opaque[RHI_CULL_NONE]);
    render_draw_gpumesh(mesh);
    *rp->p=saved; rhi_cmd_restore_state(&state);
}

#endif

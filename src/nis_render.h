#ifndef NIS_RENDER_H
#define NIS_RENDER_H
#include "car_lighting.h"
#include "nis_char.h"
#include "render.h"

/* Draws the characters of a NIS scene with the UG2 shader's retail SH path (the one night cars use).
 * Retail character shader vs_e094cb92 / ps_5af52a3d: oD0 = SH(n) * (DiffuseMin + n.v * DiffuseRange),
 * output 2 * texture * oD0; no specular, no environment. */
typedef struct NisRender NisRender;

/* `scene` is borrowed and must outlive the object. NULL on failure (GL state untouched). */
NisRender *nis_render_create(const NisSceneChars *scene);
void nis_render_free(NisRender *nr);

typedef struct {
    const RProg *r;              /* the UG2 program; the caller has set target, viewport and fog */
    const ClData *light;         /* light materials (GLOBALB); required */
    const float *view, *viewproj;/* column-major 4x4 */
    const float *eye;            /* camera position, world */
    const N2LightSrc *lights;    /* the district's lamps (world.neighborhood.lights); may be NULL */
    int nlights;
} NisRenderPass;

/* anchor: column-major, world = anchor * bundle position (rigid). frame30: scene frame at 30/s.
 * shadow: also draw a soft blob under each actor at anchor-local z = 0.
 * The shader parameters are restored; the next draw binds its own pipeline. Returns draw calls. */
int nis_render_draw(NisRender *nr, const NisRenderPass *pass, const float anchor[16], float frame30, int shadow);
#endif

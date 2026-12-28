/* The original tip icon and ring use the shared world particle renderer. */
#ifndef OPENUG2_WORLD_TIP_DRAW_H
#define OPENUG2_WORLD_TIP_DRAW_H
#include "shop_marker_draw.h"

#include "world_tip_assets.h"

typedef struct { ShopMarkerDraw draw; int initialized, selected; } WorldTipDraw;
static inline void world_tip_draw_init(WorldTipDraw *t, const char *root) {
    if (t->initialized) return;
    t->initialized = 1; t->selected = -1;
    long len = 0; unsigned char *data = load_global_car_data(root, &len);
    world_tip_markers_read(&t->draw.m, data, len); free(data);
    for (int i = 0; i < t->draw.m.nplacement; i++) {
        ShopPlacement *p = &t->draw.m.placement[i];
        memset(p->axis, 0, sizeof p->axis);
        for (int a = 0; a < 3; a++) p->axis[a][a] = 1;
        p->group = 1;
    }
    shop_fx_reset(&t->draw.fx, 1);
    t->draw.generation = 1;
    if (t->draw.m.nplacement) shop_marker_textures(&t->draw, root);
}
static inline int world_tip_draw_frame(WorldTipDraw *t, int selected, const float pos[3],
                                       const RProg *rp, const char *root, float dt, int particles,
                                       const float eye[3], const float V[16], const float P[16],
                                       const float MVP[16], int width) {
    world_tip_draw_init(t, root);
    for (int i = 0; i < t->draw.m.nplacement; i++) {
        ShopPlacement *p = &t->draw.m.placement[i];
        if (t->selected != selected) { t->draw.fx.emitter[i].n = 0; t->draw.fx.emitter[i].wait = 0; }
        p->group = selected >= 0 ? 2 : 1;
        if (selected >= 0 && pos) memcpy(p->pos, pos, sizeof p->pos);
    }
    t->selected = selected;
    return shop_marker_frame(&t->draw, rp, root, &t->draw.m, 0, 2, dt, particles, eye, V, P, MVP, width);
}
#endif

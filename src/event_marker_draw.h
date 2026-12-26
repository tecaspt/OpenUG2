/* Event markers use the shared shop particle renderer. */
#ifndef OPENUG2_EVENT_MARKER_DRAW_H
#define OPENUG2_EVENT_MARKER_DRAW_H
#include "event_markers.h"
#include "shop_marker_draw.h"

typedef struct { ShopMarkerDraw draw; int initialized, selected[EVENT_FAMILIES]; } EventMarkerDraw;
static inline void event_marker_init(EventMarkerDraw *e, const char *root) {
    if (e->initialized) return;
    e->initialized = 1;
    long len = 0; unsigned char *data = load_global_car_data(root, &len);
    event_markers_read(&e->draw.m, data, len); free(data);
    for (int i = 0; i < EVENT_FAMILIES; i++) e->selected[i] = -1;
    for (int i = 0; i < e->draw.m.nplacement; i++) {
        ShopPlacement *p = &e->draw.m.placement[i];
        memset(p->axis, 0, sizeof p->axis);
        for (int a = 0; a < 3; a++) p->axis[a][a] = 1;
        p->group = 1;
    }
    shop_fx_reset(&e->draw.fx, 1);
    e->draw.generation = 1;
    if (e->draw.m.nplacement) shop_marker_textures(&e->draw, root);
}
static inline int event_marker_available(const EventMarkerDraw *e, int family) {
    int parts = 0;
    for (int i = 0; i < e->draw.m.nplacement; i++) {
        const ShopFxDef *f = &e->draw.m.def[e->draw.m.placement[i].def];
        if (f->kind == family && e->draw.texture[f->texture].id) parts |= 1 << f->part;
    }
    return (parts & 3) == 3;
}
static inline int event_marker_frame(EventMarkerDraw *e, const EventChoice *choice, const RProg *rp, const char *root,
                                     float dt, int particles, const float eye[3], const float V[16], const float P[16],
                                     const float MVP[16], int width) {
    for (int i = 0; i < e->draw.m.nplacement; i++) {
        ShopPlacement *p = &e->draw.m.placement[i];
        int family = e->draw.m.def[p->def].kind;
        if (e->selected[family] != choice[family].index) {
            e->draw.fx.emitter[i].n = 0; e->draw.fx.emitter[i].wait = 0;
        }
        p->group = choice[family].index >= 0 ? 2 : 1;
        if (choice[family].index >= 0) memcpy(p->pos, choice[family].pos, sizeof p->pos);
    }
    for (int i = 0; i < EVENT_FAMILIES; i++) e->selected[i] = choice[i].index;
    return shop_marker_frame(&e->draw, rp, root, &e->draw.m, 0, 2, dt, particles, eye, V, P, MVP, width);
}
#endif

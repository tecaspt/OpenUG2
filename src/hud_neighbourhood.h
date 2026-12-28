#ifndef OPENUG2_HUD_NEIGHBOURHOOD_H
#define OPENUG2_HUD_NEIGHBOURHOOD_H

#include "career_data.h"
#include "ugui/ugui_core.h"
#include <stdio.h>

typedef struct { int zone, sampled; uint32_t key; } HudNeighbourhood;

/* Keep gaps within one drive, but never carry a label into a new one. */
static inline int hud_neighbourhood_departed(HudNeighbourhood *s, int driving) {
    if (driving || !s->sampled) return 0;
    *s = (HudNeighbourhood){0};
    return 1;
}

/* A null zone retains the previous label (0x5eb0a9-0x5eb0dd). */
static inline void hud_neighbourhood_sample(HudNeighbourhood *s, const CareerData *cd,
                                             unsigned frame, float x, float y) {
    if (s->sampled && (frame & 7u)) return;
    s->sampled = 1;
    int i = cd_hood_at(cd, x, y);
    s->zone = i + 1;
    if (i >= 0) {
        char name[64];
        snprintf(name, sizeof name, "NEIGHBOURHOOD_%s", cd->hood[i].name);
        s->key = ug_hash_upper(name);
    }
}

/* Returns whether the widget should start a new script; disabled widgets hide
 * without consuming the pending label (0x4a9e70). */
static inline int hud_neighbourhood_changed(uint32_t *shown, int *visible, uint32_t key, int enabled) {
    if (!enabled) { *visible = 0; return 0; }
    if (!key || key == *shown) return 0;
    *shown = key;
    *visible = 1;
    return 1;
}
#endif

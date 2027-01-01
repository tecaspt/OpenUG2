/* The iOS window stays at its full drawable size. Resolution changes
 * the scene target only. The six PC display modes belong to the save. */
#ifndef OPENUG2_IOS_SCENE_SIZE_H
#define OPENUG2_IOS_SCENE_SIZE_H

#include "options_menu.h"
#include <stdio.h>

#define IOS_SCENE_PERCENT "OpenUG2_iOSScenePercent"

typedef struct {
    OmHostRow row;
    OmText text[4];
    float scale[4];
    int selected, applied;
    char custom[12];
} IosSceneSize;

/* A command-line scale is a temporary selection, including non-preset
 * values. Only explicit changes in Display write the host preference. */
static inline float ios_scene_init(IosSceneSize *size, StRegStore *store, float requested) {
    static const char *const labels[] = {"50%", "75%", "100%"};
    uint32_t saved = 100;
    if (!(requested >= .5f && requested <= 1.f)) {
        if (!st_reg_get_dword(store, IOS_SCENE_PERCENT, &saved) ||
            (saved != 50 && saved != 75 && saved != 100)) saved = 100;
        requested = saved / 100.f;
    }
    int n = 0;
    for (int i = 0; i < 3; i++) {
        float value = .5f + .25f * i;
        if (value > requested && i && size->scale[n-1] < requested) {
            snprintf(size->custom, sizeof size->custom, "%.2f%%", requested * 100.f);
            size->text[n] = (OmText){0, size->custom};
            size->selected = n;
            size->scale[n++] = requested;
        }
        if (requested == value) size->selected = n;
        size->text[n] = (OmText){0, labels[i]};
        size->scale[n++] = value;
    }
    size->applied = size->selected;
    size->row = (OmHostRow){0xA9A76BBAu, "Resolution", size->text, n, &size->selected};
    return requested;
}

static inline int ios_scene_set(IosSceneSize *size, StRegStore *store, float *scale) {
    int i = size->selected;
    if (i < 0 || i >= size->row.ntext) return ST_E_ARG;
    *scale = size->scale[i];
    size->applied = i;
    if (size->text[i].text == size->custom) return ST_OK;
    return st_reg_set_dword(store, IOS_SCENE_PERCENT, (uint32_t)(100.f * *scale));
}
#endif

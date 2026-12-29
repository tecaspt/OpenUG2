#ifndef FE_RATING_BARS_H
#define FE_RATING_BARS_H
/* Car Lot, Quick Race Car Select and Performance Shop rating bars. */
#include "gui_view.h"

/* Backing, handle, solid and preview names for acceleration, top speed and handling. */
static const uint32_t fe_rating_nodes[3][4] = {
    { 0x70187fe5u, 0xdb1ce262u, 0x30cf3780u, 0xcd99bd38u },
    { 0x2c2f6ab0u, 0xd14c1fcdu, 0x164274cbu, 0x89b0a803u },
    { 0xaeee7572u, 0x1b13da4fu, 0x4ff66e8du, 0x0c6fb2c5u }
};

/* Retail rating bars (draw 0x540d20, margin 46 set by Car Lot init 0x4a22a0). FNG positions are centres in the
 * parent group; track = backing width - 2*46. Tab centre x = backing left + 46 + v*track, y = backing centre - 1;
 * fill size x = v*track, its left edge at backing left + 46, centre y = backing centre - 4. End caps stay authored. */
static inline void fe_rating_bars(GvScreen *s, const float v[3]) {
    for (int k = 0; k < 3; k++) {
        int bk = ug_scene_find_name(&s->scene, fe_rating_nodes[k][0]), tab = ug_scene_find_name(&s->scene, fe_rating_nodes[k][1]),
            cur = ug_scene_find_name(&s->scene, fe_rating_nodes[k][2]);
        if (bk < 0 || tab < 0 || cur < 0) continue;
        const float *bp = s->scene.nodes[bk].obj->pos, *bs = s->scene.nodes[bk].obj->size;
        /* 0x4ff550–0x4ff584 clamps the supplied value to the slider range. */
        float x = v[k] < 0 ? 0 : v[k] > 1 ? 1 : v[k], track = bs[0] - 2 * 46.f, left = bp[0] - bs[0] * .5f + 46.f;
        float tp[3] = { left + x * track, bp[1] - 1.f, s->scene.nodes[tab].obj->pos[2] };
        ug_scene_app_write(&s->scene, tab, UG_P_POS, 3, tp);
        float cs[3] = { x * track, s->scene.nodes[cur].obj->size[1], s->scene.nodes[cur].obj->size[2] };
        float cp[3] = { left + x * track * .5f, bp[1] - 4.f, s->scene.nodes[cur].obj->pos[2] };
        ug_scene_app_write(&s->scene, cur, UG_P_SIZE, 3, cs);
        ug_scene_app_write(&s->scene, cur, UG_P_POS, 3, cp);
    }
}

/* Preview draw 0x527170. Image positions are centres in the authored parent group. */
static inline void fe_rating_bar_segment(UgScene *scene, int node, float left, float top, float width) {
    const UgFngObject *obj = scene->nodes[node].obj;
    float pos[2] = { left + width * .5f, top + obj->size[1] * .5f };
    ug_scene_app_set_size(scene, node, width, obj->size[1]);
    ug_scene_app_write(scene, node, UG_P_POS, 2, pos);
}

static inline void fe_preview_bars(GvScreen *s, const uint32_t (*nodes)[4], int n, const float *current, const float *preview) {
    UgScene *scene = &s->scene;
    for (int k = 0; k < n; k++) {
        int bk = ug_scene_find_name(scene, nodes[k][0]);
        int tab = ug_scene_find_name(scene, nodes[k][1]);
        int cur = ug_scene_find_name(scene, nodes[k][2]);
        int delta = ug_scene_find_name(scene, nodes[k][3]);
        if (bk < 0 || cur < 0 || delta < 0) continue;

        const UgFngObject *back = scene->nodes[bk].obj;
        float track = back->size[0] - 2 * 46.f - 8.f;
        float left = back->pos[0] - back->size[0] * .5f + 46.f;
        float top = back->pos[1] - back->size[1] * .5f;
        float lo = current[k] < preview[k] ? current[k] : preview[k];
        float hi = current[k] > preview[k] ? current[k] : preview[k];
        float solid = lo * track;
        float change = (hi - lo) * track;

        fe_rating_bar_segment(scene, cur, left + 8.f, top + 9.f, solid);
        fe_rating_bar_segment(scene, delta, left + 8.f + solid, top + 9.f, change);
        scene->nodes[delta].app_hidden = (change == 0.f);
        if (change != 0.f) {
            uint32_t script = preview[k] > current[k] ? 0x3acebfacu : 0x88adc0b0u; /* ToGreater / ToLesser */
            const UgScript *active = scene->nodes[delta].pl.cur;
            if (!active || active->id != script) ug_scene_start_script(scene, delta, script);
        }
        if (tab < 0) continue;   /* no handle on the parts page */
        const UgFngObject *handle = scene->nodes[tab].obj;
        float pos[2] = { left + 8.f + solid + change - 9.f + handle->size[0] * .5f,
                         top + 7.f + handle->size[1] * .5f };
        ug_scene_app_write(scene, tab, UG_P_POS, 2, pos);
    }
}

static inline void fe_rating_bars_preview(GvScreen *s, const float current[3], const float preview[3]) {
    fe_preview_bars(s, fe_rating_nodes, 3, current, preview);
}

#endif

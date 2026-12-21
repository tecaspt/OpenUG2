#include "fe_crib_save_view.h"
#include "fe_mc_locale.h"
#include <stdio.h>
#include <string.h>

static void local(UgAssets *a, unsigned id, const char *fallback, char *out, size_t cap) {
    if (!fe_mc_locale_file(a->dir, a->language, id, out, cap))
        snprintf(out, cap, "%s", fallback);
}
void fcsv_open(FeCribSaveView *v, UgAssets *a, const char *profile) {
    memset(v, 0, sizeof *v); v->page = v->focus = -1;
    snprintf(v->profile, sizeof v->profile, "%s", profile ? profile : "");
    if (!a) return;
    local(a, 3, "Yes", v->button[0], sizeof v->button[0]);
    local(a, 4, "No", v->button[1], sizeof v->button[1]);
    local(a, 5, "Continue", v->button[2], sizeof v->button[2]);
    gv_screen_load(&v->scr, a, "MC_Main.fng");
}
static void node_hidden(UgScene *scene, uint32_t hash, int hidden) {
    int at = ug_scene_find_name(scene, hash);
    if (at >= 0) scene->nodes[at].app_hidden = hidden;
}
static void node_text(UgScene *scene, uint32_t hash, const char *text) {
    int at = ug_scene_find_name(scene, hash);
    if (at >= 0) scene->nodes[at].text_override = text;
}
static void button_focus(UgScene *scene, int index, int active) {
    const uint32_t script = active ? 0x249db7b7u : 0x7ab5521au;
    int text = ug_scene_find_name(scene, 0xb8a7c6ccu + (uint32_t)index);
    int box = ug_scene_find_name(scene, 0xb1000cc6u + (uint32_t)index);
    if (text >= 0) {
        ug_scene_start_script(scene, text, script);
        if (active) ug_scene_set_focus(scene, text);
    }
    if (box >= 0) ug_scene_start_script(scene, box, script);
}
void fcsv_sync(FeCribSaveView *v, UgAssets *a, const FeCribSave *s, float ms) {
    if (!v || !a || !s || !v->scr.loaded) return;
    if (s->page == FCS_CONFIRM || s->page == FCS_OVERWRITE || s->page == FCS_RESULT) {
        int focus = s->page == FCS_RESULT ? 2 : s->yes ? 0 : 1;
        if (v->page != (int)s->page) {
            if (s->page == FCS_CONFIRM) {
                const char *fmt = gv_text(a, 0x2a9ba6f9u, "Are you sure you want to save^the profile named %s?");
                if (!fe_mc_format(fmt, v->profile, v->message, sizeof v->message)) v->message[0] = 0;
            } else if (s->page == FCS_OVERWRITE) {
                local(a, 7, "Overwrite the previous save?", v->message, sizeof v->message);
            } else {
                char fmt[256];
                local(a, s->success ? 8 : 9, s->success ? "Save complete." : "Unable to save %1.", fmt, sizeof fmt);
                if (!fe_mc_format(fmt, v->profile, v->message, sizeof v->message)) v->message[0] = 0;
            }
            UgScene *scene = &v->scr.scene;
            node_text(scene, 0x1e2640fau, v->message);
            node_hidden(scene, 0x6042a783u, 1);
            for (int i = 0; i < 6; i++) {
                int shown = s->page == FCS_RESULT ? i == 2 : i < 2;
                node_hidden(scene, 0xb8a7c6ccu + (uint32_t)i, !shown);
                node_hidden(scene, 0xb1000cc6u + (uint32_t)i, !shown);
                if (i < 3) node_text(scene, 0xb8a7c6ccu + (uint32_t)i, v->button[i]);
            }
            v->page = (int)s->page; v->focus = -1;
        }
        if (focus != v->focus) {
            if (v->focus >= 0) button_focus(&v->scr.scene, v->focus, 0);
            button_focus(&v->scr.scene, focus, 1);
            v->focus = focus;
        }
        v->show = 1;
    } else v->show = 0;
    gv_screen_update(&v->scr, ms);
}
void fcsv_close(FeCribSaveView *v) {
    if (!v) return;
    gv_screen_free(&v->scr);
    memset(v, 0, sizeof *v);
}
int fcsv_hit(const FeCribSave *s, float x, float y) {
    if (!s || y < 144 || y > 186) return -1;
    if (s->page == FCS_CONFIRM || s->page == FCS_OVERWRITE) {
        if (x >= -256 && x <= -42) return 0;
        if (x >= 42 && x <= 256) return 1;
    } else if (s->page == FCS_RESULT && x >= -99 && x <= 115) return 2;
    return -1;
}

#include "fe_sponsor.h"
#include "fe_binding.h"
#include "fe_screen.h"
#include "ugui/ugui_core.h"
#include "ugui/ugui_face.h"
#include <stdio.h>
#include <string.h>

void fsp_open(FeSponsor *p, const CareerData *cd, const CareerState *s)
{
    memset(p, 0, sizeof *p); p->bank = s->bank;
    for (int st = 0; st < cd->nstage; st++) if (cd->stage[st].index == s->stage)
        for (int k = 0; k < cd->stage[st].nsponsors && k < 5; k++)
            for (int j = 0; j < cd->nsponsor; j++) if (p->n < 5 && cd->sponsor[j].hash == cd->stage[st].sponsor[k]) {
                int i = p->n++; p->offer[i] = cd->sponsor[j]; p->index[i] = j;
                p->eligible[i] = cr_sponsor_eligible(s, cd, j);
            }
}
int fsp_input(FeSponsor *p, int in)
{
    if (in == FES_IN_BACK) { if (p->page == 1) {p->page = 0; return FSP_PAGE;} return FSP_LEAVE; }
    if (p->page == 1 && p->n) {
        if ((in == FES_IN_LEFT || in == 5) && p->sel > 0) p->sel--;
        if ((in == FES_IN_RIGHT || in == 6) && p->sel + 1 < p->n) p->sel++;
    }
    if (in != FES_IN_ACCEPT) return FSP_NONE;
    if (p->page == 2) return FSP_LEAVE;
    if (p->page == 0) {p->page = 1; return FSP_PAGE;}
    return p->n && p->eligible[p->sel] ? FSP_SIGN : FSP_NONE;
}
const char *fsp_package(const FeSponsor *p)
{
    return p->page == 0 ? "UI_SponsorPopup.fng" : p->page == 1 ? "UI_Sponsorship_new.fng" : "UI_RewardsSponsor.fng";
}
int fsp_bind(FeSponsor *p, GvScreen *s, const UgAssets *a)
{
    const char *name = fsp_package(p);
    if (!gv_screen_load(s, a, name)) return 0;
    for (unsigned k = 0; k < sizeof fe_binding_sets / sizeof fe_binding_sets[0]; k++)
        if (!strcmp(fe_binding_sets[k].package, name)) {
            for (int j = 0; j < fe_binding_sets[k].count; j++)
                if (fe_identity_find(s->pk, &fe_binding_sets[k].identity[j]) < 0) {
                    snprintf(s->status, sizeof s->status, "sponsor identity mismatch"); return 0;
                }
            return 1;
        }
    return 0;
}
static void set_text(GvScreen *s, uint32_t hash, const char *value)
{
    int at = ug_scene_find_name(&s->scene, hash);
    if (at >= 0) {s->scene.nodes[at].text_override = value; s->scene.nodes[at].app_hidden = !value[0];}
}
int fsp_sync(FeSponsor *p, GvScreen *s)
{
    if (!s->loaded || !p->n) return 0;
    const CdSponsor *sp = &p->offer[p->sel]; const UgAssets *a = s->assets;
    for (int j = 0; j < s->scene.n; j++) {
        UgNode *n = &s->scene.nodes[j]; const char *t = n->obj->text;
        if (n->obj->is_text && t && (strstr(t, "$JOY") || strstr(t, "Event Handler") ||
            strstr(t, "WWWW") || strstr(t, "99999") || !strcmp(t, "PLAYER NAME") || strstr(t, "Descriptions"))) n->app_hidden = 1;
    }
    if (p->page == 0) return 1;
    /* The reward package parks five untextured 118x59 white quads as the brand-icon animation set
       (0x4b4e388c..88, composed centres x -372..-442 / y 295..153). The choice package holds the
       same five far above the visible field and slides them in on confirm; the reward page has no
       such animation host, so a wide window exposes them as grey stair blocks bottom-left. Retail
       never shows them there [data]; hide the set on page 2 only. */
    if (p->page == 2)
        for (uint32_t h = 0x4b4e3888u; h <= 0x4b4e388cu; h++) {
            int at = ug_scene_find_name(&s->scene, h);
            if (at >= 0) s->scene.nodes[at].app_hidden = 1;
        }
    char key[80]; snprintf(key, sizeof key, "SPONSOR_%s", sp->name);
    snprintf(p->name, sizeof p->name, "%s%s", gv_text(a, ug_hash_upper(key), sp->name),
             p->eligible[p->sel] || p->page == 2 ? "" : " (LOCKED)");
    set_text(s, 0xf13f76b4u, p->name);
    snprintf(key, sizeof key, "DECAL_ICON_%s", sp->name);
    int logo = ug_scene_find_name(&s->scene, 0xb04669e3u);
    if (logo >= 0) {
        /* The choice page lives only in the in-game asset set [data - UI_Sponsorship_new.fng is in
           none of the front-end packs], and the node is authored untextured (res
           '(Untextured Simple Image)', tex 0) [data]: retail binds the brand icon at run time. The
           DECAL_ICON_* textures are in that same set [data], so this resolves through `a`; the box
           hides only if the key is genuinely absent, never as white placeholder art.
           The authored initial colour is white opaque (SA block 255,255,255,255 [data]); the Init
           script's tracks set the evaluated alpha to 0, so the node composes wcolor.a = 0 [data]
           and ug_scene_draw skips every zero-alpha node (its first draw guard): the bound icon
           stays invisible. With the icon bound, give the quad an opaque white base through
           ug_scene_app_write - the authored colour track re-scales its fades from it (gui_view.c
           set_color does the same for carousel slots). The icon's own alpha is the texture's
           (DECAL_ICON_* is a sticker: white art on a transparent field). */
        int tex = gv_texture(a, ug_hash_upper(key));
        s->scene.nodes[logo].tex_override = tex;
        s->scene.nodes[logo].app_hidden = !tex;
        if (tex) {
            static const float white_opaque[4] = {255, 255, 255, 255};
            ug_scene_app_write(&s->scene, logo, UG_P_COLOR, 4, white_opaque);
        }
    }
    snprintf(p->signing, sizeof p->signing, "$%u", sp->signing);
    snprintf(p->bonus, sizeof p->bonus, "$%u", sp->url_bonus);
    snprintf(p->balance, sizeof p->balance, "$%lld", p->bank);
    set_text(s, 0xf25b6bbau, p->signing); set_text(s, 0x7d8e1791u, p->bonus);
    set_text(s, 0xeb3a688au, p->balance); set_text(s, 0xeb406fecu, "");
    snprintf(key, sizeof key, "SPONSOR_DETAILS_%s", sp->name);
    const char *body = gv_text(a, ug_hash_upper(key), "");
    snprintf(p->body, sizeof p->body, "%s", body);
    for (char *c = p->body; *c; c++) if (*c == '^') *c = '\n';
    /* Retail's rows are independently wrapped; render one measured block in their column. */
    for (int k = 0; k < 10; k++) {
        uint32_t hash = k == 9 ? 0x9577494au : 0xfcc58ddau + (uint32_t)k;
        set_text(s, hash, "");
    }
    snprintf(key, sizeof key, "SPONSOR_INFO_%s", sp->name);
    snprintf(p->races, sizeof p->races, "%s", gv_text(a, ug_hash_upper(key), ""));
    for (char *c = p->races; *c; c++) if (*c == '^') *c = '\n';
    /* Node roles read from the authored sample texts [data - fng_dump of both packages]:
       0xf13cef3f is the "Required race descriptions\n" slot (reward package: authored point
       (16,85), inside the "3. REQUIRED RACES" box that spans y 9..173); 0x4b7ead10 carries the
       label "Sponsor Race Purse:" and 0x195d8d22 the "- -" value inside the row-1 money cell
       (both at y 60..62, inside the row box 0x4335c029 with its 52x32 money image 0x089440de).
       The reward package reuses the same node ids [data - fe_binding.h], so the old page-2
       binding drew the description string into the purse label slot: its ink (measured x
       666..818, rows 246..270 in the 1280x720 probe) overlapped the row-1 box lower edge at
       row 267 and ran through the money cell. The description slot takes the string on both
       pages [data - fe_binding.h pairs 0xf13cef3f with the choice page (set 2,9) and the reward
       page (set 2,1) alike]; the reward page's slot anchors at y 85, 25 units above the old
       position, inside the section-3 box instead of the row. The money slot stays blank
       [data - the 16-byte contract table (name, url bonus, three race kinds, hash, signing,
       reputation) carries no purse amount; race purses pay through the ordinary race reward]. */
    set_text(s, 0xf13cef3fu, p->races);
    set_text(s, 0x195d8d22u, ""); set_text(s, 0x4b7ead10u, "");
    ug_scene_relayout(&s->scene);
    return 1;
}

void fsp_draw(FeSponsor *p, GvScreen *s, UgCanvas *cv)
{
    if (!p || !s->loaded || p->page == 0) return;
    int at = ug_scene_find_name(&s->scene, 0xfcc58ddau);
    if (at < 0) return;
    const UgFace *previous = ug_text_face();
    ug_text_set_face(s->scene.nodes[at].face);
    float scale = .58f, width = 0, height = 0;
    for (int k = 0; k < 12; k++) {
        ug_text_measure(p->body, scale, 250/scale, 0, UG_GLYPHS_MOUSE, &width, &height);
        if (height <= 173) break;
        scale *= .94f;
    }
    ug_text_draw(cv, p->body, -277, -21, scale, (UgColor){230,230,230,255}, 0, 250/scale, 0, UG_GLYPHS_MOUSE);
    ug_text_set_face(previous);
}

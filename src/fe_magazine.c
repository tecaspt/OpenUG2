/* fe_magazine.c -- see fe_magazine.h. Binding follows fe_sms.c/fe_status.c: a node is addressed by its
 * name hash, unearned browse-strip slots are hidden rather than shown with the authored placeholder,
 * the reader photo slot uses a saved cover or fallback texture, and the identity set comes from
 * fe_binding.h. Node identities are in docs/parity/CAREER-STATUS.md and the census
 * (tools/fng_response_dump.c): SELECT's "mag name"/"mag body" caption nodes (0x9e302291 / 0x3554deb1),
 * the three-slot browse strip (three GROUP containers named 0x371f1c93 under the content group
 * 0x000dd2ff), and VIEW's photo image by GUID 0x000e093f (the U2_magazine_texture.tga frame around
 * the runtime photo; its name_hash 0xd1cc9c37 is reused elsewhere in FrontB, so only the GUID is
 * unique). */
#include "fe_magazine.h"
#include "fe_cover_tex.h"
#include "fe_cover_art.h"
#include "fe_cover_compose.h"
#include "fe_cover_fallback.h"
#include "career.h"
#include "fe_binding.h"
#include "fe_screen.h"
#include "gui_view.h"
#include "ugui/ugui_assets.h"
#include "ugui/ugui_bundle.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The viewer returns to the selector on a failed retail read (0x565c23–0x565c59).
 * This host-only reconstruction uses the reward setup, not the lost capture.
 * TODO(0x523d5c–0x523ecb, 0x55b3dd–0x55b495): resolve the remaining
 * camera/scene effects, retail layer ordering and dynamic cover text. The retail
 * reader does not regenerate a missing capture (0x565b50–0x565c59). Artwork
 * is sampled in the 512x512 node coordinates even for smaller streaming textures.
 * Its award
 * screen selects four art keys and two scene keys using shared clock-seeded RNG
 * (0x5105c0–0x510679, 0x43c1c0, 0x57ecd8–0x57ed04); the saved image does
 * not preserve that RNG history. The title seed below is a host approximation. */
#define COVER_W 333
#define COVER_H 430
static int cover_texture(const UgAssets *ca, const CareerData *cd, int cover, int dvd) {
    if (!ca || !cd || cover < 0 || cover >= (dvd ? CR_DVD_COVERS : CR_MAG_COVERS)) return 0;
    if (!dvd && cover >= cd->nmagazine) return 0;
    uint32_t title = dvd ? cd->dvd_title_key[cover] : cd->magazine[cover].title_key;
    /* A missing setup key uses the first setup record (0x523d17-0x523d3b). */
    UgAssets *a = (UgAssets *)ca;
    char source[80];
    snprintf(source, sizeof source, "host-cover-%08x", title);
    for (int i = 0; i < a->tex.n; i++)
        if (a->tex.t[i].rgba && !strcmp(a->tex.t[i].source, source)) return i + 1;
    /* Stable host seed: the original shared RNG state was never saved with the award. */
    uint32_t state = fe_cover_fallback_seed(title);
    FeCoverArtSelection selection = {0};
    if (!fe_cover_art_select(a, title, &state, &selection) || !fe_cover_art_complete(&selection)) return 0;
    FeCoverLayer images[FE_COVER_LAYERS] = {{0}};
    for (int i = 0; i < FE_COVER_LAYERS; i++) {
        int layer = selection.layers[i];
        if (layer <= 0 || layer > a->tex.n) continue;
        UgTexture *t = &a->tex.t[layer - 1];
        images[i] = (FeCoverLayer){ug_texlib_pixels(&a->tex, layer - 1), t->w, t->h};
    }
    uint8_t *out = malloc((size_t)COVER_W * COVER_H * 4);
    if (!out) return 0;
    if (!fe_cover_compose(out, COVER_W, COVER_H, images)) { free(out); return 0; }
    UgTexture *grown = realloc(a->tex.t, (size_t)(a->tex.n + 1) * sizeof *grown);
    if (!grown) { free(out); return 0; }
    a->tex.t = grown; a->tex.cap = a->tex.n + 1;
    UgTexture *t = &a->tex.t[a->tex.n];
    *t = (UgTexture){.w = COVER_W, .h = COVER_H, .fmt = UG_PF_BGRA8, .levels = 1, .rgba = out};
    snprintf(t->source, sizeof t->source, "%s", source);
    int result = ++a->tex.n;
    ug_texlib_index(&a->tex);
    return result;
}

/* ---- pure state machine ---- */

/* 0x510d50–0x510de6 gates the selector on earned records. TODO
 * (0x510d50–0x510de6, 0x54b150–0x54b201): exact retail list composition
 * is unverified; use earned host mask indices in career order. */
static void rebuild(FeMagazine *s) {
    s->nwon = 0;
    if (!s->cs) return;
    int count = s->dvd ? CR_DVD_COVERS : CR_MAG_COVERS;
    for (int i = 0; i < count; i++)
        if (s->dvd ? cr_dvd_won(s->cs, i) : cr_mag_won(s->cs, i)) s->won[s->nwon++] = i;
}

/* The DVD entry sets selector mode 2 (0x4afb20, 0x53ddf0–0x53de24).
 * Initialize the mode before building the list, so its contents and gate
 * always use the same award type. */
static void open_covers(FeMagazine *s, const CareerState *cs, const CareerData *cd, int photo, int dvd) {
    if (!s) return;
    memset(s, 0, sizeof *s);
    s->cs = cs; s->cd = cd; s->photo = photo; s->dvd = dvd;
    s->page = FMAG_SELECT;
    rebuild(s);
}

void fmag_open_dvds(FeMagazine *s, const CareerState *cs, const CareerData *cd) {
    open_covers(s, cs, cd, 0, 1);
}

void fmag_open(FeMagazine *s, const CareerState *cs, const CareerData *cd, int photo) {
    open_covers(s, cs, cd, photo, 0);
}
void fmag_set_storage(FeMagazine *s, const char *root, const char *profile) {
    if (!s) return;
    int n = snprintf(s->cover_root, sizeof s->cover_root, "%s", root ? root : "");
    if (n < 0 || (size_t)n >= sizeof s->cover_root) s->cover_root[0] = 0;
    n = snprintf(s->cover_profile, sizeof s->cover_profile, "%s", profile ? profile : "");
    if (n < 0 || (size_t)n >= sizeof s->cover_profile) s->cover_profile[0] = 0;
    s->saved_checked = s->saved_texture = 0;
}

FmagPage fmag_page(const FeMagazine *s) { return s ? s->page : FMAG_SELECT; }

int fmag_shown(const FeMagazine *s) {
    if (!s || s->page != FMAG_VIEW || s->nwon == 0) return -1;
    int at = s->first + s->sel; if (at < 0) at = 0; if (at >= s->nwon) at = s->nwon - 1;
    return s->won[at];
}

FmagEvent fmag_input(FeMagazine *s, int in) {
    if (!s) return FMAG_EV_NONE;
    switch (in) {
    case FES_IN_LEFT: case FES_IN_RIGHT: {
        int d = in == FES_IN_LEFT ? -1 : 1;
        if (s->page == FMAG_SELECT && s->nwon) {
            int total = s->nwon, win = total < FMAG_WINDOW ? total : FMAG_WINDOW;
            int pos = s->first + s->sel;                 /* absolute index of the selection */
            /* The selector's shared list clamps at both ends (0x557f42, 0x527730). */
            if (pos + d >= 0 && pos + d < total) pos += d;
            if (pos < s->first) s->first = pos;
            else if (pos >= s->first + win) s->first = pos - win + 1;
            s->sel = pos - s->first;
        }
        return FMAG_EV_NONE;
    }
    case FES_IN_ACCEPT:
        if (s->page == FMAG_SELECT) {
            if (s->nwon == 0) return FMAG_EV_NONE;       /* nothing earned: nothing to open */
            s->page = FMAG_VIEW;                         /* open the selected cover */
        } else {
            s->page = FMAG_SELECT;                       /* reader -> back to the list */
        }
        return FMAG_EV_NONE;
    case FES_IN_BACK:
        if (s->page == FMAG_VIEW) { s->page = FMAG_SELECT; return FMAG_EV_NONE; }
        return FMAG_EV_BACK;                             /* select -> leave the family */
    default: return FMAG_EV_NONE;
    }
}

/* ---- package binding ---- */

static int mag_set(const char *package) {
    for (unsigned k = 0; k < sizeof fe_binding_sets / sizeof fe_binding_sets[0]; k++)
        if (!strcmp(fe_binding_sets[k].package, package)) return (int)k;
    return -1;
}

static const char *mag_package(FmagPage page) {
    return page == FMAG_VIEW ? "UI_MagazineView.fng" : "UI_MagazineSelect.fng";
}

int fmag_bind(FeMagazine *s, GvScreen *scr, const UgAssets *a) {
    if (!s || !scr) return 0;
    const char *pkg = mag_package(s->page);
    if (!gv_screen_load(scr, a, pkg)) return 0;
    int set = mag_set(pkg);
    if (set < 0) { snprintf(scr->status, sizeof scr->status, "%.31s identity set missing", pkg); return 0; }
    for (int i = 0; i < fe_binding_sets[set].count; i++)
        if (fe_identity_find(scr->pk, &fe_binding_sets[set].identity[i]) < 0) {
            snprintf(scr->status, sizeof scr->status, "%.31s identity mismatch (GUID %05x)",
                     pkg, (unsigned)fe_binding_sets[set].identity[i].guid);
            return 0;
        }
    return 1;
}

/* Scene index of the k-th GROUP node whose name hash AND parent_guid both match. The retail browse
 * strip authors three cover-slot GROUPs as children of the content group 0x000dd2ff (name hash
 * 0x371f1c93); parent + GROUP narrows to those three, because the same name also labels standalone
 * highlight and arrow images elsewhere in the package. -1 when fewer than k+1 such nodes exist. */
static int nth_cover(const GvScreen *scr, uint32_t h, uint32_t parent, int k) {
    /* The browse-strip slots are GROUP containers (each wraps an IMAGE child); the retail package
     * reuses the same name_hash for decorative arrows elsewhere, so both the parent guid and the
     * GROUP type narrow to the three slots under 0x000dd2ff. */
    for (int i = 0, seen = 0; i < scr->scene.n; i++) {
        const UgFngObject *o = scr->scene.nodes[i].obj;
        if (o->name_hash == h && o->parent_guid == parent && o->type == UG_OBJ_GROUP)
            if (seen++ == k) return i;
    }
    return -1;
}

/* Scene index of the first node (any kind) with name hash `h`; -1 when absent. */
static int find_node(const GvScreen *scr, uint32_t h) {
    for (int i = 0; i < scr->scene.n; i++) if (scr->scene.nodes[i].obj->name_hash == h) return i;
    return -1;
}
/* The retail MagazineView photo slot is addressed by GUID, not by a name hash (its authored
 * name_hash 0xd1cc9c37 is shared with other decorative images across FrontB). */
static int find_guid(const GvScreen *scr, uint32_t g) {
    for (int i = 0; i < scr->scene.n; i++) if (scr->scene.nodes[i].obj->guid == g) return i;
    return -1;
}

/* The selector binds award +0x28 with _TITLE and _BODY suffixes (0x54b1c1–0x54b1f6). */
static uint32_t suffix_key(uint32_t key, const char *suffix) {
    for (; *suffix; suffix++) key = key * 33u + (uint8_t)*suffix;
    return key;
}

static uint32_t selected_key(const FeMagazine *s) {
    if (!s || !s->cd || s->nwon <= 0) return 0;
    int pos = s->first + s->sel;
    if (pos < 0 || pos >= s->nwon) return 0;
    int cover = s->won[pos];
    if (s->dvd) return cover >= 0 && cover < CR_DVD_COVERS ? s->cd->dvd_title_key[cover] : 0;
    return cover >= 0 && cover < s->cd->nmagazine ? s->cd->magazine[cover].title_key : 0;
}

static void select_body(FeMagazine *s, const UgAssets *a) {
    uint32_t key = selected_key(s);
    snprintf(s->body, sizeof s->body, "%s", key ? gv_text(a, suffix_key(key, "_BODY"), "") : "");
}

static int select_caption(const FeMagazine *s, const UgAssets *a, char *out, size_t cap) {
    if (!s || s->nwon == 0) return 0;
    int pos = s->first + s->sel; if (pos < 0) pos = 0; if (pos >= s->nwon) pos = s->nwon - 1;
    int cover = s->won[pos];
    if (s->dvd) {
        char fallback[48];
        snprintf(fallback, sizeof fallback, "DVD Cover #%d", cover + 1);
        uint32_t key = s->cd ? s->cd->dvd_title_key[cover] : 0;
        snprintf(out, cap, "%s", key ? gv_text(a, suffix_key(key, "_TITLE"), fallback) : fallback);
    } else {
        char fallback[48];
        snprintf(fallback, sizeof fallback, "Magazine %d", pos + 1);
        uint32_t key = s->cd && cover < s->cd->nmagazine ? s->cd->magazine[cover].title_key : 0;
        snprintf(out, cap, "%s", key ? gv_text(a, suffix_key(key, "_TITLE"), fallback) : fallback);
    }
    return 1;
}

/* The viewer binds the captured image when available (0x565cc1-0x565d02).
 * Share that lookup with the selector so its thumbnail reflects the saved award. */
static int saved_cover_texture(FeMagazine *s, const UgAssets *a, int cover) {
    if (cover < 0 || !s->cover_root[0] || !s->cover_profile[0]) return 0;
    if (!s->saved_checked || s->saved_cover != cover) {
        CrAward award = {s->dvd ? CR_AWARD_DVD : CR_AWARD_MAGAZINE, cover};
        s->saved_texture = fe_cover_texture((UgAssets *)a, s->cover_root, s->cover_profile, award);
        s->saved_cover = cover;
        s->saved_checked = 1;
    }
    return s->saved_texture;
}

static void sync_select(FeMagazine *s, GvScreen *scr, const UgAssets *a,
                        char *capbuf, size_t capcap) {
    /* Hide the browse-strip slots the player has not earned, so no authored placeholder cover shows. */
    for (int slot = 0; slot < FMAG_WINDOW; slot++) {
        int at = nth_cover(scr, 0x371f1c93u, 0x000dd2ffu, slot);
        if (at < 0) continue;
        int earned = s->first + slot < s->nwon;
        scr->scene.nodes[at].app_hidden = earned ? 0 : 1;
    }
    /* Fill the caption for the selected cover. capbuf belongs to the caller (fstat_sync-style: the
     * scene keeps text_override by pointer until the next bind, so the storage must outlive sync). */
    static const char empty[] = "";
    int filled = select_caption(s, a, capbuf, capcap);
    const char *txt = filled ? capbuf : empty;
    int at = find_node(scr, 0x9e302291u);
    if (at >= 0) { scr->scene.nodes[at].text_override = txt; scr->scene.nodes[at].app_hidden = 0; }
    at = find_node(scr, 0x3554deb1u);          /* selected award body */
    if (at >= 0) {
        select_body(s, a);
        scr->scene.nodes[at].text_override = s->body;
        scr->scene.nodes[at].app_hidden = !s->body[0];
    }
    if (s->dvd) {
        at = find_node(scr, 0x42adb44cu);
        if (at >= 0) scr->scene.nodes[at].text_override = gv_text(a, 0x653b26c4u, "DVD Covers");
        at = find_node(scr, 0x010cba23u);
        if (at >= 0) scr->scene.nodes[at].text_override = gv_text(a, 0xbb097ca1u, "DVD Covers");
    }
    /* Task AS review: the retail template ships two "(Untextured Simple Image)" quads -- authored
     * plain white rectangles, not textures -- that retail masks with content. Nothing in the
     * discovered state fills them, so they show as solid white plates on screen: the right-hand
     * plate under the carousel (0xd29141b4, child of the content group 0x8d7e0c53) and the
     * centre cover-slot plate (0xb04669e3). Both are hidden rather than faked with content.
     * The "Option title" placeholder text (0x5e7b09c9) is given the same caption as the name line
     * (there is no other per-cover fact) so no template literal reaches the screen. */
    at = find_node(scr, 0xd29141b4u);
    if (at >= 0) scr->scene.nodes[at].app_hidden = 1;
    /* The centre plate (118x59, authored as a plain white quad) becomes the thumbnail of the selected
     * cover: its masthead band (the top 168 texel rows, a 2:1 crop) from the cover face. */
    at = find_node(scr, 0xb04669e3u);
    if (at >= 0) {
        int pos = s->first + s->sel;
        if (pos >= s->nwon) pos = s->nwon - 1;
        int tex = s->nwon > 0 && pos >= 0 ? saved_cover_texture(s, a, s->won[pos]) : 0;
        if (!tex && s->nwon > 0 && pos >= 0) tex = cover_texture(a, s->cd, s->won[pos], s->dvd);
        UgNode *n = &scr->scene.nodes[at];
        n->app_hidden = tex ? 0 : 1;
        if (tex) {
            float white[4] = { 255, 255, 255, 255 }, uv0[2] = { 0, 0 }, uv1[2] = { 1, 168.0f / COVER_H };
            n->tex_override = tex;
            ug_scene_app_write(&scr->scene, at, UG_P_COLOR, 4, white);
            ug_scene_app_write(&scr->scene, at, UG_P_UV0, 2, uv0);
            ug_scene_app_write(&scr->scene, at, UG_P_UV1, 2, uv1);
        }
    }
    at = find_node(scr, 0x5e7b09c9u);
    if (at >= 0) {
        if (filled) { scr->scene.nodes[at].text_override = capbuf; scr->scene.nodes[at].app_hidden = 0; }
        else { scr->scene.nodes[at].text_override = empty; scr->scene.nodes[at].app_hidden = 1; }
    }
}

static void sync_view(FeMagazine *s, GvScreen *scr, const UgAssets *a) {
    /* The reader draws five images of the U2_magazine_texture alias: the centre cover (GUID 0x000e093f,
     * 344x428, name hash 0xd1cc9c37 which other FrontB packages reuse) and four frame strips (top/bottom
     * 0xf894e63b / 0xf894e61a, left/right 0xf894e302 / 0x1641f9e1). The alias is a placeholder (a glyph),
     * so the strips are always hidden. The centre image prefers the saved cover;
     * older awards use the artwork or car-render fallback. */
    static const uint32_t strip[] = { 0xf894e63bu, 0xf894e61au, 0xf894e302u, 0x1641f9e1u };
    for (unsigned k = 0; k < sizeof strip / sizeof strip[0]; k++) {
        int at = find_node(scr, strip[k]);
        if (at >= 0) scr->scene.nodes[at].app_hidden = 1;
    }
    /* The authored BACK button (text 0xb8a7c6d0 + glow 0xe0af7b91 + frame 0x1c7fcf8b, bottom right) is
     * hidden: the host's own Back hint is the control, and the retail text would sit in an empty frame. */
    static const uint32_t back[] = { 0xb8a7c6d0u, 0xe0af7b91u, 0x1c7fcf8bu };
    for (unsigned k = 0; k < sizeof back / sizeof back[0]; k++) {
        int bt = find_node(scr, back[k]);
        if (bt >= 0) scr->scene.nodes[bt].app_hidden = 1;
    }
    int at = find_guid(scr, 0x000e093fu);
    if (at < 0) return;
    int cover = fmag_shown(s);
    if (cover < 0) s->saved_texture = s->saved_checked = 0;
    int tex = saved_cover_texture(s, a, cover);
    if (!tex && cover >= 0) tex = cover_texture(a, s->cd, cover, s->dvd);
    if (!tex) tex = s->photo;
    UgNode *n = &scr->scene.nodes[at];
    n->app_hidden = tex ? 0 : 1;
    if (tex) {
        float white[4] = { 255, 255, 255, 255 }, uv0[2] = { 0, 0 }, uv1[2] = { 1, 1 };
        n->tex_override = tex;
        ug_scene_app_write(&scr->scene, at, UG_P_COLOR, 4, white);
        ug_scene_app_write(&scr->scene, at, UG_P_UV0, 2, uv0);
        ug_scene_app_write(&scr->scene, at, UG_P_UV1, 2, uv1);
    }
}

void fmag_sync(FeMagazine *s, GvScreen *scr) {
    if (!s || !scr || !scr->loaded) return;
    const UgAssets *a = scr->assets;
    switch (s->page) {
    case FMAG_VIEW: sync_view(s, scr, a); break;
    case FMAG_SELECT:
    default: sync_select(s, scr, a, s->caption, sizeof s->caption); break;
    }
    ug_scene_relayout(&scr->scene);
}

void fmag_draw(FeMagazine *s, GvScreen *scr, UgCanvas *cv) {
    if (!s || !s->dvd || s->page != FMAG_VIEW || s->saved_texture || !scr || !scr->loaded || !cv) return;
    int image = find_guid(scr, 0x000e093fu);
    if (image >= 0 && !scr->scene.nodes[image].app_hidden) return;
    if (!select_caption(s, scr->assets, s->caption, sizeof s->caption)) return;
    select_body(s, scr->assets);
    ug_cv_fill(cv, (UgRect){-170, -200, 340, 400}, (UgColor){20, 23, 28, 245}, 2);
    ug_cv_outline(cv, (UgRect){-170, -200, 340, 400}, (UgColor){190, 210, 170, 255}, 2, 2);
    ug_text_draw(cv, s->caption, -150, -155, 0.8f, (UgColor){230, 240, 220, 255}, 0, 300 / 0.8f, 0, UG_GLYPHS_MOUSE);
    ug_text_draw(cv, s->body, -150, -85, 0.65f, (UgColor){230, 230, 230, 255}, 0, 300 / 0.65f, 0, UG_GLYPHS_MOUSE);
    ug_text_draw(cv, "Cover image unavailable", -150, 135, 0.6f, (UgColor){190, 190, 190, 255}, 0, 300 / 0.6f, 0, UG_GLYPHS_MOUSE);
}

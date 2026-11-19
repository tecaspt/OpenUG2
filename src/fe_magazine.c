/* fe_magazine.c -- see fe_magazine.h. Binding follows fe_sms.c/fe_status.c: a node is addressed by its
 * name hash, unearned browse-strip slots are hidden rather than shown with the authored placeholder,
 * the reader photo slot's texture is overridden with the car render, and the identity set comes from
 * fe_binding.h. Node identities are in docs/parity/CAREER-STATUS.md and the census
 * (tools/fng_response_dump.c): SELECT's "mag name"/"mag body" caption nodes (0x9e302291 / 0x3554deb1),
 * the three-slot browse strip (three GROUP containers named 0x371f1c93 under the content group
 * 0x000dd2ff), and VIEW's photo image by GUID 0x000e093f (the U2_magazine_texture.tga frame around
 * the runtime photo; its name_hash 0xd1cc9c37 is reused elsewhere in FrontB, so only the GUID is
 * unique). */
#include "fe_magazine.h"
#include "career.h"
#include "fe_binding.h"
#include "fe_screen.h"
#include "gui_view.h"

#include <stdio.h>
#include <string.h>

/* ---- pure state machine ---- */

/* Rebuilds s->won[] (career order) and s->nwon from the borrowed state's mag_mask. */
static void rebuild(FeMagazine *s) {
    s->nwon = 0;
    if (!s->cs) return;
    for (int i = 0; i < CR_MAG_COVERS; i++)
        if (cr_mag_won(s->cs, i)) s->won[s->nwon++] = i;
}

void fmag_open(FeMagazine *s, const CareerState *cs, const CareerData *cd, int photo) {
    if (!s) return;
    memset(s, 0, sizeof *s);
    s->cs = cs; s->cd = cd; s->photo = photo;
    s->page = FMAG_SELECT;
    rebuild(s);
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
            pos = (pos + d + total) % total;             /* wrap the whole list */
            s->first = pos < s->first ? 0 : (pos >= s->first + win ? pos - win + 1 : s->first);
            if (pos < s->first) s->first = pos;          /* keep the selection visible */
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

/* [inferred] The select caption labels the browsed cover "Magazine N" (N = its position in the earned
 * list). Retail authored this line with no label hash and a "mag name" placeholder, so there is no
 * retail string for an individual cover; the count of career world wins behind each cover is the only
 * per-cover fact the award table carries, and it is not a name. Kept ASCII, copied into a caller
 * buffer so the pointer the scene keeps stays valid after this function returns. */
static int select_caption(const FeMagazine *s, char *out, size_t cap);

static void sync_select(FeMagazine *s, GvScreen *scr, const UgAssets *a,
                        char *capbuf, size_t capcap) {
    (void)a;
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
    int filled = select_caption(s, capbuf, capcap);
    const char *txt = filled ? capbuf : empty;
    int at = find_node(scr, 0x9e302291u);
    if (at >= 0) { scr->scene.nodes[at].text_override = txt; scr->scene.nodes[at].app_hidden = 0; }
    at = find_node(scr, 0x3554deb1u);          /* "mag body": no retail per-cover body -> hide it */
    if (at >= 0) { scr->scene.nodes[at].text_override = empty; scr->scene.nodes[at].app_hidden = 1; }
    /* Task AS review: the retail template ships two "(Untextured Simple Image)" quads -- authored
     * plain white rectangles, not textures -- that retail masks with content. Nothing in the
     * discovered state fills them, so they show as solid white plates on screen: the right-hand
     * plate under the carousel (0xd29141b4, child of the content group 0x8d7e0c53) and the
     * centre cover-slot plate (0xb04669e3). Both are hidden rather than faked with content.
     * The "Option title" placeholder text (0x5e7b09c9) is given the same caption as the name line
     * (there is no other per-cover fact) so no template literal reaches the screen. */
    at = find_node(scr, 0xd29141b4u);
    if (at >= 0) scr->scene.nodes[at].app_hidden = 1;
    at = find_node(scr, 0xb04669e3u);
    if (at >= 0) scr->scene.nodes[at].app_hidden = 1;
    at = find_node(scr, 0x5e7b09c9u);
    if (at >= 0) {
        if (filled) { scr->scene.nodes[at].text_override = capbuf; scr->scene.nodes[at].app_hidden = 0; }
        else { scr->scene.nodes[at].text_override = empty; scr->scene.nodes[at].app_hidden = 1; }
    }
}

/* Writes "Magazine N" for the selected cover into `out`; returns 0 (and leaves `out` alone) when the
 * earned list is empty. */
static int select_caption(const FeMagazine *s, char *out, size_t cap) {
    if (!s || s->nwon == 0) return 0;
    int pos = s->first + s->sel; if (pos < 0) pos = 0; if (pos >= s->nwon) pos = s->nwon - 1;
    snprintf(out, cap, "Magazine %d", pos + 1);
    return 1;
}

static void sync_view(FeMagazine *s, GvScreen *scr) {
    /* The photo slot is the reader frame's full-height strip, addressed by GUID 0x000e093f (its
     * authored name_hash 0xd1cc9c37 is reused across FrontB, so name matching would be ambiguous). */
    /* Task AS review item 4: the reviewer's "big white-outlined hand/claw glyph + plus sprite" is the
     * content of the U2_magazine_texture alias itself (confirmed by pixel forensics: the glyph's screen
     * box is the centre image's authored rect). The shipped bundles carry no magazine-cover artwork, so
     * every node that draws that alias draws a placeholder. With no real cover to show they are all
     * hidden - retail masks them behind the rendered cover page, and the discovered state has no such
     * render (the photo slot plumbing is logged as future work). Each slot is addressed by its name
     * hash -- unique inside this package (the census's 0xd1cc9c37 collision concerns other
     * packages): centre image 0xd1cc9c37 (GUID 0x000e093f), top/bottom strips 0xf894e63b / 0xf894e61a,
     * left/right covers 0x1641f9e1 / 0xf894e302. The BACK button and the caption line are kept. */
    static const uint32_t cover[] = { 0xd1cc9c37u, 0xf894e63bu, 0xf894e61au, 0xf894e302u, 0x1641f9e1u };
    for (unsigned k = 0; k < sizeof cover / sizeof cover[0]; k++) {
        int at = find_node(scr, cover[k]);
        if (at >= 0) scr->scene.nodes[at].app_hidden = 1;
    }
    if (s->photo) {
        /* A future car-render photo source would re-show the centre slot with its texture overridden;
         * no such source exists in the discovered state (s->photo is 0 for the whole career build). */
        int at = find_guid(scr, 0x000e093fu);
        if (at >= 0) { scr->scene.nodes[at].tex_override = s->photo; scr->scene.nodes[at].app_hidden = 0; }
    }
}

void fmag_sync(FeMagazine *s, GvScreen *scr) {
    if (!s || !scr || !scr->loaded) return;
    const UgAssets *a = scr->assets;
    switch (s->page) {
    case FMAG_VIEW: sync_view(s, scr); break;
    case FMAG_SELECT:
    default: sync_select(s, scr, a, s->caption, sizeof s->caption); break;
    }
    ug_scene_relayout(&scr->scene);
}

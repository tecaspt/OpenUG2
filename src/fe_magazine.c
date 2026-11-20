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
#include "ugui/ugui_assets.h"
#include "ugui/ugui_bundle.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- retail cover art ---- */
/* [data] FRONTEND/MAGAZINES_STREAMING_LOW.bin and _HIGH.bin are texture packs (chunk 0xB3300000, the
 * slot variant: 512x512 DXT, keys only, no names) holding the cover layers of every publication:
 * flat backdrops, cut-out model photos and one text overlay per cover (masthead, headlines, barcode)
 * occupying the top-left 336x432 texels with alpha around it. Each publication has two overlay variants
 * (consecutive keys); the first is used. The keys below were identified by looking at the decoded
 * overlays, one per career cover in cr_cover_magazine() order. [inferred] The pack carries no record of
 * which backdrop and model photo retail composes behind an overlay, so the cover face is the real overlay
 * on a flat backdrop chosen only for legibility (dark behind light artwork, light behind dark). */
#define COVER_W 336
#define COVER_H 432
static const struct { uint32_t key; int high; } mag_art[CR_MAG_COVERS] = {
    { 0x83e6b400u, 0 },  /* 0  Turbo */
    { 0x0f89aa5eu, 1 },  /* 1  Sports Compact Car */
    { 0xf257fd7bu, 0 },  /* 2  Street Car Magazine */
    { 0x03506e0eu, 1 },  /* 3  Car Audio and Electronics */
    { 0x653de105u, 1 },  /* 4  GTI Magazine */
    { 0x09fe5e81u, 0 },  /* 5  Hot 4's */
    { 0x53f231e5u, 1 },  /* 6  Elaborare */
    { 0x1e20aec6u, 0 },  /* 7  Maxi Tuning */
    { 0x4425e288u, 1 },  /* 8  Spoiler */
    { 0x2b84b8b3u, 0 },  /* 9  AutoMaxx Magazine */
    { 0x3656b337u, 1 },  /* 10 Stuff Magazine */
    { 0x95ce609bu, 0 },  /* 11 Chrom & Flammen */
    { 0x311fc842u, 1 },  /* 12 Import Tuner */
    { 0x3c5266fbu, 0 },  /* 13 Street Car Magazine (Norway) */
    { 0x33ae9209u, 1 },  /* 14 GTI Magazine (Finland) */
    { 0x2a55d4a7u, 0 },  /* 15 Auto Motor */
    { 0xf5ddcc83u, 1 },  /* 16 Swiss Tuner Magazine */
    { 0x3242ff0bu, 1 },  /* 17 Super Street */
    { 0xa4481922u, 0 },  /* 18 Power Magazine */
    { 0x81a2088cu, 1 },  /* 19 Street Tuner */
};

typedef struct { UgTexLib lib; int failed; } PackLoad;
static int pack_chunk(void *user, const UgChunkRef *chunk) {
    PackLoad *l = user;
    char err[160];
    if (chunk->id != 0xb3300000u) return 0;
    if (!ug_texpack_parse(&l->lib, chunk, err, sizeof err)) l->failed = 1;
    return 1;
}

/* Decodes the overlay for `cover` from its pack and returns a new library texture (index + 1) holding
 * the flat-backdrop composite, COVER_W x COVER_H, or 0 when the pack or the key is unavailable. The
 * texture is appended to the shared library (the same pattern as fe_track.c's map textures), so the GL
 * backend uploads it like any other and ug_texlib_free releases it with the assets. */
static int build_cover_texture(UgAssets *a, int cover) {
    char path[768], err[160];
    UgBuf buf = {0};
    int ok = 0;
    static const char *const ext[] = { "bin", "BIN" };
    for (int e = 0; e < 2 && !ok; e++) {
        snprintf(path, sizeof path, "%s/FRONTEND/MAGAZINES_STREAMING_%s.%s", a->dir,
                 mag_art[cover].high ? "HIGH" : "LOW", ext[e]);
        ok = ug_bundle_read(path, &buf, err, sizeof err);
    }
    if (!ok) return 0;
    PackLoad load = {0};
    ug_texlib_init(&load.lib);
    int tex = 0;
    if (ug_chunks_walk(buf.data, buf.len, pack_chunk, &load, err, sizeof err) && !load.failed) {
        ug_texlib_index(&load.lib);
        int at = ug_texlib_find(&load.lib, mag_art[cover].key);
        const uint8_t *px = at >= 0 ? ug_texlib_pixels(&load.lib, at) : NULL;
        const UgTexture *src = at >= 0 ? &load.lib.t[at] : NULL;
        if (px && src->w >= COVER_W && src->h >= COVER_H) {
            uint8_t *out = malloc((size_t)COVER_W * COVER_H * 4);
            if (out) {
                long lum = 0, n = 0;                      /* mean luminance of the opaque artwork */
                for (int y = 0; y < COVER_H; y++)
                    for (int x = 0; x < COVER_W; x++) {
                        const uint8_t *p = px + ((size_t)y * (size_t)src->w + (size_t)x) * 4;
                        if (p[3] > 128) { lum += (p[0] * 3 + p[1] * 6 + p[2]) / 10; n++; }
                    }
                int bg = (n && lum / n > 128) ? 28 : 236;  /* dark backdrop behind light art, light behind dark */
                for (int y = 0; y < COVER_H; y++)
                    for (int x = 0; x < COVER_W; x++) {
                        const uint8_t *p = px + ((size_t)y * (size_t)src->w + (size_t)x) * 4;
                        uint8_t *q = out + ((size_t)y * COVER_W + (size_t)x) * 4;
                        for (int c = 0; c < 3; c++) q[c] = (uint8_t)((p[c] * p[3] + bg * (255 - p[3]) + 127) / 255);
                        q[3] = 255;
                    }
                UgTexture *grown = realloc(a->tex.t, (size_t)(a->tex.n + 1) * sizeof *grown);
                if (grown) {
                    a->tex.t = grown;
                    a->tex.cap = a->tex.n + 1;
                    UgTexture *t = &a->tex.t[a->tex.n];
                    memset(t, 0, sizeof *t);
                    t->key = 0x4d414700u + (uint32_t)cover;    /* synthetic, "MAG" + cover index */
                    snprintf(t->name, sizeof t->name, "MAGCOVER%d", cover);
                    snprintf(t->source, sizeof t->source, "%.639s", path);
                    t->w = COVER_W; t->h = COVER_H; t->fmt = UG_PF_BGRA8; t->levels = 1;
                    t->rgba = out;
                    a->tex.n++;
                    ug_texlib_index(&a->tex);
                    tex = a->tex.n;
                } else free(out);
            }
        }
    }
    ug_texlib_free(&load.lib);
    ug_buf_free(&buf);
    return tex;
}

/* Library index + 1 of the cover face for magazine `cover` (0..19), built on first use; 0 = no art.
 * A cached index is trusted only while the library still holds the synthetic key at that slot (the
 * assets may have been reopened). */
static int cover_texture(const UgAssets *ca, int cover) {
    static int cache[CR_MAG_COVERS];
    UgAssets *a = (UgAssets *)ca;      /* the library is shared and mutable; see build_cover_texture */
    if (!a || cover < 0 || cover >= CR_MAG_COVERS) return 0;
    int c = cache[cover];
    if (c > 0 && c <= a->tex.n && a->tex.t[c - 1].key == 0x4d414700u + (uint32_t)cover) return c;
    if (c < 0 && a->tex.n >= -c) return 0;          /* a failed build is not retried while the library is the same size */
    c = build_cover_texture(a, cover);
    cache[cover] = c ? c : -a->tex.n;
    return c;
}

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
    /* The centre plate (118x59, authored as a plain white quad) becomes the thumbnail of the selected
     * cover: its masthead band (the top 168 of the 432 texel rows, a 2:1 crop) from the cover face. */
    at = find_node(scr, 0xb04669e3u);
    if (at >= 0) {
        int pos = s->first + s->sel;
        if (pos >= s->nwon) pos = s->nwon - 1;
        int tex = (s->nwon > 0 && pos >= 0) ? cover_texture(a, s->won[pos]) : 0;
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

/* Writes "Magazine N" for the selected cover into `out`; returns 0 (and leaves `out` alone) when the
 * earned list is empty. */
static int select_caption(const FeMagazine *s, char *out, size_t cap) {
    if (!s || s->nwon == 0) return 0;
    int pos = s->first + s->sel; if (pos < 0) pos = 0; if (pos >= s->nwon) pos = s->nwon - 1;
    snprintf(out, cap, "Magazine %d", pos + 1);
    return 1;
}

static void sync_view(FeMagazine *s, GvScreen *scr, const UgAssets *a) {
    /* The reader draws five images of the U2_magazine_texture alias: the centre cover (GUID 0x000e093f,
     * 344x428, name hash 0xd1cc9c37 which other FrontB packages reuse) and four frame strips (top/bottom
     * 0xf894e63b / 0xf894e61a, left/right 0xf894e302 / 0x1641f9e1). The alias is a placeholder (a glyph),
     * so the strips are always hidden. The centre image shows the earned cover's face (the retail overlay
     * artwork, see the note at the top); with no art for that cover it shows the car render when the host
     * supplied one, else nothing. */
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
    int tex = cover >= 0 ? cover_texture(a, cover) : 0;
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

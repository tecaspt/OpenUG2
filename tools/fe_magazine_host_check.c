/* fe_magazine_host_check -- headless proof that fe_magazine.c binds and syncs both pages (SELECT and
 * VIEW) against the retail FrontB.lzc packages. Loads the career table + FE asset set, plants enough
 * wins to earn a couple of magazine covers, and asserts that:
 *   - SELECT binds + has the three cover-slot images (0x371f1c93 under 0x000dd2ff), the mag-name
 *     caption (0x9e302291), and the mag-body node (0x3554deb1);
 *   - after sync the caption reads the selected award title;
 *   - VIEW binds and, given a photo index, overrides the texture on the photo node (0x000e093f);
 *   - navigation: SELECT Accept -> VIEW, VIEW Accept/Back -> SELECT, SELECT Back -> leave.
 * Usage: fe_magazine_host_check DATAROOT. Exit 0 ok, 1 failure, 77 SKIP (data missing). */
#include "fe_magazine.h"
#include "fe_cover_art.h"
#include "fe_cover_fallback.h"
#include "career.h"
#include "career_data.h"
#include "fe_screen.h"
#include "gui_view.h"
#include "ugui/ugui_assets.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* Seed persisted earned awards; earning opportunities and claiming awards are tested by career-test. */
static void seed(CareerState *s, const CareerData *cd) {
    cr_new_stage0(s, cd, 0);
    s->stage = 2;
    s->mag_mask = 3;
}

static int find_node(const GvScreen *scr, uint32_t h) {
    for (int i = 0; i < scr->scene.n; i++) if (scr->scene.nodes[i].obj->name_hash == h) return i;
    return -1;
}
static int find_guid(const GvScreen *scr, uint32_t g) {
    for (int i = 0; i < scr->scene.n; i++) if (scr->scene.nodes[i].obj->guid == g) return i;
    return -1;
}
static int count_covers(const GvScreen *scr) {
    int n = 0;
    for (int i = 0; i < scr->scene.n; i++) {
        const UgFngObject *o = scr->scene.nodes[i].obj;
        /* The three cover-slot images are GROUP containers (type 5), not raw IMAGEs: the retail
         * package nests an IMAGE under each group so its visibility can animate independently. */
        if (o->name_hash == 0x371f1c93u && o->parent_guid == 0x000dd2ffu && o->type == UG_OBJ_GROUP) n++;
    }
    return n;
}

/* Number of cover-face texels differing from the texture's top-left backdrop texel (the artwork). */
static int art_pixels(UgAssets *a, int tex) {
    if (tex < 1 || tex > a->tex.n) return -1;
    const uint8_t *px = ug_texlib_pixels(&a->tex, tex - 1);
    if (!px) return -1;
    const UgTexture *t = &a->tex.t[tex - 1];
    int n = 0;
    for (int i = 0; i < t->w * t->h; i++)
        if (abs(px[i * 4] - px[0]) + abs(px[i * 4 + 1] - px[1]) + abs(px[i * 4 + 2] - px[2]) > 40) n++;
    return n;
}

/* Award titles and reconstructed cover identities changed in 1bc5e038 and 0c55556d. */
static uint32_t title_text_key(uint32_t key) {
    const char *suffix = "_TITLE";
    while (*suffix) key = key * 33u + (uint8_t)*suffix++;
    return key;
}
static int cover_source_matches(const UgAssets *a, int tex, uint32_t title) {
    char expected[80];
    snprintf(expected, sizeof expected, "host-cover-%08x", title);
    return tex > 0 && tex <= a->tex.n && !strcmp(a->tex.t[tex - 1].source, expected);
}

int main(int argc, char **argv) {
    if (argc != 2) { printf("usage: %s DATAROOT\n", argv[0]); return 2; }
    static CareerData cd;
    if (!cd_load(&cd, argv[1])) { printf("SKIP: career data (%s)\n", cd.error); return 77; }
    static UgAssets as; char msg[256];
    if (!ug_assets_open(&as, argv[1], NULL, msg, sizeof msg)) { printf("SKIP: assets (%s)\n", msg); return 77; }
    static CareerState cs; seed(&cs, &cd);
    if (cr_mag_count(&cs) < 2) { printf("FAIL: seed did not earn two covers (mag_count=%d)\n", cr_mag_count(&cs)); return 1; }

    FeMagazine s; fmag_open(&s, &cs, &cd, 3 /* fake photo index */);
    CHECK(fmag_page(&s) == FMAG_SELECT, "not on SELECT after open");
    CHECK(s.nwon >= 2, "nwon=%d after open with 2 covers earned", s.nwon);

    GvScreen scr;
    CHECK(fmag_bind(&s, &scr, &as), "SELECT bind: %s", scr.status);
    if (scr.loaded) {
        CHECK(count_covers(&scr) == FMAG_WINDOW, "SELECT: expected %d cover slots, got %d", FMAG_WINDOW, count_covers(&scr));
        CHECK(find_node(&scr, 0x9e302291u) >= 0, "SELECT: mag-name node missing");
        CHECK(find_node(&scr, 0x3554deb1u) >= 0, "SELECT: mag-body node missing");
        fmag_sync(&s, &scr);
        int name_at = find_node(&scr, 0x9e302291u);
        const char *cap = name_at >= 0 ? scr.scene.nodes[name_at].text_override : NULL;
        const char *expected_title = gv_text(&as, title_text_key(cd.magazine[s.won[0]].title_key), "");
        CHECK(expected_title[0] && cap && !strcmp(cap, expected_title), "SELECT: caption is \"%s\"", cap ? cap : "(null)");
        printf("SELECT caption = \"%s\" nwon=%d\n", cap ? cap : "(null)", s.nwon);
        /* Task AS review item 3: the two authored "(Untextured Simple Image)" white plates must be
         * hidden and the "Option title" placeholder must never reach the screen. */
        int plate = find_node(&scr, 0xd29141b4u);
        CHECK(plate >= 0 && scr.scene.nodes[plate].app_hidden == 1,
              "SELECT: right white plate 0xd29141b4 not hidden (at=%d)", plate);
        /* the centre plate is the selected cover's thumbnail: shown, bound to the cover-face texture */
        plate = find_node(&scr, 0xb04669e3u);
        CHECK(plate >= 0 && scr.scene.nodes[plate].app_hidden == 0 && scr.scene.nodes[plate].tex_override > 0,
              "SELECT: centre plate 0xb04669e3 shows no cover thumbnail (at=%d)", plate);
        if (plate >= 0 && scr.scene.nodes[plate].tex_override > 0)
            CHECK(art_pixels(&as, scr.scene.nodes[plate].tex_override) > 2000,
                  "SELECT: thumbnail texture carries no artwork");
        int opt = find_node(&scr, 0x5e7b09c9u);
        CHECK(opt >= 0, "SELECT: Option-title node missing");
        if (opt >= 0) {
            const char *t = scr.scene.nodes[opt].text_override;
            CHECK(scr.scene.nodes[opt].app_hidden == 0 && t && expected_title[0] && !strcmp(t, expected_title),
                  "SELECT: Option title shows \"%s\" (hidden=%d)", t ? t : "(null)", scr.scene.nodes[opt].app_hidden);
            printf("SELECT option title = \"%s\"\n", t ? t : "(null)");
        }
        gv_screen_free(&scr);
    } else { fails++; printf("SELECT: bind failed (%s)\n", scr.status); }

    /* SELECT -> VIEW via Accept. */
    FmagEvent ev = fmag_input(&s, FES_IN_ACCEPT);
    CHECK(ev == FMAG_EV_NONE && fmag_page(&s) == FMAG_VIEW, "Accept did not open VIEW (ev=%d page=%d)", ev, fmag_page(&s));
    CHECK(fmag_bind(&s, &scr, &as), "VIEW bind: %s", scr.status);
    if (scr.loaded) {
        int photo = find_guid(&scr, 0x000e093fu);
        CHECK(photo >= 0, "VIEW: photo node 0x000e093f missing");
        CHECK(find_node(&scr, 0xb8a7c6d0u) >= 0, "VIEW: BACK button missing");
        fmag_sync(&s, &scr);
        CHECK(scr.scene.nodes[find_node(&scr, 0x1c7fcf8bu)].app_hidden == 1, "VIEW: empty retail BACK frame still shown");
        /* The four frame strips stay hidden (their alias is a placeholder glyph); the centre image shows
         * the earned cover's face (retail overlay artwork on a flat backdrop). */
        static const uint32_t strip[] = { 0xf894e63bu, 0xf894e61au, 0xf894e302u, 0x1641f9e1u };
        for (unsigned k = 0; k < sizeof strip / sizeof strip[0]; k++) {
            int at = find_node(&scr, strip[k]);
            CHECK(at >= 0 && scr.scene.nodes[at].app_hidden == 1, "VIEW: strip %08x not hidden", strip[k]);
        }
        CHECK(photo >= 0 && scr.scene.nodes[photo].app_hidden == 0, "VIEW: centre cover hidden");
        if (photo >= 0) {
            int tex = scr.scene.nodes[photo].tex_override;
            CHECK(cover_source_matches(&as, tex, cd.magazine[s.won[0]].title_key),
                  "VIEW: centre cover is not the cover face of cover %d (tex=%d)", s.won[0], tex);
            int art = art_pixels(&as, tex);
            CHECK(art > 5000, "VIEW: cover face carries only %d artwork texels", art);
            printf("VIEW cover %d texture %d artwork texels=%d\n", s.won[0], tex, art);
        }
                gv_screen_free(&scr);
    } else { fails++; printf("VIEW: bind failed (%s)\n", scr.status); }

    /* VIEW -> SELECT via Back, then SELECT Back -> FMAG_EV_BACK (leave). */
    ev = fmag_input(&s, FES_IN_BACK);
    CHECK(ev == FMAG_EV_NONE && fmag_page(&s) == FMAG_SELECT, "Back from VIEW did not return to SELECT");
    ev = fmag_input(&s, FES_IN_BACK);
    CHECK(ev == FMAG_EV_BACK, "Back on SELECT did not request leave (ev=%d)", ev);

    /* DVD mode uses the earned bits and retail award title/body keys, not magazine indices. */
    {
        CareerState dvd = cs;
        dvd.dvd_mask = (1u << 0) | (1u << 4) | (1u << 9);
        FeMagazine d; fmag_open_dvds(&d, &dvd, &cd);
        CHECK(d.nwon == 3 && d.won[0] == 0 && d.won[1] == 4 && d.won[2] == 9,
              "DVD earned indices are wrong");
        CHECK(cd.dvd_title_key[0] != 0, "DVD award title key missing");
        GvScreen ds;
        CHECK(fmag_bind(&d, &ds, &as), "DVD SELECT bind: %s", ds.status);
        if (ds.loaded) {
            fmag_sync(&d, &ds);
            int name = find_node(&ds, 0x9e302291u), body = find_node(&ds, 0x3554deb1u);
            CHECK(name >= 0 && ds.scene.nodes[name].text_override && ds.scene.nodes[name].text_override[0], "DVD title missing");
            CHECK(body >= 0 && ds.scene.nodes[body].text_override && ds.scene.nodes[body].text_override[0], "DVD description missing");
            gv_screen_free(&ds);
        }
        fmag_input(&d, FES_IN_RIGHT);
        fmag_input(&d, FES_IN_ACCEPT);
        CHECK(fmag_shown(&d) == 4, "DVD selected wrong cover");
        CHECK(fmag_bind(&d, &ds, &as), "DVD VIEW bind: %s", ds.status);
        if (ds.loaded) { fmag_sync(&d, &ds); gv_screen_free(&ds); }
        CHECK(fmag_input(&d, FES_IN_BACK) == FMAG_EV_NONE && d.page == FMAG_SELECT, "DVD reader Back");
        CHECK(fmag_input(&d, FES_IN_BACK) == FMAG_EV_BACK, "DVD selector Back");
        dvd.dvd_mask = 0; fmag_open_dvds(&d, &dvd, &cd);
        CHECK(d.nwon == 0 && fmag_input(&d, FES_IN_ACCEPT) == FMAG_EV_NONE && d.page == FMAG_SELECT, "empty DVD selection");
    }

    /* Every one of the 20 covers must resolve to retail artwork (a wrong key would leave a blank face). */
    {
        static CareerState all; memcpy(&all, &cs, sizeof all);
        all.mag_mask = (1u << CR_MAG_COVERS) - 1;
        FeMagazine v; fmag_open(&v, &all, &cd, 0);
        v.page = FMAG_VIEW;
        GvScreen vs;
        if (fmag_bind(&v, &vs, &as)) {
            int g = find_guid(&vs, 0x000e093fu);
            for (int c = 0; c < CR_MAG_COVERS && g >= 0; c++) {
                v.first = c; v.sel = 0;
                fmag_sync(&v, &vs);
                int tex = vs.scene.nodes[g].tex_override;
                int art = art_pixels(&as, tex);
                if (!cover_source_matches(&as, tex, cd.magazine[c].title_key)) {
                    uint32_t state = fe_cover_fallback_seed(cd.magazine[c].title_key);
                    FeCoverArtSelection selection = {0};
                    int selected = fe_cover_art_select(&as, cd.magazine[c].title_key, &state, &selection);
                    printf("cover %d setup=%d complete=%d layers=%d,%d,%d,%d keys=%08x,%08x,%08x,%08x\n",
                           c, selected, fe_cover_art_complete(&selection), selection.layers[0], selection.layers[1],
                           selection.layers[2], selection.layers[3], selection.choices[0], selection.choices[1],
                           selection.choices[2], selection.choices[3]);
                }
                CHECK(cover_source_matches(&as, tex, cd.magazine[c].title_key) && art > 5000,
                      "cover %d: tex=%d artwork texels=%d hidden=%d expected title=%08x source=%s",
                      c, tex, art, vs.scene.nodes[g].app_hidden, cd.magazine[c].title_key,
                      tex > 0 && tex <= as.tex.n ? as.tex.t[tex-1].source : "(none)");
            }
            gv_screen_free(&vs);
        } else { fails++; printf("ALL: VIEW bind failed (%s)\n", vs.status); }
    }

    ug_assets_close(&as);
    printf("fe_magazine_host_check: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}

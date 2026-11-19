/* fe_magazine_host_check -- headless proof that fe_magazine.c binds and syncs both pages (SELECT and
 * VIEW) against the retail FrontB.lzc packages. Loads the career table + FE asset set, plants enough
 * wins to earn a couple of magazine covers, and asserts that:
 *   - SELECT binds + has the three cover-slot images (0x371f1c93 under 0x000dd2ff), the mag-name
 *     caption (0x9e302291), and the mag-body node (0x3554deb1);
 *   - after sync the caption reads "Magazine N" for the selected cover;
 *   - VIEW binds and, given a photo index, overrides the texture on the photo node (0x000e093f);
 *   - navigation: SELECT Accept -> VIEW, VIEW Accept/Back -> SELECT, SELECT Back -> leave.
 * Usage: fe_magazine_host_check DATAROOT. Exit 0 ok, 1 failure, 77 SKIP (data missing). */
#include "fe_magazine.h"
#include "career.h"
#include "career_data.h"
#include "fe_screen.h"
#include "gui_view.h"
#include "ugui/ugui_assets.h"
#include <stdio.h>
#include <string.h>

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* Plants the minimum number of career world wins that earns at least two magazine covers (award table
 * 0x34A16: cover 0 = 4 world wins in stage 2; the plant_stage helper in career_test.c shows races are
 * laid out CV_PER_STAGE-per-stage, so winning 8 races covers (2,4) and (2,8)). */
static void seed(CareerState *s, const CareerData *cd) {
    cr_new_stage0(s, cd, 0);
    s->stage = 2;
    /* The win getters count CR_REC_WON records whose hash resolves to a race in the queried stage, so
     * we need real race hashes. Walk cd->race[] and win the first N stage-2 world races. */
    int n = 0;
    for (int i = 0; i < cd->nrace && n < 8; i++) {
        const CdRace *r = &cd->race[i];
        if (r->stage != 2 || r->category != CD_CAT_WORLD) continue;
        s->rec[s->nrec].hash = r->name_hash;
        s->rec[s->nrec].best_place = 1;
        s->rec[s->nrec].flags = CR_REC_WON;
        s->nrec++;
        n++;
    }
    s->won = n; s->entered = n;
    cr_covers_sync(s, cd);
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
        CHECK(cap && strstr(cap, "Magazine "), "SELECT: caption is \"%s\"", cap ? cap : "(null)");
        printf("SELECT caption = \"%s\" nwon=%d\n", cap ? cap : "(null)", s.nwon);
        /* Task AS review item 3: the two authored "(Untextured Simple Image)" white plates must be
         * hidden and the "Option title" placeholder must never reach the screen. */
        int plate = find_node(&scr, 0xd29141b4u);
        CHECK(plate >= 0 && scr.scene.nodes[plate].app_hidden == 1,
              "SELECT: right white plate 0xd29141b4 not hidden (at=%d)", plate);
        plate = find_node(&scr, 0xb04669e3u);
        CHECK(plate >= 0 && scr.scene.nodes[plate].app_hidden == 1,
              "SELECT: centre white plate 0xb04669e3 not hidden (at=%d)", plate);
        int opt = find_node(&scr, 0x5e7b09c9u);
        CHECK(opt >= 0, "SELECT: Option-title node missing");
        if (opt >= 0) {
            const char *t = scr.scene.nodes[opt].text_override;
            CHECK(scr.scene.nodes[opt].app_hidden == 0 && t && strstr(t, "Magazine "),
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
        /* Task AS review item 4: with no cover render every U2_magazine_texture node (the placeholder
         * claw glyph, five of them) must be hidden; the centre slot only reappears when a real photo
         * index exists (no such source today - the career build passes 0, see main.c). */
        static const uint32_t cover[] = { 0xd1cc9c37u, 0xf894e63bu, 0xf894e61au, 0xf894e302u, 0x1641f9e1u };
        for (unsigned k = 0; k < sizeof cover / sizeof cover[0]; k++) {
            int at = find_node(&scr, cover[k]);
            int want_hide = !(s.photo && at == photo);
            CHECK(at >= 0 && scr.scene.nodes[at].app_hidden == want_hide,
                  "VIEW: cover node %08x hidden=%d, expected %d (photo=%d)", cover[k],
                  at >= 0 ? scr.scene.nodes[at].app_hidden : -1, want_hide, s.photo);
        }
        if (photo >= 0 && s.photo) {
            CHECK(scr.scene.nodes[photo].tex_override == s.photo, "VIEW: photo tex_override = %d, expected %d",
                  scr.scene.nodes[photo].tex_override, s.photo);
            CHECK(scr.scene.nodes[photo].app_hidden == 0, "VIEW: photo node hidden while a render exists");
        }
        printf("VIEW cover nodes hidden for photo=%d\n", s.photo);
        gv_screen_free(&scr);
    } else { fails++; printf("VIEW: bind failed (%s)\n", scr.status); }

    /* VIEW -> SELECT via Back, then SELECT Back -> FMAG_EV_BACK (leave). */
    ev = fmag_input(&s, FES_IN_BACK);
    CHECK(ev == FMAG_EV_NONE && fmag_page(&s) == FMAG_SELECT, "Back from VIEW did not return to SELECT");
    ev = fmag_input(&s, FES_IN_BACK);
    CHECK(ev == FMAG_EV_BACK, "Back on SELECT did not request leave (ev=%d)", ev);

    ug_assets_close(&as);
    printf("fe_magazine_host_check: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}

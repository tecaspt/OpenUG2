/* fe_status_host_check -- headless proof that fe_status.c binds and syncs every Status page against
 * the retail packages, using the real FE asset loader (ug_assets_open) and career table (cd_load).
 * For each page: fstat_open/fstat_input to reach the page, fstat_bind (loads the package + verifies
 * the identity set), fstat_sync (writes the value nodes). Asserts the screen loaded, that the value
 * nodes named in the host actually exist in the scene, and prints the strings written so the parity
 * doc can be checked by eye. No drawing, no GL. Usage: fe_status_host_check DATAROOT. Exit 0 ok,
 * 1 failure, 77 data missing (SKIP). */
#include "fe_status.h"
#include "fe_screen.h"     /* FES_IN_ACCEPT / FES_IN_BACK */
#include "career.h"
#include "career_data.h"
#include "gui_view.h"
#include "ugui/ugui_assets.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* Counts scene nodes whose name hash is `h`. */
static int count_named(const GvScreen *s, uint32_t h) {
    int n = 0;
    for (int i = 0; i < s->scene.n; i++) if (s->scene.nodes[i].obj->name_hash == h) n++;
    return n;
}

/* The override string on the first node named `h`, or NULL. */
static const char *override_of(const GvScreen *s, uint32_t h) {
    for (int i = 0; i < s->scene.n; i++)
        if (s->scene.nodes[i].obj->name_hash == h) return s->scene.nodes[i].text_override;
    return NULL;
}

/* The first node whose name hash is `h`, or NULL. */
static UgNode *first_named(GvScreen *s, uint32_t h) {
    for (int i = 0; i < s->scene.n; i++)
        if (s->scene.nodes[i].obj->name_hash == h) return &s->scene.nodes[i];
    return NULL;
}

/* Builds a CareerState with plausible progress so the value nodes are non-trivial:
 *   - wins on real stage-3 world races (recorded as CR_REC_WON entries in rec[]), so cr_world_wins_stage
 *     and friends return non-zero numerators. Without this the region/career rows all read 0/x and a
 *     swapped numerator/denominator or wrong index->array-slot mapping would still pass.
 *   - paint/perf filled on the active car (drives cr_star_rating up).
 *   - covers synced via cr_covers_sync().
 * The state is at stage 3 with stage-3 wins planted, so both the Region page (which walks the region
 * index) and the Career page (which reads the current stage's requirements) show meaningful numbers. */
static void seed(CareerState *s, const CareerData *cd) {
    cr_new_stage0(s, cd, 0);
    s->stage = 3;
    int n = 0;
    for (int i = 0; i < cd->nrace && n < 3; i++) {
        const CdRace *r = &cd->race[i];
        if (r->stage != 3 || r->category != CD_CAT_WORLD) continue;
        s->rec[s->nrec].hash = r->name_hash;
        s->rec[s->nrec].best_place = 1;
        s->rec[s->nrec].flags = CR_REC_WON;
        s->nrec++;
        n++;
    }
    s->won = n; s->entered = n * 2;      /* 50% win percent */
    /* paint slots filled on the active car (drives the star count up) */
    for (int i = 0; i < CR_PAINT_SLOTS; i++) s->paint[s->active][i] = 0x1u;
    for (int c = 0; c < 3; c++) s->perf[s->active][c] = 0x7u;
    cr_covers_sync(s, cd);
}

int main(int argc, char **argv) {
    if (argc != 2) { printf("usage: %s DATAROOT\n", argv[0]); return 2; }
    static CareerData cd;
    if (!cd_load(&cd, argv[1])) { printf("SKIP: career data unavailable (%s)\n", cd.error); return 77; }
    static UgAssets as; char msg[256];
    if (!ug_assets_open(&as, argv[1], NULL, msg, sizeof msg)) { printf("SKIP: assets (%s)\n", msg); return 77; }
    static CareerState cs; seed(&cs, &cd);

    static const FstatPage pages[] = { FSTAT_MASTER, FSTAT_CAREER, FSTAT_REGION, FSTAT_DVD };
    static const char *names[] = { "MASTER", "CAREER", "REGION", "DVD" };
    /* Value-node name hashes the host is expected to find and fill on each sub page. */
    static const uint32_t career_vals[7] = { 0xa148528au,0xa148528bu,0xa148528cu,0xa148528du,0xa148528eu,0xa148528fu,0xa1485290u };
    static const uint32_t region_vals[5] = { 0x317ad6f2u,0x317ad6f3u,0x317ad6f4u,0x317ad6f5u,0x317ad6f6u };
    static const uint32_t dvd_title[4]   = { 0x2734fb0eu,0x2734fb0fu,0x2734fb11u,0x2734fb10u };

    for (unsigned p = 0; p < 4; p++) {
        FeStatus st;
        fstat_open(&st, &cs, &cd, "NIKE");
        /* Drive the state machine to the requested page the way the host would: from MASTER, Accept
         * opens the highlighted tab; set the tab first. */
        if (pages[p] != FSTAT_MASTER) {
            st.tab = pages[p] - FSTAT_CAREER;    /* 0 Career, 1 Region, 2 DVD */
            FstatEvent ev = fstat_input(&st, FES_IN_ACCEPT);
            CHECK(ev == FSTAT_EV_NONE, "%s: opening the tab returned an event", names[p]);
        }
        CHECK(fstat_page(&st) == pages[p], "%s: page is %d after navigation", names[p], fstat_page(&st));

        GvScreen scr;
        int bound = fstat_bind(&st, &scr, &as);
        CHECK(bound, "%s: bind failed (%s)", names[p], scr.status);
        if (!bound) continue;
        fstat_sync(&st, &scr);
        /* The demo seeds three wins against a stage-3 requirement the table may not carry (the host
         * seed leaves req_sponsor/req_url at 0), so plant the missing requirements on the loader's
         * stage rows here and resync: without this the sponsor/URL bars would legitimately compute
         * to 0 and the "no identical fills" probe below would compare three identical empties.
         * cd.stage[] is the loader's mutable table (career_data.c), and this process exits after
         * the checks, so the planted values never escape into a save. */
        if (pages[p] == FSTAT_CAREER) {
            for (int i = 0; i < cd.nstage; i++) {
                CdStage *stp = &cd.stage[i];
                if (stp->index != cs.stage) continue;
                if (!stp->req_sponsor) stp->req_sponsor = 2;
                if (!stp->req_url) stp->req_url = 1;
                if (!stp->req_total) stp->req_total = 5;
            }
            fstat_sync(&st, &scr);
        }

        CHECK(gv_screen_ready(&scr), "%s: a shown image has no texture (the page would draw nothing)", names[p]);
        if (pages[p] == FSTAT_CAREER) {
            for (int k = 0; k < 7; k++) {
                CHECK(count_named(&scr, career_vals[k]) == 1, "CAREER: value node %08x not found once", career_vals[k]);
                const char *v = override_of(&scr, career_vals[k]);
                CHECK(v && v[0], "CAREER: value node %08x left empty", career_vals[k]);
                if (v) printf("  CAREER value %08x = \"%s\"\n", career_vals[k], v);
            }
            /* Every one of the seven row bars must be exactly 140 * (value/max) wide, read back from
             * the same text the row prints ("a/b", "N%" or "N" over 10), and its knob must ride the
             * fill edge, raised to the BG plane. */
            static const uint32_t star_full[10] = {
                0x6ec2f0deu,0x6ec2f0dfu,0x6ec2f0e0u,0x6ec2f0e1u,0x6ec2f0e2u,
                0x6ec2f0e3u,0x6ec2f0e4u,0x6ec2f0e5u,0x6ec2f0e6u,0x6ec2f0e7u };
            float widths[7];
            for (int k = 0; k < 7; k++) {
                UgNode *sn = first_named(&scr, 0x4e4963ddu + (uint32_t)k);
                CHECK(sn != NULL, "CAREER: stretcher row %d missing", k);
                if (!sn) continue;
                widths[k] = sn->props.w[UG_P_SIZE];
                const char *v = override_of(&scr, career_vals[k]);
                int a2 = 0, b2 = 0; float f = 0;
                if (v && sscanf(v, "%d/%d", &a2, &b2) == 2) f = b2 > 0 ? (float)a2 / (float)b2 : 0;
                else if (v && strchr(v, '%')) f = (float)atoi(v) / 100.0f;
                else if (v) f = (float)atoi(v) / 10.0f;
                if (f > 1) f = 1;
                CHECK(widths[k] > f * 140.0f - 0.01f && widths[k] < f * 140.0f + 0.01f,
                      "CAREER: row %d (\"%s\") fill %g, expected %g", k, v ? v : "", (double)widths[k], (double)(f * 140.0f));
                UgNode *kn = first_named(&scr, 0xb830bb54u + (uint32_t)k);
                CHECK(kn != NULL, "CAREER: knob row %d missing", k);
                if (kn) {
                    CHECK(kn->props.w[UG_P_POS + 2] == 47.0f, "CAREER: row %d knob z=%g not raised", k,
                          (double)kn->props.w[UG_P_POS + 2]);
                    float edge = sn->props.w[UG_P_POS] + widths[k] / 2.0f;
                    CHECK(kn->props.w[UG_P_POS] > edge - 0.5f && kn->props.w[UG_P_POS] < edge + 1.5f,
                          "CAREER: row %d knob x %g off the fill edge %g", k, (double)kn->props.w[UG_P_POS], (double)edge);
                }
                printf("  CAREER bar %d \"%s\" fill=%.1f\n", k, v ? v : "", (double)widths[k]);
            }
            CHECK(widths[0] != widths[3] || widths[1] != widths[3], "CAREER: row fills identical - per-row binding broken");
            int lit = 0, rating = cr_star_rating(&cs, &cd);
            for (int i = 0; i < 10; i++) {
                UgNode *sn = first_named(&scr, star_full[i]);
                CHECK(sn != NULL, "CAREER: star node %08x missing", star_full[i]);
                if (!sn) continue;
                float a = sn->props.w[UG_P_COLOR + 3];
                CHECK(sn->app_hidden == 0, "CAREER: star %d app_hidden", i);
                if (i < rating) CHECK(a > 250.0f, "CAREER: star %d alpha %g, lit star invisible", i, (double)a);
                else CHECK(a < 1.0f, "CAREER: star %d alpha %g, unlit star still visible", i, (double)a);
                if (a > 250.0f) lit++;
            }
            CHECK(lit == rating, "CAREER: %d stars lit, rating reads %d", lit, rating);
            printf("  CAREER stars lit=%d rating=%d\n", lit, rating);
        } else if (pages[p] == FSTAT_REGION) {
            for (int k = 0; k < 5; k++) {
                CHECK(count_named(&scr, region_vals[k]) == 1, "REGION: value node %08x not found once", region_vals[k]);
                const char *v = override_of(&scr, region_vals[k]);
                CHECK(v && v[0], "REGION: value node %08x left empty", region_vals[k]);
                if (v) printf("  REGION value %08x = \"%s\"\n", region_vals[k], v);
            }
            UgNode *st = first_named(&scr, 0x7342982du);   /* the region completion stretcher */
            CHECK(st != NULL, "REGION: stretcher missing");
            if (st) {
                CHECK(st->props.w[UG_P_SIZE] >= 0.0f && st->props.w[UG_P_SIZE] <= 140.0f,
                      "REGION: fill width %g outside [0,140]", (double)st->props.w[UG_P_SIZE]);
                CHECK(st->props.w[UG_P_SIZE] != 16.0f, "REGION: fill still the authored 16-wide stub");
                UgNode *kn = first_named(&scr, 0x8dafa5e4u);
                CHECK(kn && kn->props.w[UG_P_POS + 2] == 20.0f,
                      "REGION: knob z not raised to the BG plane");
                printf("  REGION bar fill=%.1f\n", (double)st->props.w[UG_P_SIZE]);
            }
        } else if (pages[p] == FSTAT_DVD) {
            for (int k = 0; k < 4; k++) {
                CHECK(count_named(&scr, dvd_title[k]) == 1, "DVD: title node %08x not found once", dvd_title[k]);
                const char *v = override_of(&scr, dvd_title[k]);
                CHECK(v && v[0], "DVD: title node %08x left empty", dvd_title[k]);
                if (v) printf("  DVD panel %d = \"%s\"\n", k, v);
            }
        } else {
            /* Master: the chrome is authored; just prove the package bound and drew its handler. */
            CHECK(scr.handler >= 0 || scr.scene.n > 0, "MASTER: no scene built");
            printf("  MASTER scene nodes=%d\n", scr.scene.n);
        }
        printf("PAGE %s loaded nodes=%d\n", names[p], scr.scene.n);
        gv_screen_free(&scr);
    }

    /* Navigation: sub page Back returns to MASTER; MASTER Back leaves. */
    {
        FeStatus st; fstat_open(&st, &cs, &cd, "NIKE");
        st.tab = 2;
        fstat_input(&st, FES_IN_ACCEPT);                 /* -> DVD */
        CHECK(fstat_page(&st) == FSTAT_DVD, "nav: Accept did not open DVD");
        FstatEvent ev = fstat_input(&st, FES_IN_BACK);   /* DVD -> MASTER */
        CHECK(ev == FSTAT_EV_NONE && fstat_page(&st) == FSTAT_MASTER, "nav: Back did not return to MASTER");
        ev = fstat_input(&st, FES_IN_BACK);              /* MASTER -> leave */
        CHECK(ev == FSTAT_EV_BACK, "nav: Back on MASTER did not request leave");
    }

    /* Region navigation stays inside 1..nregion (the retail cd->stage[].index upper bound). If nregion
     * came out too high, RIGHT would wander into empty stage rows; if too low, RIGHT would refuse to
     * reach the last region. */
    {
        FeStatus st; fstat_open(&st, &cs, &cd, "NIKE");
        st.tab = 1;                                       /* Region tab */
        fstat_input(&st, FES_IN_ACCEPT);                  /* -> REGION page */
        CHECK(fstat_page(&st) == FSTAT_REGION, "region nav: Accept did not open REGION");
        CHECK(st.nregion >= 1 && st.nregion <= CD_MAX_STAGES,
              "region nav: nregion=%d outside [1,%d]", st.nregion, CD_MAX_STAGES);
        for (int k = 0; k < 3 * st.nregion; k++) {        /* wrap RIGHT a few full cycles */
            fstat_input(&st, FES_IN_RIGHT);
            CHECK(st.region >= 1 && st.region <= st.nregion,
                  "region nav: RIGHT put region=%d outside [1,%d]", st.region, st.nregion);
        }
        for (int k = 0; k < 3 * st.nregion; k++) {
            fstat_input(&st, FES_IN_LEFT);
            CHECK(st.region >= 1 && st.region <= st.nregion,
                  "region nav: LEFT put region=%d outside [1,%d]", st.region, st.nregion);
        }
    }

    /* String-table resolution: the K_* labels must come from the retail English.bin, not from the
     * in-code fallback literals (a wrong hash would print as the fallback and look fine). gv_text
     * returns the sentinel when a hash is missing from the table, so any K_* resolving to the
     * sentinel proves the strtab is not loaded, not just that the hash is wrong. */
    CHECK(as.have_strings, "string table not loaded (assets opened without language data)");
    static const uint32_t keys[] = {
        0x09d1ce77u, 0x4940a0e3u, 0xb1029122u, 0xd7123a0au,
        0x838feef5u, 0x04b28917u, 0x35ccc129u, 0x030353cdu,
        0x42e57a0du, 0xf0559d07u, 0x9ad5095fu
    };
    for (unsigned k = 0; k < sizeof keys / sizeof keys[0]; k++) {
        const char *got = gv_text(&as, keys[k], "<SENTINEL>");
        CHECK(got && strcmp(got, "<SENTINEL>") != 0,
              "string 0x%08x missing from English.bin (gv_text returned the sentinel)", keys[k]);
        if (got && strcmp(got, "<SENTINEL>") != 0) printf("  K_%08x = \"%s\"\n", keys[k], got);
    }

    ug_assets_close(&as);
    printf("fe_status_host_check: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}

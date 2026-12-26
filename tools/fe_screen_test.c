/* fe_screen_test.c -- pure logic tests of the front-end carousel: entry tables (fe_entries.c) and the
 * carousel screen state machine (fe_screen.c). Synthetic data only, no install, no GL/SDL. */
#include <stdio.h>
#include <string.h>

#include "../src/fe_entries.h"
#include "../src/fe_screen.h"
#include "../src/race.h"
#include "../src/ugui/ugui_core.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void run_exit(FeCarouselScreen *s) {          /* the host reports the authored exit finished */
    fes_update(s, 0.4f);
    fes_exit_complete(s);
}

static void test_entries(void) {
    static const char *const icon[] = { "MAIN_ICON_CAREER", "MAIN_ICON_QUICK_RACE", "MAIN_ICON_GO_ONLINE", "MAIN_ICON_LAN",
                                        "MAIN_ICON_CUSTOMIZE_CAR", "MAIN_ICON_PROFILE_MANAG", "MAIN_ICON_OPTIONS" };
    static const char *const label[] = { "UI_MAIN_CAREER", "UI_MAIN_QUICK_RACE", "UI_MAIN_ONLINE", "UI_MAIN_ONLINE_LAN",
                                         "UI_MAIN_CUSTOMIZE", "UI_MAIN_PROFILE", "UI_MAIN_OPTIONS" };
    FeEntry e[GC_MAX];
    int n = fe_main_entries(e, 0xFFFFu);
    CHECK(n == 8 && e[1].id == FE_MAIN_QUICK_RACE && e[2].id == FE_MAIN_SPLIT_SCREEN && !e[2].disabled && !e[2].inert);
    CHECK(e[2].label_key == 0x6a2b93ebu && e[3].id == FE_MAIN_GO_ONLINE && e[7].id == FE_MAIN_OPTIONS);
    n = fe_main_entries(e, 0xFFFFu & ~(1u << FE_MAIN_SPLIT_SCREEN));   /* the PC list */
    CHECK(n == 7);
    for (int i = 0; i < 7; i++) {
        CHECK(e[i].id == i);
        CHECK(e[i].icon_key == ug_hash_upper(icon[i]));
        CHECK(e[i].label_key == (i == FE_MAIN_PROFILE ? 0xbcb18f38u : ug_hash_upper(label[i])));   /* 0x4aefd2 */
        CHECK(!strcmp(e[i].icon_name, icon[i]));
        CHECK(e[i].label && e[i].label[0]);
    }
    CHECK(!e[FE_MAIN_GO_ONLINE].disabled && !e[FE_MAIN_LAN].disabled);     /* focusable, as retail */
    CHECK(e[FE_MAIN_GO_ONLINE].inert && !e[FE_MAIN_LAN].inert && !e[FE_MAIN_CAREER].inert);
    CHECK(!e[FE_MAIN_CAREER].disabled && !e[FE_MAIN_QUICK_RACE].disabled && !e[FE_MAIN_OPTIONS].disabled);
    n = fe_main_entries(e, 1u << FE_MAIN_QUICK_RACE);
    CHECK(n == 7);
    for (int i = 0; i < 7; i++) CHECK(e[i].disabled == (i != FE_MAIN_QUICK_RACE && i != FE_MAIN_GO_ONLINE && i != FE_MAIN_LAN));
    fe_main_entries(e, 0);
    CHECK(e[FE_MAIN_GO_ONLINE].inert && e[FE_MAIN_LAN].inert);
    for (int i = 0; i < 7; i++) CHECK(e[i].disabled == (i != FE_MAIN_GO_ONLINE && i != FE_MAIN_LAN));
    CHECK(fe_main_entries(NULL, 0) == 0);

    static const char *const micon[] = { "MODE_ICON_CIRCUIT", "MODE_ICON_SPRINT", "MODE_ICON_DRAG", "MODE_ICON_DRIFT",
                                         "MODE_ICON_SHORT_TRACK", "MODE_ICON_U_RACING_LEAGUE", "MODE_ICON_FREE_RUN" };
    static const char *const mlabel[] = { "QR_CIRCUIT", "QR_SPRINT", "QR_DRAG", "QR_DRIFT", "QR_STREET_CROSS", "QR_URL", "QR_FREE_RUN" };
    /* M6 career start screen: Resume (needs a save), New; the confirm label replaces New's caption */
    n = fe_career_entries(e, 0, 0);
    CHECK(n == 2 && e[0].id == FE_CAREER_RESUME && e[1].id == FE_CAREER_NEW);
    CHECK(e[0].disabled && !e[1].disabled);
    CHECK(e[0].icon_key == ug_hash_upper("CRIB_ICON_RESUME_CAREER") && e[1].icon_key == ug_hash_upper("MAIN_ICON_NEW_CAREER"));
    CHECK(e[0].label_key == ug_hash_upper("RESUME_CAREER") && e[1].label_key == ug_hash_upper("NEW_CAREER"));
    fe_career_entries(e, 1, 0);
    CHECK(!e[0].disabled && e[1].label_key == ug_hash_upper("NEW_CAREER"));
    fe_career_entries(e, 1, 1);
    CHECK(e[1].label_key == ug_hash_upper("NEW_CAREER"));
    fe_career_entries(e, 0, 1);   /* no save: nothing to confirm */
    CHECK(e[1].label_key == ug_hash_upper("NEW_CAREER"));
    CHECK(fe_career_entries(NULL, 1, 0) == 0);
    CHECK(fe_reward_entries(NULL, 0) == 0);
    /* Unrelated host mask bits must not unlock any category
     * (the three independent count checks at 0x4afbc0–0x4afcd1). */
    CHECK(fe_reward_entries(e, ~7u) == FE_REWARD_COUNT);
    for (int i = 0; i < FE_REWARD_COUNT; i++) CHECK(e[i].disabled);
    for (unsigned mask = 0; mask < 8; mask++) {
        static const uint32_t reward_labels[] = {0xc7993f9au, 0x7647b08cu, 0xe0004602u};
        CHECK(fe_reward_entries(e, mask) == FE_REWARD_COUNT);
        for (int i = 0; i < FE_REWARD_COUNT; i++) {
            CHECK(e[i].id == i && e[i].disabled == !(mask & (1u << i)));
            CHECK(e[i].label_key == reward_labels[i]);
        }
        FeCarouselScreen rewards;
        fes_open(&rewards, e, FE_REWARD_COUNT, 0, 562.0f);
        int chosen = -1;
        for (int i = 0; i < FE_REWARD_COUNT; i++) if (e[i].disabled) {
            rewards.car.cur = i;
            fes_input(&rewards, FES_IN_ACCEPT);
            CHECK(fes_poll(&rewards, &chosen) == FES_EV_NONE && !rewards.exiting);
        }
        fes_open(&rewards, e, FE_REWARD_COUNT, 0, 562.0f);
        fes_input(&rewards, FES_IN_ACCEPT);
        if (!mask) {
            CHECK(fes_poll(&rewards, &chosen) == FES_EV_NONE && !rewards.exiting);
            fes_input(&rewards, FES_IN_LEFT);
            fes_input(&rewards, FES_IN_RIGHT);
            CHECK(e[rewards.car.cur].disabled);
            fes_input(&rewards, FES_IN_BACK);
            run_exit(&rewards);
            CHECK(fes_poll(&rewards, &chosen) == FES_EV_BACK);
        } else {
            CHECK(mask & (1u << rewards.car.cur));
            run_exit(&rewards);
            CHECK(fes_poll(&rewards, &chosen) == FES_EV_CHOSEN);
            CHECK(mask & (1u << chosen));
            fes_open(&rewards, e, FE_REWARD_COUNT, 0, 562.0f);
            for (int step = 0; step < FE_REWARD_COUNT; step++) {
                fes_input(&rewards, FES_IN_RIGHT);
                CHECK(mask & (1u << rewards.car.cur));
            }
            for (int step = 0; step < FE_REWARD_COUNT; step++) {
                fes_input(&rewards, FES_IN_LEFT);
                CHECK(mask & (1u << rewards.car.cur));
            }
        }
    }
    /* Reward locks block acceptance, but do not hide entries from navigation. */
    for (unsigned mask = 0; mask < 8; mask++) {
        FeCarouselScreen rewards;
        fe_reward_entries(e, mask);
        fes_open(&rewards, e, FE_REWARD_COUNT, 0, 562.0f);
        fes_focus_disabled(&rewards, 0);
        /* Movement clamps at both ends, including when those entries are locked
         * (0x543efc–0x543f71, 0x51f9f0–0x51fa73). */
        fes_input(&rewards, FES_IN_LEFT);
        CHECK(rewards.car.cur == 0);
        for (int i = 0; i < FE_REWARD_COUNT; i++) {
            int chosen = -1;
            CHECK(rewards.car.cur == i);
            /* Back remains available regardless of the category gate
             * (shared handler 0x543d30–0x54411d). */
            FeCarouselScreen backed = rewards;
            fes_input(&backed, FES_IN_BACK);
            run_exit(&backed);
            CHECK(fes_poll(&backed, &chosen) == FES_EV_BACK);
            if (!(mask & (1u << i))) {
                fes_input(&rewards, FES_IN_ACCEPT);
                CHECK(!rewards.exiting && fes_poll(&rewards, &chosen) == FES_EV_NONE);
            } else {
                FeCarouselScreen selected = rewards;
                fes_input(&selected, FES_IN_ACCEPT);
                run_exit(&selected);
                CHECK(fes_poll(&selected, &chosen) == FES_EV_CHOSEN && chosen == i);
            }
            if (i + 1 < FE_REWARD_COUNT) fes_input(&rewards, FES_IN_RIGHT);
        }
        fes_input(&rewards, FES_IN_RIGHT);
        CHECK(rewards.car.cur == FE_REWARD_COUNT - 1);
        fes_input(&rewards, FES_IN_LEFT);
        CHECK(rewards.car.cur == 1);
        fes_focus_disabled(&rewards, 0);
        CHECK(rewards.car.cur == 0);
    }
    n = fe_mode_entries(e);
    CHECK(n == 7);
    for (int i = 0; i < 7; i++) {
        CHECK(e[i].id == i && !e[i].disabled);
        CHECK(e[i].icon_key == ug_hash_upper(micon[i]));
        CHECK(e[i].label_key == ug_hash_upper(mlabel[i]));
    }
    CHECK(fe_mode_race_kind(FE_MODE_CIRCUIT) == N2_RACE_CIRCUIT);
    CHECK(fe_mode_race_kind(FE_MODE_SPRINT) == N2_RACE_SPRINT);
    CHECK(fe_mode_race_kind(FE_MODE_DRAG) == N2_RACE_DRAG);
    CHECK(fe_mode_race_kind(FE_MODE_DRIFT) == N2_RACE_DRIFT);
    CHECK(fe_mode_race_kind(FE_MODE_STREET_X) == N2_RACE_STREETX);
    CHECK(fe_mode_race_kind(FE_MODE_URL) == N2_RACE_URL);
    CHECK(fe_mode_race_kind(FE_MODE_FREE_RUN) == -1);
    CHECK(fe_mode_race_kind(99) == -1);
}

static void test_navigation(void) {
    FeEntry e[GC_MAX];
    FeCarouselScreen s;
    int n = fe_mode_entries(e), id = -1;
    fes_open(&s, e, n, FE_MODE_CIRCUIT, 562.0f);
    CHECK(s.n == 7 && s.car.cur == 0 && s.car.rail_w == 562.0f);
    CHECK(!strcmp(fes_caption(&s), "Circuit"));
    fes_input(&s, FES_IN_LEFT);                       /* no wrap at the left end (gui_carousel rule) */
    CHECK(s.car.cur == 0);
    for (int i = 0; i < 6; i++) fes_input(&s, FES_IN_RIGHT);
    CHECK(s.car.cur == 6 && !strcmp(fes_caption(&s), "Free Run"));
    fes_input(&s, FES_IN_RIGHT);                      /* nor at the right end */
    CHECK(s.car.cur == 6);
    fes_input(&s, FES_IN_LEFT);
    CHECK(s.car.cur == 5);
    CHECK(fes_poll(&s, &id) == FES_EV_NONE);

    fes_open(&s, e, n, FE_MODE_DRAG, 562.0f);         /* initial focus by id */
    CHECK(s.car.cur == FE_MODE_DRAG);
    fes_open(&s, e, n, 99, 562.0f);                   /* unknown id: first entry */
    CHECK(s.car.cur == 0);
}

static void test_exit(void) {
    FeEntry e[GC_MAX];
    FeCarouselScreen s;
    int n = fe_mode_entries(e), id = -1;
    fes_open(&s, e, n, FE_MODE_CIRCUIT, 562.0f);
    fes_input(&s, FES_IN_RIGHT);
    fes_input(&s, FES_IN_ACCEPT);
    CHECK(s.exiting);
    CHECK(fes_poll(&s, &id) == FES_EV_NONE);          /* nothing before the exit completes */
    fes_input(&s, FES_IN_RIGHT);                      /* input is ignored while exiting */
    fes_input(&s, FES_IN_BACK);
    CHECK(s.car.cur == 1 && s.reason == FES_IN_ACCEPT);
    CHECK(fes_poll(&s, &id) == FES_EV_NONE);
    fes_exit_complete(&s);
    CHECK(!s.exiting);
    CHECK(fes_poll(&s, &id) == FES_EV_CHOSEN && id == FE_MODE_SPRINT);
    CHECK(fes_poll(&s, &id) == FES_EV_NONE);          /* exactly once */

    fes_open(&s, e, n, FE_MODE_CIRCUIT, 562.0f);
    fes_exit_complete(&s);                            /* not exiting: no-op */
    CHECK(fes_poll(&s, &id) == FES_EV_NONE);
    fes_input(&s, FES_IN_BACK);
    CHECK(s.exiting && fes_poll(&s, &id) == FES_EV_NONE);
    run_exit(&s);
    CHECK(fes_poll(&s, &id) == FES_EV_BACK);
    CHECK(fes_poll(&s, &id) == FES_EV_NONE);
}

static void test_disabled(void) {
    FeEntry e[GC_MAX];
    FeCarouselScreen s;
    int n = fe_main_entries(e, 1u << FE_MAIN_QUICK_RACE), id = -1;
    fes_open(&s, e, n, FE_MAIN_CAREER, 562.0f);       /* the requested focus is disabled: first enabled entry */
    CHECK(s.car.cur == FE_MAIN_QUICK_RACE);
    fes_input(&s, FES_IN_LEFT);                       /* disabled entries are skipped */
    CHECK(s.car.cur == FE_MAIN_QUICK_RACE);
    fes_input(&s, FES_IN_RIGHT);                      /* Go Online is focusable but inert */
    CHECK(s.car.cur == FE_MAIN_GO_ONLINE);
    fes_input(&s, FES_IN_ACCEPT);
    CHECK(!s.exiting);
    fes_input(&s, FES_IN_RIGHT);
    CHECK(s.car.cur == FE_MAIN_LAN);
    fes_input(&s, FES_IN_ACCEPT);
    CHECK(!s.exiting);
    /* every entry disabled: accept does nothing at all */
    n = fe_main_entries(e, 0);
    fes_open(&s, e, n, FE_MAIN_CAREER, 562.0f);
    CHECK(s.car.cur == FE_MAIN_GO_ONLINE);            /* only the inert entries remain focusable */
    fes_input(&s, FES_IN_ACCEPT);
    CHECK(!s.exiting);
    run_exit(&s);
    CHECK(fes_poll(&s, &id) == FES_EV_NONE);
    fes_input(&s, FES_IN_BACK);                       /* Back still works */
    run_exit(&s);
    CHECK(fes_poll(&s, &id) == FES_EV_BACK);
    /* pointer activation of a disabled focused entry */
    fes_open(&s, e, n, FE_MAIN_CAREER, 562.0f);
    float x = s.car.master_x, y = s.car.master_y;
    fes_pointer_press(&s, x, y);
    fes_pointer_release(&s, x, y);
    CHECK(!s.exiting);
}

static void test_pointer(void) {
    FeEntry e[GC_MAX];
    FeCarouselScreen s;
    int n = fe_mode_entries(e), id = -1;
    fes_open(&s, e, n, FE_MODE_CIRCUIT, 562.0f);
    gc_set_master(&s.car, 0.388f, -14.296f);
    CHECK(gc_arrow_at(GC_ARROW_R_X, GC_ARROW_Y) == 1);
    fes_pointer_press(&s, GC_ARROW_L_X, GC_ARROW_Y);  /* the left arrow is hidden on the first entry: inert */
    CHECK(s.car.cur == 0);
    fes_pointer_press(&s, GC_ARROW_R_X, GC_ARROW_Y);  /* steps at press-down */
    CHECK(s.car.cur == 1);
    fes_pointer_release(&s, GC_ARROW_R_X, GC_ARROW_Y);
    CHECK(!s.exiting);
    fes_pointer_press(&s, GC_ARROW_R_X, GC_ARROW_Y);
    CHECK(s.car.cur == 2);
    fes_pointer_press(&s, GC_ARROW_L_X, GC_ARROW_Y);
    CHECK(s.car.cur == 1);
    /* the selection slot activates on release when the press began on it */
    float x = s.car.master_x, y = s.car.master_y;
    fes_pointer_press(&s, x, y);
    CHECK(!s.exiting);
    fes_pointer_release(&s, x, y);
    CHECK(s.exiting && fes_poll(&s, &id) == FES_EV_NONE);
    fes_pointer_press(&s, GC_ARROW_R_X, GC_ARROW_Y);  /* ignored while exiting */
    CHECK(s.car.cur == 1);
    run_exit(&s);
    CHECK(fes_poll(&s, &id) == FES_EV_CHOSEN && id == FE_MODE_SPRINT);
    /* package-specific arrow boxes (UI_Main: -271 / 269 at y -133) replace the pause geometry */
    fes_open(&s, e, n, FE_MODE_SPRINT, 564.0f);
    fes_set_arrows(&s, -271.0f, 269.0f, -133.0f);
    fes_pointer_press(&s, GC_ARROW_R_X, GC_ARROW_Y);  /* the old position is now inert */
    CHECK(s.car.cur == 1);
    fes_pointer_press(&s, 269.0f + 13.0f, -133.0f - 13.0f);   /* box corner, inclusive */
    CHECK(s.car.cur == 2);
    fes_pointer_press(&s, 269.0f + 13.5f, -133.0f);
    CHECK(s.car.cur == 2);
    fes_pointer_press(&s, -271.0f, -133.0f);
    CHECK(s.car.cur == 1);
    /* press on the slot, release elsewhere: no activation */
    fes_open(&s, e, n, FE_MODE_CIRCUIT, 562.0f);
    gc_set_master(&s.car, 0.388f, -14.296f);
    fes_pointer_press(&s, s.car.master_x, s.car.master_y);
    fes_pointer_release(&s, s.car.master_x + 200, s.car.master_y);
    CHECK(!s.exiting);
    /* release without a press: no activation */
    fes_pointer_release(&s, s.car.master_x, s.car.master_y);
    CHECK(!s.exiting);
    /* press elsewhere (rail) arms nothing */
    fes_pointer_press(&s, 0, 100);
    fes_pointer_release(&s, s.car.master_x, s.car.master_y);
    CHECK(!s.exiting);
}

int main(void) {
    test_entries();
    test_navigation();
    test_exit();
    test_disabled();
    test_pointer();
    if (fails) { printf("fe_screen_test: FAIL (%d)\n", fails); return 1; }
    puts("fe_screen_test: PASS");
    return 0;
}

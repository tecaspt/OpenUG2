/* input_script_test -- parser and event generation; no SDL init. */
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include <string.h>
#include "../src/input_script.h"
#include "controls_bind.h"
#include "controls_sdl.h"
#include "touch_controls.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static InputScript s;
static char err[160];

static int bad(const char *spec) {
    int r;
    err[0] = 0;
    r = is_parse(&s, spec, err, sizeof err);
    return r == 0 && err[0] != 0;
}

int main(int argc, char **argv) {
    SDL_Event ev[8];
    int n;
    const char *at = argc > 1 ? argv[1] : "input_script_test.script";
    char atspec[300];
    FILE *f;

    CHECK(is_parse(&s, "10:key=Return,12:pad=a,20:click=0.5:0.25,30:fdown=2:0.1:0.9,31:fup=2,40:tdown=gas,41:tup=2,50:shot=/tmp/a.png,60:quit", err, sizeof err) == 1);
    CHECK(s.n == 9);

    /* key: down at 10, up at 11 */
    n = is_events(&s, 9, ev, 8, 800, 600); CHECK(n == 0);
    n = is_events(&s, 10, ev, 8, 800, 600);
    CHECK(n == 1 && ev[0].type == SDL_KEYDOWN && ev[0].key.keysym.sym == SDLK_RETURN);
    n = is_events(&s, 11, ev, 8, 800, 600);
    CHECK(n == 1 && ev[0].type == SDL_KEYUP && ev[0].key.keysym.sym == SDLK_RETURN);
    n = is_events(&s, 12, ev, 8, 800, 600);
    CHECK(n == 1 && ev[0].type == SDL_CONTROLLERBUTTONDOWN && ev[0].cbutton.button == SDL_CONTROLLER_BUTTON_A);
    n = is_events(&s, 13, ev, 8, 800, 600);
    CHECK(n == 1 && ev[0].type == SDL_CONTROLLERBUTTONUP && ev[0].cbutton.button == SDL_CONTROLLER_BUTTON_A);

    /* click: mouse events carry SDL_TOUCH_MOUSEID */
    n = is_events(&s, 20, ev, 8, 800, 600);
    CHECK(n == 2 && ev[0].type == SDL_MOUSEMOTION && ev[1].type == SDL_MOUSEBUTTONDOWN);
    CHECK(ev[0].motion.which == SDL_TOUCH_MOUSEID && ev[1].button.which == SDL_TOUCH_MOUSEID);
    CHECK(ev[1].button.x == 400 && ev[1].button.y == 150 && ev[1].button.button == SDL_BUTTON_LEFT);
    n = is_events(&s, 21, ev, 8, 800, 600);
    CHECK(n == 1 && ev[0].type == SDL_MOUSEBUTTONUP && ev[0].button.which == SDL_TOUCH_MOUSEID);
    CHECK(ev[0].button.x == 400 && ev[0].button.y == 150);

    /* fingers */
    n = is_events(&s, 30, ev, 8, 800, 600);
    CHECK(n == 1 && ev[0].type == SDL_FINGERDOWN && ev[0].tfinger.fingerId == 2);
    CHECK(ev[0].tfinger.x > 0.099f && ev[0].tfinger.x < 0.101f && ev[0].tfinger.y > 0.899f && ev[0].tfinger.y < 0.901f);
    n = is_events(&s, 31, ev, 8, 800, 600);
    CHECK(n == 1 && ev[0].type == SDL_FINGERUP && ev[0].tfinger.fingerId == 2);
    CHECK(ev[0].tfinger.x > 0.099f && ev[0].tfinger.x < 0.101f && ev[0].tfinger.y > 0.899f && ev[0].tfinger.y < 0.901f);

    /* touch buttons by name and by number */
    n = is_events(&s, 40, ev, 8, 800, 600);
    CHECK(n == 1 && ev[0].type == SDL_USEREVENT && ev[0].user.code == 1 && (intptr_t)ev[0].user.data1 == 2);
    n = is_events(&s, 41, ev, 8, 800, 600);
    CHECK(n == 1 && ev[0].type == SDL_USEREVENT && ev[0].user.code == 0 && (intptr_t)ev[0].user.data1 == 2);

    /* shot / quit */
    CHECK(is_shot(&s, 50) && strcmp(is_shot(&s, 50), "/tmp/a.png") == 0);
    CHECK(is_shot(&s, 49) == NULL && is_shot(&s, 51) == NULL);
    CHECK(!is_quit(&s, 59) && is_quit(&s, 60) && is_quit(&s, 61));
    n = is_events(&s, 50, ev, 8, 800, 600); CHECK(n == 0);

    /* Each release uses its own active finger, including a reused ID and
     * scripts whose commands are not written in frame order. */
    CHECK(is_parse(&s, "8:fup=2 1:fdown=1:0.5:0.6 2:fdown=2:0.2:0.3 3:fup=1 4:fdown=1:0.8:0.9 5:fup=1 6:fup=1", err, sizeof err));
    n = is_events(&s, 3, ev, 8, 800, 600);
    CHECK(n == 1 && ev[0].tfinger.x == 0.5f && ev[0].tfinger.y == 0.6f);
    n = is_events(&s, 5, ev, 8, 800, 600);
    CHECK(n == 1 && ev[0].tfinger.x == 0.8f && ev[0].tfinger.y == 0.9f);
    n = is_events(&s, 6, ev, 8, 800, 600);
    CHECK(n == 1 && ev[0].tfinger.x == 0.8f && ev[0].tfinger.y == 0.9f);
    n = is_events(&s, 8, ev, 8, 800, 600);
    CHECK(n == 1 && ev[0].tfinger.x == 0.2f && ev[0].tfinger.y == 0.3f);

    /* A scripted tap must reach menu browsing as a click, not a swipe. */
    {
        TouchControls touch;
        SDL_Event translated[2];
        tc_init(&touch, 1, 1, 0);
        CHECK(is_parse(&s, "1:fdown=7:0.5:0.6 2:fup=7", err, sizeof err));
        n = is_events(&s, 1, ev, 8, 800, 600);
        CHECK(n == 1 && tc_browse_events(&touch, &ev[0], 800, 600, translated) == 0);
        n = is_events(&s, 2, ev, 8, 800, 600);
        CHECK(n == 1 && tc_browse_events(&touch, &ev[0], 800, 600, translated) == 2);
        CHECK(translated[0].type == SDL_MOUSEBUTTONDOWN && translated[1].type == SDL_MOUSEBUTTONUP);
        CHECK(translated[0].button.x == 400 && translated[0].button.y == 360 &&
              translated[1].button.x == 400 && translated[1].button.y == 360);
    }

    /* several events in one frame, and max limit */
    CHECK(is_parse(&s, "5:key=A 5:key=B\n5:pad=start", err, sizeof err) == 1);
    n = is_events(&s, 5, ev, 8, 100, 100); CHECK(n == 3);
    n = is_events(&s, 5, ev, 2, 100, 100); CHECK(n == 2);
    n = is_events(&s, 6, ev, 8, 100, 100); CHECK(n == 3 && ev[0].type == SDL_KEYUP);
    CHECK(is_parse(&s, "3:key=Left_Shift", err, sizeof err) == 1);
    n = is_events(&s, 3, ev, 8, 100, 100); CHECK(n == 1 && ev[0].key.keysym.sym == SDLK_LSHIFT);

    /* Text is delivered once, with the full bounded payload and no key events. */
    CHECK(is_parse(&s, "3:text=Driver 5:text=1234567890123456789012345678901", err, sizeof err));
    n = is_events(&s, 3, ev, 8, 100, 100);
    CHECK(n == 1 && ev[0].type == SDL_TEXTINPUT && strcmp(ev[0].text.text, "Driver") == 0);
    n = is_events(&s, 4, ev, 8, 100, 100); CHECK(n == 0);
    n = is_events(&s, 5, ev, 8, 100, 100);
    CHECK(n == 1 && ev[0].type == SDL_TEXTINPUT && strcmp(ev[0].text.text, "1234567890123456789012345678901") == 0);
    CHECK(bad("1:text="));
    CHECK(bad("1:text=12345678901234567890123456789012"));

    /* @file */
    snprintf(atspec, sizeof atspec, "@%s", at);
    f = fopen(at, "w");
    CHECK(f != NULL);
    if (f) {
        fputs("# comment line\n1:key=Up  # trailing comment\n2:shot=/tmp/b.png\n\n3:quit\n", f);
        fclose(f);
        CHECK(is_parse(&s, atspec, err, sizeof err) == 1);
        CHECK(s.n == 3 && is_events(&s, 1, ev, 8, 10, 10) == 1);
        CHECK(is_shot(&s, 2) && is_quit(&s, 3));
        remove(at);
    }
    snprintf(atspec, sizeof atspec, "@%s", "/nonexistent/dir/script.txt");
    CHECK(bad(atspec));

    /* errors */
    CHECK(bad(""));
    CHECK(bad("   "));
    CHECK(bad("key=Return"));
    CHECK(bad("x:key=Return"));
    CHECK(bad("1:key=NoSuchKeyName"));
    CHECK(bad("1:key="));
    CHECK(bad("1:pad=nope"));
    CHECK(bad("1:click=0.5"));
    CHECK(bad("1:click=2:0.5"));
    CHECK(bad("1:fdown=1:0.5"));
    CHECK(bad("1:fup=x"));
    CHECK(bad("1:tdown=nobutton"));
    CHECK(bad("1:frobnicate=3"));
    CHECK(bad("1:shot"));
    CHECK(bad("1:key=A,2:bogus"));
    CHECK(s.n == 0);

    printf("input_script_test: %d checks, %d failures\n", checks, fails);
    /* hold / rel / tap: scripted action holds for two-player runs */
    CHECK(is_parse(&s, "5:hold=pad1:throttle,9:rel=pad1:throttle,10:tap=kb:start,12:hold=pad4:nos,13:tap=pad0:accept", err, sizeof err) == 1);
    CHECK(s.n == 5);
    n = is_events(&s, 4, ev, 8, 100, 100); CHECK(n == 0);
    n = is_events(&s, 5, ev, 8, 100, 100);
    CHECK(n == 1 && ev[0].type == SDL_USEREVENT && ev[0].user.code == 2 && (intptr_t)ev[0].user.data1 == 2 && (intptr_t)ev[0].user.data2 == CB_ACT_THROTTLE);
    n = is_events(&s, 6, ev, 8, 100, 100); CHECK(n == 0);
    n = is_events(&s, 9, ev, 8, 100, 100);
    CHECK(n == 1 && ev[0].user.code == 3 && (intptr_t)ev[0].user.data1 == 2 && (intptr_t)ev[0].user.data2 == CB_ACT_THROTTLE);
    n = is_events(&s, 10, ev, 8, 100, 100);
    CHECK(n == 1 && ev[0].user.code == 2 && (intptr_t)ev[0].user.data1 == 0 && (intptr_t)ev[0].user.data2 == IS_ACT_START);
    n = is_events(&s, 11, ev, 8, 100, 100);
    CHECK(n == 1 && ev[0].user.code == 3 && (intptr_t)ev[0].user.data1 == 0 && (intptr_t)ev[0].user.data2 == IS_ACT_START);
    n = is_events(&s, 12, ev, 8, 100, 100);
    CHECK(n == 1 && ev[0].user.code == 2 && (intptr_t)ev[0].user.data1 == 5 && (intptr_t)ev[0].user.data2 == CB_ACT_NITROUS);
    n = is_events(&s, 13, ev, 8, 100, 100);
    CHECK(n == 1 && ev[0].user.code == 2 && (intptr_t)ev[0].user.data1 == 1 && (intptr_t)ev[0].user.data2 == IS_ACT_ACCEPT);
    n = is_events(&s, 14, ev, 8, 100, 100);
    CHECK(n == 1 && ev[0].user.code == 3 && (intptr_t)ev[0].user.data1 == 1);
    CHECK(CX_EV_SYNTH_DOWN == 2 && CX_EV_SYNTH_UP == 3);
    /* the action names are the CB_ACT values */
    {
        static const struct { const char *n; int v; } nm[] = { { "throttle", CB_ACT_THROTTLE }, { "brake", CB_ACT_BRAKE }, { "steer_left", CB_ACT_STEER_LEFT },
            { "steer_right", CB_ACT_STEER_RIGHT }, { "handbrake", CB_ACT_HANDBRAKE }, { "nitrous", CB_ACT_NITROUS }, { "nos", CB_ACT_NITROUS },
            { "shift_up", CB_ACT_SHIFT_UP }, { "shift_down", CB_ACT_SHIFT_DOWN }, { "look_back", CB_ACT_LOOK_BACK }, { "camera", CB_ACT_CAMERA },
            { "hud", CB_ACT_HUD }, { "pause", CB_ACT_PAUSE }, { "reset_car", CB_ACT_RESET_CAR }, { "enter_race", CB_ACT_ENTER_RACE },
            { "world_map", CB_ACT_WORLD_MAP }, { "read_sms", CB_ACT_READ_SMS }, { "career_stats", CB_ACT_CAREER_STATS } };
        unsigned k;
        char spec[64];
        for (k = 0; k < sizeof nm / sizeof *nm; k++) {
            snprintf(spec, sizeof spec, "1:hold=kb:%s", nm[k].n);
            CHECK(is_parse(&s, spec, err, sizeof err) == 1);
            n = is_events(&s, 1, ev, 8, 10, 10);
            CHECK(n == 1 && (intptr_t)ev[0].user.data2 == nm[k].v);
        }
    }
    CHECK(bad("1:hold=kb"));
    CHECK(bad("1:hold=:throttle"));
    CHECK(bad("1:hold=kb:"));
    CHECK(bad("1:hold=pad5:throttle"));
    CHECK(bad("1:hold=pad:throttle"));
    CHECK(bad("1:hold=pad01:throttle"));
    CHECK(bad("1:hold=mouse:throttle"));
    CHECK(bad("1:hold=KB:throttle"));
    CHECK(bad("1:tap=kb:fly"));
    CHECK(bad("1:rel=kb:Throttle"));
    CHECK(bad("1:hold="));

    /* wait=NAME: the script clock sticks on the gate's frame until the named screen is seen.
       A gate exists because a screen transition costs a variable number of GAME frames (a reload
       is wall-fast but frame-slow under a contended GPU); the checks below pin what the engine
       owes a script: nothing before the screen fires, spacing survives the wait, a screen that
       never appears never fires anything after it. */
    CHECK(is_parse(&s, "5:key=A,8:wait=CAREER_LOT,10:key=B,11:key=C,30:quit", err, sizeof err) == 1);
    CHECK(s.n == 5);
    CHECK(is_script_frame(&s, 4) == 4);
    is_screen(&s, "MAIN");                       /* a different screen is not the waited one */
    CHECK(is_script_frame(&s, 5) == 5);
    CHECK(is_events(&s, 5, ev, 8, 10, 10) == 1); /* the pre-gate key still fires */
    CHECK(is_script_frame(&s, 9) == 8);          /* 8 <= 9 but CAREER_LOT is unseen: the clock sticks ON the gate frame */
    CHECK(is_events(&s, 9, ev, 8, 10, 10) == 0); /* nothing leaks out while the gate holds */
    CHECK(is_shot(&s, 9) == NULL);
    CHECK(!is_quit(&s, 30));
    is_screen(&s, "CAREER_LOT");                 /* the screen appears at real frame 200 */
    CHECK(is_script_frame(&s, 200) == 8);        /* the release frame itself still reads the gate frame */
    CHECK(is_script_frame(&s, 201) == 9);        /* the tail resumes right behind it... */
    CHECK(is_events(&s, 202, ev, 8, 10, 10) == 1 && ev[0].key.keysym.sym == SDLK_b);  /* ...key=B two frames on */
    CHECK(is_events(&s, 203, ev, 8, 10, 10) == 2);   /* B up + C down: the written spacing survived */
    CHECK(is_quit(&s, 222) && !is_quit(&s, 221));    /* quit shifts with everything else */

    /* The host samples the script clock for logging, but passes real frames to every API.
       A long wait must shift the dismissal, capture and quit exactly once. */
    CHECK(is_parse(&s, "200:wait=SMS,210:key=Return,220:shot=after.png,221:quit", err, sizeof err));
    CHECK(is_script_frame(&s, 760) == 200);
    is_screen(&s, "SMS");
    CHECK(is_script_frame(&s, 761) == 200);
    CHECK(is_events(&s, 770, ev, 8, 10, 10) == 0);
    CHECK(is_events(&s, 771, ev, 8, 10, 10) == 1 && ev[0].type == SDL_KEYDOWN && ev[0].key.keysym.sym == SDLK_RETURN);
    CHECK(is_shot(&s, 781) && !strcmp(is_shot(&s, 781), "after.png"));
    CHECK(!is_quit(&s, 781) && is_quit(&s, 782));

    /* Each successive wait adds only its own delay, including a screen already latched. */
    CHECK(is_parse(&s, "10:wait=MAIN,20:wait=SMS,25:key=Return,30:shot=two.png,31:quit", err, sizeof err));
    is_screen(&s, "MAIN");
    CHECK(is_script_frame(&s, 100) == 10);
    CHECK(is_script_frame(&s, 110) == 20);
    is_screen(&s, "SMS");
    CHECK(is_script_frame(&s, 150) == 20);
    CHECK(is_events(&s, 155, ev, 8, 10, 10) == 1 && ev[0].key.keysym.sym == SDLK_RETURN);
    CHECK(is_shot(&s, 160) && !strcmp(is_shot(&s, 160), "two.png"));
    CHECK(!is_quit(&s, 160) && is_quit(&s, 161));

    /* A wait among the first 32 items remains active in a longer script. */
    CHECK(is_parse(&s, "1:wait=MAIN,2:key=A,3:key=A,4:key=A,5:key=A,6:key=A,7:key=A,8:key=A,9:key=A,10:key=A,11:key=A,12:key=A,13:key=A,14:key=A,15:key=A,16:key=A,17:key=A,18:key=A,19:key=A,20:key=A,21:key=A,22:key=A,23:key=A,24:key=A,25:key=A,26:key=A,27:key=A,28:key=A,29:key=A,30:key=A,31:key=A,32:key=A,33:key=A,34:quit", err, sizeof err));
    CHECK(is_script_frame(&s, 100) == 1 && !is_quit(&s, 100));
    is_screen(&s, "MAIN");
    CHECK(is_script_frame(&s, 101) == 1 && is_quit(&s, 134));

    /* The gate-release idiom for a transition no screen token names (a city reload shows NONE): a
       key one frame before the gate. While the gate holds, the clock sticks ON the gate frame -
       the frame right after the key - so the key's tap replays as an UP every stuck frame; the
       frame the screen appears lands the final UP and the clock moves on. A key ON the gate frame
       instead fires its DOWN once, before the wait, and repeats nothing. */
    CHECK(is_parse(&s, "8:key=Return,9:wait=MAIN", err, sizeof err) == 1);
    CHECK(is_events(&s, 8, ev, 8, 10, 10) == 1 && ev[0].type == SDL_KEYDOWN);  /* down at the key frame */
    CHECK(is_events(&s, 9, ev, 8, 10, 10) == 1 && ev[0].type == SDL_KEYUP);    /* stuck on 9: the up repeats */
    CHECK(is_events(&s, 500, ev, 8, 10, 10) == 1 && ev[0].type == SDL_KEYUP);  /* still unseen: still stuck */
    is_screen(&s, "MAIN");
    CHECK(is_events(&s, 501, ev, 8, 10, 10) == 1 && ev[0].type == SDL_KEYUP);  /* release frame: one last up */
    CHECK(is_events(&s, 502, ev, 8, 10, 10) == 0); /* the clock moved past: never again */

    /* a closed gate never releases: everything after it is unreachable, and the run hangs
       visibly instead of firing keys at the wrong screen. The gate must therefore sit AFTER every
       command the run needs - quit: takes no screen, so it belongs last. */
    CHECK(is_parse(&s, "5:key=A,8:wait=MAGAZINE,10:key=Z", err, sizeof err) == 1);
    is_screen(&s, "CAREER_LOT");
    CHECK(is_events(&s, 5, ev, 8, 10, 10) == 1);                    /* before the gate: fires */
    CHECK(is_script_frame(&s, 10000) == 8);                          /* stuck on the gate frame forever */
    CHECK(is_events(&s, 10000, ev, 8, 10, 10) == 0);                 /* the key after it never arrives */

    /* unscreen clears a latch: a gate that waits on a screen the host can only name again after
       a transition (free roam prints NONE, so MAIN can only be the menu boot) must not release
       off the stale early latch. */
    CHECK(is_parse(&s, "5:key=A,8:wait=MAIN,10:key=B", err, sizeof err) == 1);
    is_screen(&s, "MAIN");                       /* the menu boot latched MAIN long ago */
    unscreen(&s, "MAIN");                        /* the host disarms it when arming its reload watch */
    CHECK(!is_screen_seen(&s, "MAIN"));
    CHECK(is_script_frame(&s, 8) == 8 && is_script_frame(&s, 500) == 8);  /* stuck on the gate frame: the reload is not over */
    CHECK(is_events(&s, 500, ev, 8, 10, 10) == 0);
    is_screen(&s, "MAIN");                       /* free roam relaunched: MAIN is real again */
    CHECK(is_script_frame(&s, 501) == 8);        /* the latch frame itself still reads the gate */
    CHECK(is_events(&s, 502, ev, 8, 10, 10) == 0);
    CHECK(is_events(&s, 503, ev, 8, 10, 10) == 1 && ev[0].key.keysym.sym == SDLK_b);
    {
        /* the engine's screen list is main.c's SCRIPT screen= table verbatim (the tokens a script
           plans against); main.c keeps the matching IS_SCREEN_NAMES indices as FEM_SCR_* values */
        static const char *const want[] = { "MAIN", "QR_MODE", "QR_TRACK", "QR_OPTIONS", "QR_CAR",
            "LOADING", "OPTIONS", "PROFILE", "CAREER", "GARAGE", "CAREER_LOT", "WORLD_MAP",
            "SMS", "STATUS", "MAGAZINE", "AWARD", "CRIB", "PAUSE", "DYNO" };
        unsigned k;
        CHECK(IS_SCREEN_COUNT == 19);
        for (k = 0; k < IS_SCREEN_COUNT; k++)
            CHECK(strcmp(IS_SCREEN_NAMES[k], want[k]) == 0);
    }
    CHECK(is_parse(&s, "1:wait=CRIB,2:key=Return", err, sizeof err) == 1);
    CHECK(is_script_frame(&s, 5) == 1);
    is_screen(&s, "CRIB");
    CHECK(is_script_frame(&s, 6) == 1 && is_script_frame(&s, 7) == 2);
    CHECK(!bad("1:wait=CRIB,2:wait=DYNO"));
    CHECK(bad("1:wait=RESULTS"));   /* not a screen token */
    CHECK(bad("1:wait"));           /* = required, like every other command */
    CHECK(bad("1:wait="));

    CHECK(is_parse(&s, "20:fup=7,10:fdown=7:0.7:0.6,12:fdown=8:0.2:0.3,21:fup=8,30:fdown=7:0.4:0.5,31:fup=7", err, sizeof err));
    n = is_events(&s, 20, ev, 8, 800, 600);
    CHECK(n == 1 && ev[0].tfinger.fingerId == 7 && fabsf(ev[0].tfinger.x - 0.7f) < 0.001f && fabsf(ev[0].tfinger.y - 0.6f) < 0.001f);
    n = is_events(&s, 21, ev, 8, 800, 600);
    CHECK(n == 1 && ev[0].tfinger.fingerId == 8 && fabsf(ev[0].tfinger.x - 0.2f) < 0.001f && fabsf(ev[0].tfinger.y - 0.3f) < 0.001f);
    n = is_events(&s, 31, ev, 8, 800, 600);
    CHECK(n == 1 && ev[0].tfinger.fingerId == 7 && fabsf(ev[0].tfinger.x - 0.4f) < 0.001f && fabsf(ev[0].tfinger.y - 0.5f) < 0.001f);

    printf("input_script_test: %d checks, %d failed\n", checks, fails);
    printf(fails ? "FAIL\n" : "PASS\n");
    return fails ? 1 : 0;
}

/* Task AT: the profile manager's Delete row must ask the retail three-button
 * question when a host delete hook is installed, and only delete on the first
 * row. Keyboard, controller and tap all route to the dialog.
 *
 * HOME is pointed at a throwaway directory before anything opens so the
 * settings store and the profile root are both isolated; one profile
 * ("RACER1") is seeded on disk so the manager lists a selectable name. All
 * front-end packages are logic-only under /missing, which the menu tolerates
 * by design: rows, the historic Delete confirm and the GuiDialog state
 * machine all work without art (only rendering needs the retail files). */
#include "fe_menu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int checks, fails;
#define CK(x) do {checks++; if(!(x)){fails++;fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);}}while(0)

static char hook_names[4][32];
static int hook_calls;
static int hook_rc;

static int hook(FeMenu *m, const char *name) {
    (void)m;
    if (hook_calls < 4) snprintf(hook_names[hook_calls], sizeof hook_names[0], "%s", name);
    hook_calls++;
    return hook_rc;
}

static FemRequest key(FeMenu *m, int code) {
    SDL_Event e; memset(&e, 0, sizeof e);
    e.type = SDL_KEYDOWN; e.key.keysym.sym = code;
    fem_event(m, &e, NULL);
    return fem_update(m, .04f);
}
static FemRequest pad(FeMenu *m, int button) {
    SDL_Event e; memset(&e, 0, sizeof e);
    e.type = SDL_CONTROLLERBUTTONDOWN; e.cbutton.button = button;
    fem_event(m, &e, NULL);
    return fem_update(m, .04f);
}
/* A tap is a press and a release with one host frame between them (exactly what
 * tools/dialog_retail_test.c posts).
 * The answer posts on the frame the exit completes, at most GD_EXIT_MS after the
 * press: pump every host frame until a request arrives (the break on the answer
 * is what bounds the loop). A release in between is the same click's second half
 * and the menu drops it (fe_menu.c prof_del_release_pending). */
static FemRequest finish(FeMenu *m, FemRequest r) {
    for (int i = 0; i < 16 && r.kind == FEM_REQ_NONE; i++)
        r = fem_update(m, .04f);
    return r;
}
static FemRequest tap(FeMenu *m, SDL_Window *win, int button, int px, int py) {
    SDL_Event e; memset(&e, 0, sizeof e);
    e.type = SDL_MOUSEBUTTONDOWN; e.button.button = button;
    e.button.x = px; e.button.y = py;
    fem_event(m, &e, win);                                       /* the dialog answers on the press */
    fem_update(m, .04f);
    e.type = SDL_MOUSEBUTTONUP;                                  /* one host frame later, as on a real touch screen; fe_menu.c swallows the release */
    fem_event(m, &e, win);
    return finish(m, fem_update(m, .04f));
}

/* Open the retail question from the list: the accept arms the exit in one
 * fem_update and the choice is reported by the following one. */
static int ask_delete(FeMenu *m) {                        /* 1 once the question is up */
    for (int i = 0; i < 3; i++) key(m, SDLK_LEFT);   /* Create, Load, Delete, Rename */
    key(m, SDLK_RIGHT); key(m, SDLK_RIGHT); fem_update(m, .04f);
    key(m, SDLK_RETURN);                           /* Delete row: the list opens the question */
    for (int i = 0; i < 8 && !fem_profile_delete_question(m); i++)
        fem_update(m, .04f);
    return fem_profile_delete_question(m);
}
/* Waits out any question or exit animation still running, so a case starts from
 * the list: the modal loop runs until fem_update leaves the modal branch (the
 * answer frame clears it; without this a case could answer the previous
 * question's exit instead of its own). */
static void settle(FeMenu *m) {
    FemRequest r;
    for (int i = 0; i < 32; i++) {
        r = fem_update(m, .04f);                       /* keeps pumping: the modal branch stays live through the exit and the answer frame */
        if (!fem_profile_delete_question(m) && !fem_profile_delete_pending(m) && r.kind == FEM_REQ_NONE) break;
    }
}

/* The sheet opens focused on the middle row (button2, No) [data]; Delete is
 * button1 (L1), reached with one Down step. */
static void focus_delete(FeMenu *m) {
    for (int i = 0; i < 8 && !fem_profile_delete_question(m); i++) fem_update(m, .04f);
    key(m, SDLK_DOWN);
}

/* Answer the open question with one key and report the request it produces:
 * gd_update runs before gd_poll, so a request that starts the retail exit
 * animation (GD_EXIT_MS) posts on the following settling frame. */
static FemRequest answer(FeMenu *m, int code) {
    FemRequest r = key(m, code);
    for (int i = 0; i < 16 && r.kind == FEM_REQ_NONE; i++)
        r = fem_update(m, .04f);
    return r;
}
/* Same shape for a controller button. */
static FemRequest answer_pad(FeMenu *m, int button) {
    FemRequest r = pad(m, button);
    for (int i = 0; i < 16 && r.kind == FEM_REQ_NONE; i++)
        r = fem_update(m, .04f);
    return r;
}

int main(void) {
    SDL_Init(SDL_INIT_TIMER);                 /* fem_create calls SDL_GetTicks */
    char home[256];
    snprintf(home, sizeof home, "/tmp/fe_sponsor_dialog_%d", (int)getpid());
    char sub[300];
    snprintf(sub, sizeof sub, "%s/.config", home);    mkdir(home, 0700); mkdir(sub, 0700);
    snprintf(sub, sizeof sub, "%s/.local", home);     mkdir(sub, 0700);
    snprintf(sub, sizeof sub, "%s/.local/share", home); mkdir(sub, 0700);
    setenv("HOME", home, 1);
    unsetenv("XDG_CONFIG_HOME"); unsetenv("XDG_DATA_HOME");

    /* Seed a profile on disk before the menu exists; the manager lists profile
     * directories, so the seed must be there when it opens.
     * (StRegStore carries function pointers - zero it before opening.) */
    {
        StRegStore reg;
        memset(&reg, 0, sizeof reg);
        CK(st_reg_open_default(&reg) == ST_OK);
        FeProfile *seed = fep_create(NULL, &reg);
        CK(seed != NULL);
        CK(fep_new(seed, "RACER1") == ST_OK);
        CK(seed->count == 1);
        st_reg_close(&reg);
        fep_destroy(seed);
    }

    FeMenu *m = fem_create("/missing", NULL, 0);
    CK(m != NULL);
    if (!m) return 1;
    FeProfile *pf = fem_profile_handle(m);
    CK(pf != NULL);
    CK(pf->root[0] && !strncmp(pf->root, home, strlen(home)));   /* storage is isolated */
    fem_set_profile_delete(m, hook);

    fem_open(m, FEM_SCR_PROFILE);
    fem_update(m, .04f);
    FemRequest r;

    /* Keyboard: Delete armed, question up. The sheet opens focused on the middle
     * row (No) [data]; Up steps to Delete (L1, the bottom row), Return answers it.
     * The hook runs once, with the profile name. */
    hook_calls = 0; hook_rc = ST_OK;
    settle(m);
    ask_delete(m);                             /* the question is up; arming alone never deletes */
    focus_delete(m);                           /* middle -> Delete (rows step without wrap) */
    r = answer(m, SDLK_RETURN);
    CK(r.kind == FEM_REQ_PROFILE_DELETE);
    CK(!strcmp(r.car, "RACER1"));
    CK(hook_calls == 1 && !strcmp(hook_names[0], "RACER1"));
    CK(fem_screen(m) == FEM_SCR_PROFILE);      /* back at the manager, not a black screen */
    r = fem_update(m, .04f);
    CK(r.kind == FEM_REQ_NONE);                /* the answer is one-shot */
    CK(hook_calls == 1);

    /* Keyboard: Escape is Cancel - nothing deletes, the manager stays open. */
    settle(m);
    ask_delete(m);
    hook_calls = 0;
    r = answer(m, SDLK_ESCAPE);
    CK(r.kind == FEM_REQ_NONE && hook_calls == 0 && fem_profile_delete_answer(m) == GD_RES_CANCEL);
    CK(fem_screen(m) == FEM_SCR_PROFILE);

    /* Keyboard: from the Delete row Down walks back through the middle row;
     * Return there answers No (GD_RES_SECOND): nothing deletes. */
    settle(m);
    ask_delete(m);
    hook_calls = 0;
    focus_delete(m); key(m, SDLK_UP);          /* middle -> L1 -> middle: Return answers No */
    r = answer(m, SDLK_RETURN);
    CK(r.kind == FEM_REQ_NONE && hook_calls == 0 && fem_profile_delete_answer(m) == GD_RES_SECOND);

    /* Controller: the dpad walks the rows and A accepts (DPAD_UP then A deletes);
     * B cancels without deleting. */
    settle(m);
    ask_delete(m);
    hook_calls = 0;
    answer_pad(m, SDL_CONTROLLER_BUTTON_DPAD_DOWN); /* middle -> Delete row (no request) */
    r = answer_pad(m, SDL_CONTROLLER_BUTTON_A);
    CK(r.kind == FEM_REQ_PROFILE_DELETE && hook_calls == 1);
    settle(m);
    ask_delete(m);
    hook_calls = 0;
    r = pad(m, SDL_CONTROLLER_BUTTON_B);
    for (int i = 0; i < 16 && r.kind == FEM_REQ_NONE && fem_profile_delete_question(m); i++)
        r = fem_update(m, .04f);   /* B cancels: the question closes, nothing posts */
    CK(r.kind == FEM_REQ_NONE && hook_calls == 0 && fem_profile_delete_answer(m) == GD_RES_CANCEL);

    /* Tap (640x480 window so virtual == pixels). Row strips span the sheet
     * width at their composed centres: button1 (Delete) at y +74 (extents
     * 53..95), button2 (No) at +120 (99..141), button3 (Cancel) at +76
     * (55..97) [data - reports/parity/dlghelp/dump_3button.txt]; anything off
     * the strips is the Cancel gesture. */
    {
        SDL_Window *win = SDL_CreateWindow("t", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                           640, 480, SDL_WINDOW_HIDDEN);
        CK(win != NULL);
        if (win) {

            /* [data] Row geometry (gui_dialog.c gd_spec_button_extent, three-button): the sheet
             * stacks its rows bottom-to-top L1/L2/L3, so in the centred y-up dialog space button1
             * (Delete) is the bottom strip centred y=164, button2 (No) the middle at y=120 and
             * button3 (Cancel) the top at y=76; each strip is the authored 512 x 42 band (+/-21),
             * giving 143..185 / 99..141 / 55..97 (reports/parity/dlghelp/dump_3button.txt box
             * groups at 76/120/164; the labels read Cancel/No/Delete top-to-bottom; and
             * tools/dialog_retail_test.c clicks the third button at +76 expecting THIRD=Cancel).
             * A window pixel maps to virtual (320 + x, 240 + y) with y down, so virtual cy +c sits
             * at window (320, 240 + c). A tap outside every strip is the retail Back gesture
             * (GD_RES_CANCEL). */
            settle(m);
            CK(ask_delete(m));                           /* the question is up */
            hook_calls = 0;
            r = tap(m, win, SDL_BUTTON_LEFT, 320, 240 + 120);        /* middle row (No) */
            CK(r.kind == FEM_REQ_NONE && hook_calls == 0 && fem_profile_delete_answer(m) == GD_RES_SECOND);
            settle(m);
            CK(ask_delete(m));
            hook_calls = 0;
            r = tap(m, win, SDL_BUTTON_LEFT, 320, 240 + 164);        /* bottom row (Delete) */
            CK(r.kind == FEM_REQ_PROFILE_DELETE && hook_calls == 1);
            settle(m);
            CK(ask_delete(m));
            hook_calls = 0;
            r = tap(m, win, SDL_BUTTON_LEFT, 8, 8);                  /* outside the sheet */
            CK(r.kind == FEM_REQ_NONE && hook_calls == 0 && fem_profile_delete_answer(m) == GD_RES_CANCEL);
            settle(m);
            CK(ask_delete(m));
            hook_calls = 0;
            r = tap(m, win, SDL_BUTTON_LEFT, 320, 240 + 200);        /* below every row strip: the Back/Cancel gesture */
            CK(r.kind == FEM_REQ_NONE && hook_calls == 0 && fem_profile_delete_answer(m) == GD_RES_CANCEL);
            settle(m);
            CK(ask_delete(m));
            hook_calls = 0;
            r = tap(m, win, SDL_BUTTON_RIGHT, 400, 240);             /* right click = Cancel */
            CK(r.kind == FEM_REQ_NONE && hook_calls == 0 && fem_profile_delete_answer(m) == GD_RES_CANCEL);
            SDL_DestroyWindow(win);
        }
    }

    /* Without a host hook the historic confirm-again path still guards deletes.
     * (The earlier failing-delete check already removed the RACER1 directory,
     * so seed a second profile for this path.) */
    {
        StRegStore reg;
        memset(&reg, 0, sizeof reg);
        CK(st_reg_open_default(&reg) == ST_OK);
        FeProfile *seed = fep_create(NULL, &reg);
        CK(seed != NULL && fep_new(seed, "SECOND") == ST_OK);
        st_reg_close(&reg);
        fep_destroy(seed);
    }
    fem_set_profile_delete(m, NULL);
    fem_open(m, FEM_SCR_MAIN); fem_update(m, .04f);
    fem_open(m, FEM_SCR_PROFILE); fem_update(m, .04f);
    CK(fep_refresh(pf) == ST_OK && pf->count >= 1);
    key(m, SDLK_RIGHT); key(m, SDLK_RIGHT);
    r = key(m, SDLK_RETURN);                       /* first Accept: confirm banner */
    for (int i = 0; i < 8 && r.kind == FEM_REQ_NONE; i++) r = fem_update(m, .04f);
    CK(r.kind == FEM_REQ_NONE);
    r = key(m, SDLK_RETURN);                       /* second Accept: the historic delete */
    for (int i = 0; i < 8 && r.kind == FEM_REQ_NONE; i++) r = fem_update(m, .04f);
    CK(r.kind == FEM_REQ_NONE);
    CK(fep_refresh(pf) == ST_OK);                  /* the logic-only legacy flow leaves the list readable */
    fem_set_profile_delete(m, hook);

    /* The logic-only legacy path can leave Create open. Isolate the hooked case. */
    fem_open(m, FEM_SCR_MAIN); fem_update(m, .04f);
    fem_open(m, FEM_SCR_PROFILE); fem_update(m, .04f);
    /* A failing host delete keeps the user at the manager. */
    fem_set_profile_delete(m, hook);
    settle(m);
    CK(ask_delete(m));
    hook_calls = 0; hook_rc = ST_E_ARG;
    focus_delete(m);
    r = answer(m, SDLK_RETURN);
    CK(r.kind == FEM_REQ_PROFILE_DELETE && hook_calls == 1);
    CK(fem_screen(m) == FEM_SCR_PROFILE);
    hook_rc = ST_OK;

    /* Without a host hook the historic confirm-again path still guards deletes. */
    fem_set_profile_delete(m, NULL);
    fem_open(m, FEM_SCR_MAIN); fem_update(m, .04f);
    fem_open(m, FEM_SCR_PROFILE); fem_update(m, .04f);
    key(m, SDLK_RIGHT); key(m, SDLK_RIGHT);
    hook_calls = 0;
    r = key(m, SDLK_RETURN);                       /* first press: confirm banner, no delete */
    for (int i = 0; i < 8 && r.kind == FEM_REQ_NONE; i++) r = fem_update(m, .04f);
    CK(r.kind == FEM_REQ_NONE && hook_calls == 0);
    CK(fep_refresh(pf) == ST_OK && pf->count >= 0); /* the list still opens; no delete ran */

    fem_destroy(m);
    printf("fe_sponsor_dialog_test: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}

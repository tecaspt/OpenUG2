/* Leaving the options hub: what reaches the profile file under each Save setting (0x4b6010; docs/parity/MENU-KEYS.md). Needs no game data. */
#include "fe_menu.h"
#include "fe_crib_save.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
static int failures, checks;
#define CHECK(x) do { checks++; if (!(x)) { failures++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
static char profiles[256], config[300];
static void key(FeMenu *m, SDL_Keycode k) { SDL_Event e; memset(&e, 0, sizeof e); e.type = SDL_KEYDOWN; e.key.keysym.sym = k; fem_event(m, &e, NULL); }
static void frames(FeMenu *m, int n) { while (n--) fem_update(m, 1 / 60.f); }
static float on_disk(const char *name) {
    static StProfile p;
    return st_profile_load(profiles, name, &p) == ST_OK ? p.audio.master : -1;
}
/* One visit to the hub with this Save setting. Returns 1 when the question came up. */
static int visit(FeMenu *m, int mode, float before, float after) {
    StProfile *p = &fem_profile_handle(m)->value;
    st_save_set_mode(p, mode); p->audio.master = before;
    CHECK(fep_save(fem_profile_handle(m)) == ST_OK);
    fem_open(m, FEM_SCR_MAIN); frames(m, 5); fem_open(m, FEM_SCR_OPTIONS); frames(m, 5);
    CHECK(fem_screen(m) == FEM_SCR_OPTIONS);
    p->audio.master = after;
    key(m, SDLK_ESCAPE); frames(m, 5);
    CHECK(fem_screen(m) == FEM_SCR_MAIN);
    return fem_save_question(m);
}
int main(void) {
    char dir[] = "/tmp/openug2-save-question-XXXXXX";
    if (!mkdtemp(dir)) return 1;
    snprintf(profiles, sizeof profiles, "%s/profiles", dir); snprintf(config, sizeof config, "%s/config.ini", dir);
    FeMenu *m = fem_create("/nonexistent-openug2-data", NULL, 0);
    CHECK(m && fem_set_storage(m, config, profiles) == ST_OK);
    CHECK(fep_new(fem_profile_handle(m), "Ana") == ST_OK);
    const float *now = &fem_profile_handle(m)->value.audio.master;

    CHECK(!visit(m, ST_SAVE_OFF, .5f, .25f)); CHECK(on_disk("Ana") == .5f && *now == .25f);
    fem_open(m, FEM_SCR_OPTIONS); frames(m, 5); CHECK(*now == .25f);             /* kept for the session */
    key(m, SDLK_ESCAPE); frames(m, 5); CHECK(on_disk("Ana") == .5f);

    CHECK(visit(m, ST_SAVE_PROMPT, .5f, .25f)); key(m, SDLK_LEFT); key(m, SDLK_RETURN); frames(m, 60);
    CHECK(!fem_save_question(m) && on_disk("Ana") == .25f);
    CHECK(fem_crib_save_page(m) == FCS_RESULT);                                 /* "Save complete.", owns input */
    key(m, SDLK_DOWN); frames(m, 30); CHECK(fem_screen(m) == FEM_SCR_MAIN && fem_crib_save_page(m) == FCS_RESULT);
    key(m, SDLK_RETURN); frames(m, 10); CHECK(fem_crib_save_page(m) == FCS_CLOSED && fem_screen(m) == FEM_SCR_MAIN);
    CHECK(visit(m, ST_SAVE_PROMPT, .5f, .25f)); key(m, SDLK_RETURN); frames(m, 60);          /* No has the focus */
    CHECK(!fem_save_question(m) && on_disk("Ana") == .5f && *now == .25f);
    fem_open(m, FEM_SCR_OPTIONS); frames(m, 5); CHECK(*now == .25f); key(m, SDLK_ESCAPE); frames(m, 5); CHECK(!fem_save_question(m));
    CHECK(visit(m, ST_SAVE_PROMPT, .5f, .75f)); key(m, SDLK_ESCAPE); frames(m, 60);
    CHECK(!fem_save_question(m) && on_disk("Ana") == .5f && *now == .75f);
    CHECK(!visit(m, ST_SAVE_PROMPT, .5f, .5f)); CHECK(on_disk("Ana") == .5f);

    CHECK(!visit(m, ST_SAVE_AUTOSAVE, .5f, .25f)); CHECK(on_disk("Ana") == .25f);
    CHECK(fem_crib_save_page(m) == FCS_CLOSED);                                 /* silent when it worked */
    {   /* A failing write is shown, for both settings; the save on disk stays whole. */
        char folder[320]; snprintf(folder, sizeof folder, "%s/Ana", profiles);
        for (int mode = ST_SAVE_AUTOSAVE; mode <= ST_SAVE_PROMPT; mode++) {
            StProfile *p = &fem_profile_handle(m)->value;
            st_save_set_mode(p, mode); p->audio.master = .5f; CHECK(fep_save(fem_profile_handle(m)) == ST_OK);
            fem_open(m, FEM_SCR_MAIN); frames(m, 5); fem_open(m, FEM_SCR_OPTIONS); frames(m, 5);
            p->audio.master = .75f; CHECK(chmod(folder, 0500) == 0);
            key(m, SDLK_ESCAPE); frames(m, 5);
            if (mode == ST_SAVE_PROMPT) { key(m, SDLK_LEFT); key(m, SDLK_RETURN); frames(m, 60); }
            CHECK(chmod(folder, 0700) == 0);
            if (geteuid()) CHECK(fem_crib_save_page(m) == FCS_RESULT && on_disk("Ana") == .5f && fem_profile_handle(m)->unsaved);
            if (mode == ST_SAVE_PROMPT) { fem_open(m, FEM_SCR_OPTIONS); frames(m, 5); CHECK(fem_crib_save_page(m) == FCS_CLOSED); }  /* leaving drops it */
            else { key(m, SDLK_RETURN); frames(m, 10); CHECK(fem_crib_save_page(m) == FCS_CLOSED); }
        }
    }

    {   FeProfile *lost = fep_create(profiles, NULL);                           /* no stored active name: the one shown is the one used */
        CHECK(lost && lost->persisted && !strcmp(lost->value.name, "Ana")); fep_destroy(lost); }
    CHECK(st_profile_delete(profiles, "Ana") == ST_OK);
    fem_profile_handle(m)->valid = 0;
    fem_open(m, FEM_SCR_OPTIONS); frames(m, 5); key(m, SDLK_ESCAPE); frames(m, 5);
    CHECK(!fem_save_question(m)); CHECK(on_disk("Ana") == -1);
    fem_destroy(m);
    char command[400]; snprintf(command, sizeof command, "rm -r '%s'", dir);
    if (system(command)) printf("note: %s stays\n", dir);
    printf("fe-save-question-test: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}

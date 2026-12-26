/* The retail boot Save/Load dialog ("Would you like to create a new profile?"):
 * shown over the first Main only when no profile exists on disk; No leaves Main
 * with no profile; Yes enters the Create flow. HOME is a throwaway directory. */
#include "fe_menu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int checks, fails;
#define CK(x) do {checks++; if(!(x)){fails++;fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);}}while(0)

static void key(FeMenu *m, int code) {
    SDL_Event e; memset(&e, 0, sizeof e);
    e.type = SDL_KEYDOWN; e.key.keysym.sym = code;
    fem_event(m, &e, NULL);
    fem_update(m, .04f);
}
static void pump(FeMenu *m, int n) { for (int i = 0; i < n; i++) fem_update(m, .04f); }

int main(void) {
    SDL_Init(SDL_INIT_TIMER);
    char home[256], sub[300];
    snprintf(home, sizeof home, "/tmp/fe_boot_prompt_%d", (int)getpid());
    snprintf(sub, sizeof sub, "%s/.config", home);    mkdir(home, 0700); mkdir(sub, 0700);
    snprintf(sub, sizeof sub, "%s/.local", home);     mkdir(sub, 0700);
    snprintf(sub, sizeof sub, "%s/.local/share", home); mkdir(sub, 0700);
    setenv("HOME", home, 1);
    unsetenv("XDG_CONFIG_HOME"); unsetenv("XDG_DATA_HOME");

    /* No profile: the dialog opens; No (the default) answers it and leaves no profile. */
    FeMenu *m = fem_create("/missing", NULL, 0);
    CK(m != NULL); if (!m) return 1;
    FeProfile *pf = fem_profile_handle(m);
    CK(pf && pf->count == 0);
    fem_open(m, FEM_SCR_MAIN);
    CK(fem_boot_profile_prompt(m) == 1);
    CK(fem_boot_prompt_open(m));
    CK(!pf->valid);                       /* no default profile stands in */
    pump(m, 3);
    CK(fem_boot_prompt_open(m));
    key(m, SDLK_RETURN);                  /* focus starts on No */
    pump(m, 30);
    CK(!fem_boot_prompt_open(m));
    CK(fem_screen(m) == FEM_SCR_MAIN);
    CK(pf->count == 0 && !pf->valid);
    /* The showroom remains visible without a profile. */
    CK(fem_showroom_car_ready(m, "MIATA"));
    fem_open(m, FEM_SCR_QR_MODE);  CK(fem_showroom_car_ready(m, "MIATA"));
    fem_open(m, FEM_SCR_QR_TRACK); CK(fem_showroom_car_ready(m, "MIATA"));
    fem_open(m, FEM_SCR_QR_OPTIONS); CK(fem_showroom_car_ready(m, "MIATA"));
    fem_open(m, FEM_SCR_OPTIONS); CK(fem_showroom_car_ready(m, "MIATA"));
    fem_open(m, FEM_SCR_PROFILE); CK(fem_showroom_car_ready(m, "MIATA"));
    CK(fem_boot_profile_prompt(m) == 0);  /* once per run */
    fem_destroy(m);

    /* The same question over the title: No stays on the title until the host opens Main. */
    m = fem_create("/missing", NULL, 0);
    CK(m != NULL); if (!m) return 1;
    CK(fem_boot_title_prompt(m) == 1);
    CK(fem_screen(m) == FEM_SCR_TITLE && !fem_uses_showroom(m));
    key(m, SDLK_RETURN); pump(m, 30);
    CK(!fem_boot_prompt_open(m) && fem_screen(m) == FEM_SCR_TITLE);
    fem_boot_profile_resume(m);
    CK(fem_screen(m) == FEM_SCR_TITLE);
    fem_destroy(m);

    /* Yes on the title: the Create flow waits for the resume (no visuals here, so it lands on Main). */
    m = fem_create("/missing", NULL, 0);
    CK(m != NULL); if (!m) return 1;
    CK(fem_boot_title_prompt(m) == 1);
    key(m, SDLK_LEFT); key(m, SDLK_RETURN); pump(m, 30);
    CK(!fem_boot_prompt_open(m) && fem_screen(m) == FEM_SCR_TITLE);
    fem_open(m, FEM_SCR_MAIN);
    fem_boot_profile_resume(m);
    CK(fem_screen(m) == FEM_SCR_MAIN);
    fem_destroy(m);

    /* Profile present: no dialog (existing behaviour kept). */
    {
        StRegStore reg; memset(&reg, 0, sizeof reg);
        CK(st_reg_open_default(&reg) == ST_OK);
        FeProfile *seed = fep_create(NULL, &reg);
        CK(seed && fep_new(seed, "RACER1") == ST_OK);
        st_reg_close(&reg); fep_destroy(seed);
    }
    m = fem_create("/missing", NULL, 0);
    CK(m != NULL); if (!m) return 1;
    fem_open(m, FEM_SCR_MAIN);
    CK(fem_boot_profile_prompt(m) == 0);
    CK(!fem_boot_prompt_open(m));
    CK(fem_showroom_car_ready(m, "MIATA"));
    fem_destroy(m);

    printf("fe_boot_prompt_test: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}

/* Task AT screenshot tool (not a gate test): renders three real-art screens with retail data
 * into an output directory:
 *   1. sponsor choice page with the brand icon bound (the item-1 panel),
 *   2. sponsor reward ("signed") page without the grey stair blocks (item 2),
 *   3. the profile manager's retail three-button Delete question (item 3).
 * Drives FeMenu exactly like fe_m2_check.c does (offscreen GL, fem_update/fem_draw). */
#include "rhi_gl.h"
#include <png.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "fe_menu.h"
#include "fe_sponsor.h"
#include "game_catalog.h"
#include <assert.h>

static const char *dir;
static int W = 1280, H = 720;

static void save(const char *path, int w, int h) {
    unsigned char *px = malloc((size_t)w * h * 3);
    if (!px || rhi_read_pixels(0, 0, w, h, RHI_READ_RGB8, px, 0) != RHI_OK) { free(px); printf("read failed\n"); return; }
    FILE *f = fopen(path, "wb");
    png_structp p = png_create_write_struct(PNG_LIBPNG_VER_STRING, 0, 0, 0);
    png_infop i = png_create_info_struct(p);
    png_init_io(p, f);
    png_set_IHDR(p, i, w, h, 8, PNG_COLOR_TYPE_RGB, 0, 0, 0);
    png_write_info(p, i);
    for (int y = 0; y < h; y++) png_write_row(p, px + (size_t)y * w * 3);
    png_write_end(p, i);
    png_destroy_write_struct(&p, &i);
    fclose(f); free(px);
    printf("wrote %s\n", path);
}
static void key(FeMenu *m, SDL_Keycode k) {
    SDL_Event e; memset(&e, 0, sizeof e);
    e.type = SDL_KEYDOWN; e.key.keysym.sym = k;
    fem_event(m, &e, NULL);
}
static FemRequest frames(FeMenu *m, int n, const char *png) {
    FemRequest r = {0};
    for (int k = 0; k < n; k++) {
        FemRequest q = fem_update(m, 1.0f / 30);
        if (q.kind) r = q;
        rhi_frame_begin(NULL);
        static const float black[4] = {0, 0, 0, 1};
        rhi_cmd_clear_main(black, 1);
        fem_draw(m, W, H);
        if (png && k == n - 1) { char p[600]; snprintf(p, sizeof p, "%s/%s", dir, png); save(p, W, H); }
        rhi_frame_end();
    }
    return r;
}

/* The sponsor screens need a CareerState view of the offers; FeMenu owns the sponsor page and
 * fills it through fem_set_career. The offers populate only when a career is loaded, so this
 * tool opens the pages that are reachable from an empty profile state as-is: page 1/2 render
 * with whatever offers exist; the choice/reward art still draws and the stair-block hide and
 * logo bind run in fsp_sync regardless of the offer count. */
static int hook_noop(FeMenu *m, const char *name) { (void)m; (void)name; return 0; }   /* keep the item-3 dialog visible: 0 = the host declines, the manager stays */

int main(int argc, char **argv) {
    if (argc != 3) { fprintf(stderr, "usage: fe_at_shots DATA OUTPUT_DIR\n"); return 2; }
    dir = argv[2];
    mkdir(dir, 0777);
    SDL_Init(SDL_INIT_VIDEO);
    rhi_prepare_window(RHI_BACKEND_DEFAULT);
    SDL_Window *win = SDL_CreateWindow("at shots", 0, 0, W, H, rhi_window_flags(RHI_BACKEND_DEFAULT) | SDL_WINDOW_HIDDEN);
    RhiDeviceDesc dev = { RHI_BACKEND_DEFAULT, 0, win };
    if (rhi_device_create(&dev) != RHI_OK) { printf("rhi fail\n"); return 1; }
    static GameCatalog cat;
    char storage[1024], config[1100], profiles[1100];
    snprintf(storage, sizeof storage, "%s/state.XXXXXX", dir); assert(mkdtemp(storage));
    snprintf(config, sizeof config, "%s/settings.ini", storage);
    snprintf(profiles, sizeof profiles, "%s/profiles", storage);

    FeMenu *m = fem_create(argv[1], &cat, 1); assert(m);
    assert(fem_set_storage(m, config, profiles) == ST_OK);
    fem_set_profile_delete(m, hook_noop);

    /* Item 3: profile manager -> Delete row -> the retail three-button question. Seed a profile
     * INSIDE the menu's own storage (the same root fem_set_storage set) so the manager lists it.
     * fep_new writes <root>/<NAME>; uppercase keeps the retail eight-char display name. */
    {
        StRegStore reg;
        memset(&reg, 0, sizeof reg);
        assert(st_reg_open_default(&reg) == ST_OK);
        FeProfile *seed = fep_create(profiles, &reg);
        assert(seed && fep_new(seed, "OPENUG2") == ST_OK);
        st_reg_close(&reg);
        fep_destroy(seed);
    }
    fem_open(m, FEM_SCR_MAIN); frames(m, 30, NULL);
    key(m, SDLK_RIGHT); frames(m, 15, NULL);        /* one step off the landing row */
    key(m, SDLK_LEFT); frames(m, 15, NULL);         /* back to it: no row is skipped on the way */
    key(m, SDLK_RIGHT); frames(m, 15, NULL);
    key(m, SDLK_RETURN); frames(m, 40, NULL);
    if (fem_screen(m) != FEM_SCR_PROFILE) {          /* fall back to a direct open */
        fem_open(m, FEM_SCR_PROFILE); frames(m, 40, NULL);
    }
    assert(fem_screen(m) == FEM_SCR_PROFILE);
    key(m, SDLK_RIGHT); frames(m, 10, NULL);        /* list -> actions */
    key(m, SDLK_RIGHT); frames(m, 10, NULL);
    key(m, SDLK_RIGHT); frames(m, 10, NULL);        /* Delete row */
    key(m, SDLK_RETURN);                             /* the question opens */
    int armed = 0;
    for (int i = 0; i < 8 && !armed; i++) { fem_update(m, 1.0f / 30); armed = fem_profile_delete_question(m); }
    assert(armed);                                   /* the question is up and owns input */
    frames(m, 3, "profile-delete-dialog.png");       /* fem_draw is self-sufficient (see fe_m2_check.c); GD_EXIT_MS only counts after an answer, so the sheet is still up */
    key(m, SDLK_ESCAPE);                             /* back out so nothing deletes */
    for (int i = 0; i < 10 && fem_profile_delete_question(m); i++) frames(m, 2, NULL);

    /* Items 1 and 2 need the sponsor pages, which only exist inside a live career; drive the
     * retail popup -> choice -> reward sequence directly with the loaded catalogue data so the
     * same bind/sync code runs with the art loaded. */
    {
        static CareerData cd;
        CareerState st;
        memset(&cd, 0, sizeof cd);
        memset(&st, 0, sizeof st);
        if (cd_load(&cd, argv[1]) && cd.nsponsor) {
            st.started = 1;
            st.stage = cd.stage[2].index;              /* stage 2: five contracts */
            st.rep = 100000; st.entered = 1;           /* comfortably over every threshold */
            st.bank = 25000;
            fem_open_sponsor(m, &cd, &st);
            frames(m, 45, "sponsor-popup.png");      /* page 0: the "Select a sponsor!" popup */
            key(m, SDLK_RETURN);                     /* -> choice page (brand icon bound here) */
            for (int i = 0; i < 10 && fem_sponsor_page(m) != 1; i++) frames(m, 2, NULL);
            assert(fem_sponsor_page(m) == 1);
            frames(m, 45, "sponsor-choice.png");
            fem_sponsor_signed(m, st.bank + 1275);   /* the host's signing credit lands -> reward page */
            for (int i = 0; i < 10 && fem_sponsor_page(m) != 2; i++) frames(m, 2, NULL);
            assert(fem_sponsor_page(m) == 2);
            frames(m, 45, "sponsor-signed.png");
        } else printf("career data unavailable for sponsor shots\n");
    }

    fem_destroy(m);
    rhi_device_destroy();
    puts("fe_at_shots: done");
    return 0;
}

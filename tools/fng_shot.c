/* Draws one menu package as authored: fng_shot DATA PACKAGE.fng OUT.ppm. Needs the player's own game files. */
#include "gui_view.h"
#include "rhi_gl.h"
#include "ugui/ugui_gl.h"
#include "ugui/ugui_ui.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
int main(int n, char **v) {
    enum { W = 1280, H = 960 };
    if (n != 4) { fprintf(stderr, "usage: fng_shot DATA PACKAGE.fng OUT.ppm\n"); return 2; }
    SDL_Init(SDL_INIT_VIDEO); rhi_prepare_window(RHI_BACKEND_DEFAULT);
    SDL_Window *win = SDL_CreateWindow("fng", 0, 0, W, H, rhi_window_flags(RHI_BACKEND_DEFAULT) | SDL_WINDOW_HIDDEN);
    RhiDeviceDesc dev = {RHI_BACKEND_DEFAULT, 0, win};
    if (rhi_device_create(&dev) != RHI_OK) return 1;
    static UgAssets a; static GvScreen s; static UgCanvas cv; static UgCtx ui; UgSkin skin; char status[256] = "";
    a.main_face = -1;
    if (!ug_assets_open(&a, v[1], NULL, status, sizeof status)) { printf("%s\n", status); return 1; }
    ug_skin_resolve(&skin, &a); ug_cv_init(&cv); ug_ctx_init(&ui);
    UgGL *gl = ug_gl_create(); ug_gl_set_texlib(gl, &a.tex);
    if (!gv_screen_load(&s, &a, v[2])) { printf("%s\n", s.status); return 1; }
    for (int i = 0; i < 90; i++) gv_screen_update(&s, 16.7f);
    ug_text_set_face(ug_assets_main_face(&a)); ug_kit_set_skin(&skin); ug_cv_clear(&cv);
    printf("%s draw=%d %s\n", v[2], gv_screen_draw(&s, &ui, &cv), s.status);
    static const char *const word[] = {"Highlight", "UnHighlight", "Hide", "Show", "Ready", "Not Ready", "Blink", "Init", "FadeIn", "FadeOut", "Grey", "Locked", "Unlocked"};
    for (int i = 0; i < s.scene.n; i++) if (s.scene.nodes[i].obj->nscripts) {
        printf("%3d %08x", i, s.scene.nodes[i].obj->name_hash);
        for (int k = 0; k < s.scene.nodes[i].obj->nscripts; k++) {
            uint32_t h = s.scene.nodes[i].obj->scripts[k].id; int w = 0;
            while (w < 13 && ug_hash_upper(word[w]) != h) w++;
            if (w < 13) printf(" %s", word[w]); else printf(" %08x", h);
        }
        printf("\n");
    }
    rhi_frame_begin(NULL); rhi_cmd_clear_main((float[4]){.1f, .12f, .15f, 1}, 1);
    ug_gl_render_overlay(gl, &cv, W, H);
    unsigned char *px = malloc(W * H * 3); FILE *f = fopen(v[3], "wb");
    if (!px || !f || rhi_read_pixels(0, 0, W, H, RHI_READ_RGB8, px, 0) != RHI_OK) return 1;
    fprintf(f, "P6 %d %d 255\n", W, H); fwrite(px, 3, W * H, f); fclose(f);
    rhi_frame_end();
    return 0;
}

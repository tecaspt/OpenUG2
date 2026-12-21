/* Fixed retail frontend capture for backend comparisons. */
#include "rhi.h"
#include "fe_menu.h"
#include "game_catalog.h"
#include <SDL.h>
#include <png.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    enum { W = 960, H = 720 };
    if (argc != 3) { fprintf(stderr, "usage: %s DATA OUTPUT.png\n", argv[0]); return 2; }
    if (SDL_Init(SDL_INIT_VIDEO) || rhi_prepare_window(RHI_BACKEND_DEFAULT) != RHI_OK) return 77;
    Uint32 flags = rhi_window_flags(RHI_BACKEND_DEFAULT) | SDL_WINDOW_HIDDEN;
#ifdef N2_VULKAN
    flags &= ~(Uint32)SDL_WINDOW_VULKAN;
#endif
    SDL_Window *win = SDL_CreateWindow("menu capture", 0, 0, W, H, flags);
    if (!win) { SDL_Quit(); return 77; }
    RhiDeviceDesc dev = { RHI_BACKEND_DEFAULT, 0, win };
    if (rhi_device_create(&dev) != RHI_OK) { SDL_DestroyWindow(win); SDL_Quit(); return 77; }
    static GameCatalog cat;
    for (int k = 1; k <= 6; k++) { cat.ev[cat.nev].id = 4000 + k; cat.ev[cat.nev].kind = k; strcpy(cat.ev[cat.nev].region, "RB"); cat.nev++; }
    strcpy(cat.region[0].stem, "RB"); strcpy(cat.region[0].track, "STREAML4RB"); cat.nregion = 1;
    cat.ev[0].id = 4011; cat.ev[0].name_key = ug_hash_upper("TRACK_NAME_4011"); cat.ev[0].length_m = 1300; cat.ev[0].allows_reverse = 1;
    FeMenu *menu = fem_create(argv[1], &cat, 1);
    unsigned char *pixels = malloc((size_t)W * H * 3);
    int ok = menu && pixels;
    if (ok) {
        fem_set_current(menu, "MIATA", "STREAML4RA"); fem_open(menu, FEM_SCR_QR_TRACK);
        for (int k = 0; k < 60 && ok; k++) {
            fem_update(menu, 1.0f / 30);
            ok = rhi_frame_begin(NULL) == RHI_OK;
            const float black[4] = {0, 0, 0, 1};
            if (ok) ok = rhi_cmd_clear_main(black, 1) == RHI_OK;
            if (ok) fem_draw(menu, W, H);
            if (ok && k == 59) ok = fem_visual_available(menu) && rhi_read_pixels(0, 0, W, H, RHI_READ_RGB8, pixels, 0) == RHI_OK;
            if (ok) rhi_frame_end();
        }
    }
    if (ok) {
        FILE *f = fopen(argv[2], "wb");
        png_image img = {0}; img.version = PNG_IMAGE_VERSION; img.width = W; img.height = H; img.format = PNG_FORMAT_RGB;
        ok = f && png_image_write_to_stdio(&img, f, 0, pixels, -W * 3, NULL);
        if (f && fclose(f)) ok = 0;
    }
    if (!ok) fprintf(stderr, "menu capture failed\n");
    free(pixels); if (menu) fem_destroy(menu); rhi_device_destroy(); SDL_DestroyWindow(win); SDL_Quit();
    return ok ? 0 : 1;
}

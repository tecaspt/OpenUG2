/* Task AT2 item-3 probe (manual evidence, not a gate): does the "3 Circuit
 * Races" line sit on the lower edge of its row box because of our draw math or
 * because of the authored layout? Opens the sponsor reward page through the
 * same real FeMenu path fe_at_shots uses, dumps the races text node and the
 * row frame nodes with window rects through the same projection ug_scene_draw
 * uses, renders sponsor-row-probe.png, and lists bright text rows under the
 * races column. It includes src/fe_menu.c directly for private struct access. */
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
#include "../src/fe_menu.c"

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

/* Window rect of a node quad through the SAME projection the renderer uses.
 * For the sponsor screens (fem_draw) every quad reaches the canvas through
 * ug_scene_draw, i.e. ug_cv_rect/ug_cv_image with a+200/a+300 offsets, and
 * ug_gl_render_overlay maps virtual (wx,wy) to window pixels
 *      x = (win_w - 640*scale)/2 + wx*scale,  y = (win_h - 480*scale)/2 - wy*scale
 * (ugui_gl.c render_canvas: proj = diag(2*scale/win_w, -2*scale/win_h) applied
 * to virtual coords; the offsets are ug_view_fit's letterbox origin). At
 * 1280x720 (scale 1.5, origin 40,60) that is x = 40 + wx*1.5, y = 60 - wy*1.5
 * for world coords, and for size-bearing quads the corners below - the +200/+300
 * offsets apply to positions only, never to the size spans. Pixel probes on the
 * signed page confirmed it: the URL label world (16,-29) maps to x 544 and its
 * ink starts at x 523..547 (italic overhang), and the races text at (16,60)
 * draws band rows 247..270 with center y 270 = 60-60*1.5+... exactly. */
static void window_rect(UgScene *sc, int i, float out[4]) {
    UgNode *n = &sc->nodes[i];
    float w = n->props.w[UG_P_SIZE], h = n->props.w[UG_P_SIZE + 1];
    UgView v = ug_view_fit(W, H);
    float corners[4][2] = {{0,0},{w,0},{w,h},{0,h}};
    float minx=1e9f,miny=1e9f,maxx=-1e9f,maxy=-1e9f;
    for (int k=0;k<4;k++) {
        float x = n->wa*corners[k][0] + n->wc*corners[k][1] + n->we;
        float y = n->wb*corners[k][0] + n->wd*corners[k][1] + n->wf;
        if (x<minx)minx=x; if (x>maxx)maxx=x;
        if (y<miny)miny=y; if (y>maxy)maxy=y;
    }
    out[0] = v.x0 + (minx + 320.0f) * v.scale;
    out[1] = v.y0 + (240.0f - maxy) * v.scale;
    out[2] = v.x0 + (maxx + 320.0f) * v.scale;
    out[3] = v.y0 + (240.0f - miny) * v.scale;
}

static void frames(FeMenu *m, int n) {
    for (int k = 0; k < n; k++) {
        fem_update(m, 1.0f / 30);
        rhi_frame_begin(NULL);
        static const float black[4] = {0, 0, 0, 1};
        rhi_cmd_clear_main(black, 1);
        fem_draw(m, W, H);
        rhi_frame_end();
    }
}

static void dump(UgScene *sc, int i, const char *tag) {
    UgNode *n = &sc->nodes[i];
    float r[4];
    window_rect(sc, i, r);
    const char *txt = n->text_override ? n->text_override
                    : (n->obj->text ? n->obj->text : "");
    printf("%s: guid=0x%x authored pos=(%.1f %.1f) size=(%.1f %.1f) world=(%.1f %.1f) "
           "justify=%.0f app_hidden=%d text='%s' rect x %.0f..%.0f y %.0f..%.0f\n",
           tag, n->obj->guid, n->obj->pos[0], n->obj->pos[1], n->props.w[UG_P_SIZE],
           n->props.w[UG_P_SIZE + 1], n->we, n->wf, (float)n->obj->justify,
           n->app_hidden, txt, r[0], r[2], r[1], r[3]);
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: at_row_probe DATA OUT_DIR\n"); return 2; }
    const char *dir = argv[2];
    mkdir(dir, 0777);
    SDL_Init(SDL_INIT_VIDEO);
    rhi_prepare_window(RHI_BACKEND_DEFAULT);
    SDL_Window *win = SDL_CreateWindow("at row probe", 0, 0, W, H, rhi_window_flags(RHI_BACKEND_DEFAULT) | SDL_WINDOW_HIDDEN);
    RhiDeviceDesc dev = { RHI_BACKEND_DEFAULT, 0, win };
    if (rhi_device_create(&dev) != RHI_OK) { printf("rhi fail\n"); return 1; }
    static GameCatalog cat;
    char storage[1024], config[1100], profiles[1100];
    snprintf(storage, sizeof storage, "%s/state.XXXXXX", dir); assert(mkdtemp(storage));
    snprintf(config, sizeof config, "%s/settings.ini", storage);
    snprintf(profiles, sizeof profiles, "%s/profiles", storage);

    FeMenu *m = fem_create(argv[1], &cat, 1); assert(m);
    assert(fem_set_storage(m, config, profiles) == ST_OK);

    static CareerData cd;
    CareerState st;
    memset(&cd, 0, sizeof cd);
    memset(&st, 0, sizeof st);
    if (!cd_load(&cd, argv[1]) || !cd.nsponsor) { puts("career data unavailable"); return 1; }
    st.started = 1;
    st.stage = cd.stage[2].index;
    st.rep = 100000; st.entered = 1;
    st.bank = 25000;
    fem_open_sponsor(m, &cd, &st);
    frames(m, 45);
    { SDL_Event e; memset(&e, 0, sizeof e); e.type = SDL_KEYDOWN; e.key.keysym.sym = SDLK_RETURN; fem_event(m, &e, NULL); }
    for (int i = 0; i < 10 && fem_sponsor_page(m) != 1; i++) frames(m, 2);
    assert(fem_sponsor_page(m) == 1);
    fem_sponsor_signed(m, st.bank + 1275);
    for (int i = 0; i < 10 && fem_sponsor_page(m) != 2; i++) frames(m, 2);
    assert(fem_sponsor_page(m) == 2);
    frames(m, 45);

    /* fem_destroy frees the views; reopen the package exactly as the live page-2
       view was built (fsp_bind with the in-game assets) to dump node geometry. */
    /* The scene behind the live page-2 view is fe_menu's private m->scr; dump it
       before teardown. */
    UgScene *sc = &m->scr.scene;
    printf("page=%d loaded=%d nodes=%d pkg='%s'\n", fem_sponsor_page(m), m->scr.loaded, sc->n, m->scr.name);
    for (int i = 0; i < sc->n; i++) {           /* full census with window rects */
        char t[64];
        snprintf(t, sizeof t, "census %3d", i);
        dump(sc, i, t);
    }
    static const unsigned want[] = {0x4b7ead10u, 0x4335c029u, 0x4335c02du, 0x4335c02cu, 0xf13cef3fu, 0x195d8d22u};
    for (unsigned k = 0; k < sizeof want / sizeof want[0]; k++) {
        char tag[48];
        snprintf(tag, sizeof tag, "node 0x%x", want[k]);
        for (int i = 0; i < sc->n; i++)
            if (sc->nodes[i].obj->guid == want[k]) {
                dump(sc, i, tag);
                if (sc->nodes[i].parent >= 0) dump(sc, sc->nodes[i].parent, "  parent");
            }
    }

    char path[600];
    snprintf(path, sizeof path, "%s/sponsor-row-probe.png", dir);
    rhi_frame_begin(NULL);   /* rhi_read_pixels is only legal mid-frame */
    save(path, W, H);
    rhi_frame_end();

    /* bright rows down the races column (x 560..780 window px) */
    unsigned char *px = malloc((size_t)W * H * 3);
    rhi_frame_begin(NULL);
    int read_ok = rhi_read_pixels(0, 0, W, H, RHI_READ_RGB8, px, 0) == RHI_OK;
    rhi_frame_end();
    if (read_ok) {
        int bright[1024] = {0};
        for (int y = 0; y < H; y++)
            for (int x = 560; x < 780; x++) {
                const unsigned char *p = px + 3 * ((size_t)y * W + x);
                if (p[0] > 190 && p[1] > 190 && p[2] > 190) bright[y]++;
            }
        printf("bright(>190) rows in x 560..780:\n");
        for (int run = 0, y = 0; y < H; y++) {
            if (bright[y] >= 3 && !run) run = y + 1;
            if (bright[y] < 3 && run) { printf("  rows %d..%d\n", run, y); run = 0; }
        }
    }
    free(px);
    fem_destroy(m);
    puts("at_row_probe: done");
    return 0;
}

/* Task AT2 diagnostic probe (fix 1). Not a gate test:
 * RND=0: loads UI_Sponsorship_new.fng through the same path the game uses, runs the real
 *        fsp_sync, prints per-frame node state (identity, parent chain, world pos, alpha,
 *        tex_override) and texture stats.
 * RND=1: renders the choice page with the real FeMenu path and saves
 *        choice-default.png / choice-white-forced.png / choice-hidden.png for pixel proof.
 * RND=2: force experiments on the local screen only. */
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

/* The probe reads FeMenu's private screen (struct FeMenu lives in fe_menu.c); it links
 * the same translation units SCREENS_TEST_SRC uses, so the fields are visible here. */
#include "../src/fe_menu.c"

static int W = 1280, H = 720;
static const char *outdir;
static int mode;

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

/* RGBA8 source pixels -> RGB PNG, alpha composited over black (for texture dumps) */
static void save_rgba(const char *path, int w, int h, const unsigned char *rgba) {
    unsigned char *px = malloc((size_t)w * h * 3);
    for (int i = 0; i < w * h; i++)
        for (int ch = 0; ch < 3; ch++)
            px[i*3+ch] = (unsigned char)((rgba[i*4+ch] * rgba[i*4+3] + 127) / 255);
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

static void dump_node(UgScene *sc, int i, const char *tag) {
    UgNode *n = &sc->nodes[i];
    const UgFngObject *o = n->obj;
    const char *res = "";
    if (o->res_index >= 0 && o->res_index < sc->pk->nres) res = sc->pk->res[o->res_index].name;
    printf("%s node idx=%d guid=0x%x name=0x%x type=%u parent_idx=%d res='%s'\n",
           tag, i, o->guid, o->name_hash, o->type, n->parent, res);
    printf("%s   authored pos=(%.1f %.1f %.1f) size=(%.1f %.1f) color=(%u %u %u %u) flags=0x%x\n",
           tag, o->pos[0], o->pos[1], o->pos[2], o->size[0], o->size[1],
           (unsigned)o->color.r, (unsigned)o->color.g, (unsigned)o->color.b, (unsigned)o->color.a, o->flags);
    printf("%s   props color=(%.0f %.0f %.0f %.0f) pos=(%.2f %.2f %.2f)\n",
           tag, n->props.w[0], n->props.w[1], n->props.w[2], n->props.w[3],
           n->props.w[UG_P_POS], n->props.w[UG_P_POS + 1], n->props.w[UG_P_POS + 2]);
    printf("%s   world e,f=(%.2f %.2f) wz=%.2f wcolor=(%d %d %d %d) visible=%d app_hidden=%d tex=%d tex_override=%d untextured=%d script_id=0x%x\n",
           tag, n->we, n->wf, n->wz, n->wcolor.r, n->wcolor.g, n->wcolor.b, n->wcolor.a,
           n->visible, n->app_hidden, n->tex, n->tex_override, n->untextured,
           ug_scene_script_id(sc, i));
}

/* walk the parent chain, dumping each ancestor */
static void dump_chain(UgScene *sc, int i, const char *tag) {
    int guard = 0;
    while (i >= 0 && guard++ < 16) {
        dump_node(sc, i, tag);
        i = sc->nodes[i].parent;
    }
}

/* window rect of a node quad, through the same projection ug_scene_draw uses */
static void window_rect(UgScene *sc, int i, float out[4]) {
    UgNode *n = &sc->nodes[i];
    float w = n->props.w[UG_P_SIZE], h = n->props.w[UG_P_SIZE + 1];
    /* ug_scene_draw: rect (0,0,w,h) in node-local space transformed by (wa..wf);
       then ug_view_fit scale + centre offset; virtual origin at screen centre. */
    UgView v = ug_view_fit(W, H);
    float corners[4][2] = {{0,0},{w,0},{w,h},{0,h}};
    float minx=1e9f,miny=1e9f,maxx=-1e9f,maxy=-1e9f;
    for (int k=0;k<4;k++) {
        float x = n->wa*corners[k][0] + n->wc*corners[k][1] + n->we;
        float y = n->wb*corners[k][0] + n->wd*corners[k][1] + n->wf;
        if (x<minx)minx=x; if (x>maxx)maxx=x;
        if (y<miny)miny=y; if (y>maxy)maxy=y;
    }
    /* The virtual field maps into the viewport with +y DOWN (ugui_gl.c: proj[5] = -2/UG_SCREEN_H,
       viewport bottom = win_h - v.y0 - v.h), so a larger virtual y is a SMALLER window y:
       out = (wx, wy_top, wx+w, wy_bottom) in window pixels. */
    out[0] = v.x0 + (minx + 320.0f) * v.scale;
    out[1] = v.y0 + (240.0f - maxy) * v.scale;
    out[2] = v.x0 + (maxx + 320.0f) * v.scale;
    out[3] = v.y0 + (240.0f - miny) * v.scale;
}

static void frame_step(FeMenu *m, int n) {
    for (int k = 0; k < n; k++) {
        fem_update(m, 1.0f / 30);
        rhi_frame_begin(NULL);
        static const float black[4] = {0, 0, 0, 1};
        rhi_cmd_clear_main(black, 1);
        fem_draw(m, W, H);
        rhi_frame_end();
    }
}

int main(int argc, char **argv) {
    if (argc < 3 || argc > 4) { fprintf(stderr, "usage: at_logo_probe DATA OUT_DIR [MODE]\n"); return 2; }
    const char *dir = argv[2];
    mode = argc > 3 ? atoi(argv[3]) : 0;
    outdir = dir;
    mkdir(dir, 0777);
    SDL_Init(SDL_INIT_VIDEO);
    rhi_prepare_window(RHI_BACKEND_DEFAULT);
    SDL_Window *win = SDL_CreateWindow("at logo probe", 0, 0, W, H, rhi_window_flags(RHI_BACKEND_DEFAULT) | SDL_WINDOW_HIDDEN);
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
    frame_step(m, 45);                       /* popup */

    /* the sponsor name we will bind: same inputs select the same offers */
    FeSponsor q;
    fsp_open(&q, &cd, &st);
    printf("offers=%d sel=%d sponsor name=%s\n", q.n, q.sel, q.offer[q.sel].name);

    /* open the choice page exactly as fe_at_shots does */
    { SDL_Event e; memset(&e,0,sizeof e); e.type=SDL_KEYDOWN; e.key.keysym.sym=SDLK_RETURN; fem_event(m,&e,NULL); }
    for (int i = 0; i < 10 && fem_sponsor_page(m) != 1; i++) frame_step(m, 2);
    assert(fem_sponsor_page(m) == 1);

    /* fe_menu keeps the sponsor page as its private model; fem_open_sponsor copies the
       offers into it. Read the sponsor name from a duplicate opened the same way (same
       cd/st inputs select the same offers), then inspect a local screen bound from the
       in-game set exactly as build_screen does. */
    UgAssets in; char err[256];
    assert(ug_assets_open_ingame(&in, argv[1], NULL, err, sizeof err));

    if (mode == 3) {
        /* Decode the sponsor's DECAL_ICON_<NAME> texture from the in-game set straight to
         * PNGs (composited + raw alpha mask) for the source-art comparison. No GL needed. */
        char key[80];
        snprintf(key, sizeof key, "DECAL_ICON_%s", q.offer[q.sel].name);
        uint32_t kh = ug_hash_upper(key);
        int idx = ug_texlib_find(&in.tex, kh);
        if (idx < 0) { printf("%s: MISSING\n", key); return 1; }
        UgTexture *t = &in.tex.t[idx];
        const uint8_t *px = ug_texlib_pixels(&in.tex, idx);
        if (!px) { printf("%s: undecodable\n", key); return 1; }
        char path[600];
        snprintf(path, sizeof path, "%s/decal-icon-%s.png", dir, q.offer[q.sel].name);
        save_rgba(path, t->w, t->h, px);
        /* alpha mask as a grey PNG through the same writer: grey = alpha */
        unsigned char *mask = malloc((size_t)t->w * t->h * 4);
        for (int i = 0; i < t->w * t->h; i++) { mask[i*4] = mask[i*4+1] = mask[i*4+2] = px[i*4+3]; mask[i*4+3] = 255; }
        snprintf(path, sizeof path, "%s/decal-icon-%s-alpha.png", dir, q.offer[q.sel].name);
        save_rgba(path, t->w, t->h, mask);
        free(mask);
        fem_destroy(m);
        ug_assets_close(&in);
        puts("at_logo_probe: done");
        return 0;
    }

    if (mode == 1) {
        /* Pixel proof through the real menu path: render the choice page (fix applied:
         * fsp_sync now makes the bound brand-icon quad opaque), print the node state and
         * its window rect, then force white (alpha 255, same value the fix writes) as the
         * upper bound for the pixel probe. */
        int logo = ug_scene_find_name(&m->scr.scene, 0xb04669e3u);
        char path[600];
        snprintf(path, sizeof path, "%s/choice-default.png", dir);
        frame_step(m, 15);
        {
            rhi_frame_begin(NULL);
            static const float black[4] = {0, 0, 0, 1};
            rhi_cmd_clear_main(black, 1);
            fem_draw(m, W, H);
            save(path, W, H);
            rhi_frame_end();
        }
        if (logo >= 0) {
            UgNode *n = &m->scr.scene.nodes[logo];
            float r[4]; window_rect(&m->scr.scene, logo, r);
            printf("MODE1 logo: tex_override=%d app_hidden=%d wcolor.a=%d world=(%.1f %.1f) rect x %.0f..%.0f y %.0f..%.0f\n",
                   n->tex_override, n->app_hidden, n->wcolor.a, n->we, n->wf, r[0], r[2], r[1], r[3]);
        } else printf("MODE1: logo node not found in the live scene!\n");
        fem_destroy(m);
        ug_assets_close(&in);
        rhi_device_destroy();
        puts("at_logo_probe: done");
        return 0;
    }

    if (mode == 2) {
        /* Render with the box force-hidden: the reference for what the page looks like
         * when the brand icon is NOT drawn, to compare against the default render. */
        int logo = ug_scene_find_name(&m->scr.scene, 0xb04669e3u);
        char path[600];
        frame_step(m, 15);
        if (logo >= 0) m->scr.scene.nodes[logo].app_hidden = 1;
        snprintf(path, sizeof path, "%s/choice-hidden.png", dir);
        rhi_frame_begin(NULL);
        static const float black[4] = {0, 0, 0, 1};
        rhi_cmd_clear_main(black, 1);
        fem_draw(m, W, H);
        save(path, W, H);
        rhi_frame_end();
        fem_destroy(m);
        ug_assets_close(&in);
        rhi_device_destroy();
        puts("at_logo_probe: done");
        return 0;
    }

    GvScreen sc2;
    memset(&sc2, 0, sizeof sc2);
    assert(gv_screen_load(&sc2, &in, "UI_Sponsorship_new.fng"));
    q.page = 1;

    if (mode == 0) {
        printf("\n== authored identity of candidate nodes in UI_Sponsorship_new.fng ==\n");
        for (int i = 0; i < sc2.scene.n; i++) {
            uint32_t nh = sc2.scene.nodes[i].obj->name_hash;
            if (nh == 0xb04669e3u || (nh >= 0x4b4e3888u && nh <= 0x4b4e388cu))
                dump_chain(&sc2.scene, i, "AUTH");
        }
        printf("\n== authored alpha census (all nodes) ==\n");
        {
            int n_img = 0, n_a0 = 0, n_a255 = 0, n_text = 0, n_text_a0 = 0, n_other = 0;
            for (int i = 0; i < sc2.scene.n; i++) {
                const UgFngObject *o = sc2.scene.nodes[i].obj;
                if (o->type == UG_OBJ_TEXT) { n_text++; if (o->color.a == 0) n_text_a0++; continue; }
                if (o->type != UG_OBJ_IMAGE && o->type != UG_OBJ_SIMPLEIMAGE) { n_other++; continue; }
                n_img++;
                if (o->color.a == 0) n_a0++;
                if (o->color.a == 255) n_a255++;
            }
            printf("AUTHORED o->color.a: images=%d alpha0=%d alpha255=%d ; text=%d alpha0=%d ; other=%d\n",
                   n_img, n_a0, n_a255, n_text, n_text_a0, n_other);
            n_img = n_a0 = n_a255 = 0;
            for (int i = 0; i < sc2.scene.n; i++) {
                const UgNode *nd = &sc2.scene.nodes[i];
                if (nd->obj->type != UG_OBJ_IMAGE && nd->obj->type != UG_OBJ_SIMPLEIMAGE) continue;
                n_img++;
                if ((int)nd->props.w[3] == 0) n_a0++;
                if ((int)nd->props.w[3] == 255) n_a255++;
            }
            printf("PARSED props[0..3]: images=%d alpha0=%d alpha255=%d\n", n_img, n_a0, n_a255);
            /* which hash names carry props alpha 0 */
            printf("props-alpha0 name hashes:");
            for (int i = 0; i < sc2.scene.n && i < 400; i++) {
                const UgNode *nd = &sc2.scene.nodes[i];
                if (nd->obj->type != UG_OBJ_IMAGE && nd->obj->type != UG_OBJ_SIMPLEIMAGE) continue;
                if ((int)nd->props.w[3] != 0) continue;
                printf(" 0x%x", nd->obj->name_hash);
            }
            printf("\n");
        }
        /* every untextured 118x59 image, wherever it lives */
        printf("\n== all untextured image nodes ~118x59 (any name) ==\n");
        for (int i = 0; i < sc2.scene.n; i++) {
            UgNode *n = &sc2.scene.nodes[i];
            const UgFngObject *o = n->obj;
            if ((o->type != UG_OBJ_IMAGE && o->type != UG_OBJ_SIMPLEIMAGE)) continue;
            if (o->res_index < 0 || o->res_index >= sc2.scene.pk->nres) continue;
            const char *res = sc2.scene.pk->res[o->res_index].name;
            if (strncmp(res, "(Untextured", 11)) continue;
            if (o->size[0] < 100 || o->size[0] > 140 || o->size[1] < 40 || o->size[1] > 80) continue;
            dump_chain(&sc2.scene, i, "UTX");
        }
    }

    printf("\n== texture lookups in the in-game set ==\n");
    {
        char key[80];
        snprintf(key, sizeof key, "DECAL_ICON_%s", q.offer[q.sel].name);
        uint32_t kh = ug_hash_upper(key);
        int idx = ug_texlib_find(&in.tex, kh);
        printf("%s key=0x%x lib idx=%d", key, kh, idx);
        if (idx >= 0) {
            UgTexture *t = &in.tex.t[idx];
            const uint8_t *px = ug_texlib_pixels(&in.tex, idx);
            printf(" name='%s' %dx%d fmt=0x%x pixels=%s\n", t->name, t->w, t->h, t->fmt, px ? "yes" : "NO");
            if (px) {
                int n_opaque = 0, n_nonblack = 0;
                unsigned long rs = 0, gs = 0, bs = 0;
                for (int i = 0; i < t->w * t->h; i++) {
                    if (px[i*4+3] > 8) n_opaque++;
                    if (px[i*4] > 16 || px[i*4+1] > 16 || px[i*4+2] > 16) n_nonblack++;
                    rs += px[i*4]; gs += px[i*4+1]; bs += px[i*4+2];
                }
                printf("   opaque=%d/%d nonblack=%d avg=(%lu %lu %lu)\n",
                       n_opaque, t->w*t->h, n_nonblack, rs/(t->w*t->h), gs/(t->w*t->h), bs/(t->w*t->h));
            }
        } else printf(" MISSING\n");
    }

    printf("\n== per-frame bind state (local duplicate of the fe_menu sponsor screen) ==\n");
    for (int f = 0; f < 10; f++) {
        int had = sc2.scene.nodes[ug_scene_find_name(&sc2.scene, 0xb04669e3u)].tex_override;
        ug_scene_update(&sc2.scene, 1000.0f/30);
        int after_update = sc2.scene.nodes[ug_scene_find_name(&sc2.scene, 0xb04669e3u)].tex_override;
        fsp_sync(&q, &sc2);
        int after_sync = sc2.scene.nodes[ug_scene_find_name(&sc2.scene, 0xb04669e3u)].tex_override;
        printf("frame %d: tex_override before=%d after ug_scene_update=%d after fsp_sync=%d\n",
               f, had, after_update, after_sync);
        if (f == 2 || f == 9) {
            int at = ug_scene_find_name(&sc2.scene, 0xb04669e3u);
            dump_chain(&sc2.scene, at, "LIVE");
            float r[4]; window_rect(&sc2.scene, at, r);
            printf("LIVE   window rect x %.0f..%.0f y %.0f..%.0f\n", r[0], r[2], r[1], r[3]);
        }
    }

    printf("\n== force experiments on the local screen ==\n");
    {
        int at = ug_scene_find_name(&sc2.scene, 0xb04669e3u);
        /* experiment: force alpha to full through app_write, and pin position to centre */
        float c[4] = {255,255,255,255};
        ug_scene_app_write(&sc2.scene, at, UG_P_COLOR, 4, c);
        printf("after forcing white opaque:\n");
        dump_node(&sc2.scene, at, "FORCE");
        for (int i = 0; i < 3; i++) ug_scene_update(&sc2.scene, 1000.0f/30);
        dump_node(&sc2.scene, at, "FORCE3");
    }

    fem_destroy(m);
    ug_assets_close(&in);
    rhi_device_destroy();
    puts("at_logo_probe: done");
    return 0;
}

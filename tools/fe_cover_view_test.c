#include "fe_magazine.h"
#include "fe_cover_store.h"
#include "fe_cover_art.h"
#include "fe_screen.h"
#include "gui_view.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif
static int checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); } } while (0)
static int node(const GvScreen *s, uint32_t guid) {
    for (int i=0;i<s->scene.n;i++) if(s->scene.nodes[i].obj->guid==guid) return i;
    return -1;
}
int main(void) {
    FeCoverArtSelection selection = {.ready = 1, .choices = {11, 0, 22, 33}, .layers = {1, 0, 2, 3}};
    CHECK(fe_cover_art_complete(&selection));
    selection.layers[2] = 0;
    CHECK(!fe_cover_art_complete(&selection));
    selection.layers[2] = -1;
    CHECK(!fe_cover_art_complete(&selection));
    selection.ready = 0;
    CHECK(!fe_cover_art_complete(&selection) && !fe_cover_art_complete(NULL));
#ifndef _WIN32
    const char *root=getenv("OPENUG2_DATA");
    if (!root || !*root) {
        printf("fe_cover_view_test: %d checks, %d failures (asset checks skipped)\n", checks, failures);
        return failures != 0;
    }
    char dir[]="build/scratch/cover-view-XXXXXX", profile[1024], path[1024];
    CHECK(mkdtemp(dir)!=NULL); snprintf(profile,sizeof profile,"%s/Driver",dir); CHECK(mkdir(profile,0700)==0);
    uint8_t *image=malloc(FE_COVER_BYTES); CHECK(image!=NULL);
    if(!image) return 1;
    memset(image,73,FE_COVER_BYTES);
    CrAward mag={CR_AWARD_MAGAZINE,0}, dvd={CR_AWARD_DVD,0};
    CHECK(fe_cover_write(dir,"Driver",mag,image)); CHECK(fe_cover_write(dir,"Driver",dvd,image));
    static UgAssets assets; char message[256];
    CHECK(ug_assets_open(&assets,root,NULL,message,sizeof message));
    static CareerState cs; CareerData *cd=calloc(1,sizeof *cd); FeMagazine s; GvScreen scr={0};
    CHECK(cd!=NULL); cs.mag_mask=1; cs.dvd_mask=1;
    if(cd) for(int i=0;i<2;i++) {
        if(i) fmag_open_dvds(&s,&cs,cd); else fmag_open(&s,&cs,cd,0);
        fmag_set_storage(&s,dir,"Driver");
        CHECK(fmag_bind(&s,&scr,&assets));
        if (scr.loaded) {
            fmag_sync(&s,&scr);
            int thumb=ug_scene_find_name(&scr.scene,0xb04669e3u);
            CHECK(thumb>=0 && s.saved_texture>0);
            if (thumb>=0) CHECK(scr.scene.nodes[thumb].tex_override==s.saved_texture && !scr.scene.nodes[thumb].app_hidden);
            gv_screen_free(&scr);
        }
        fmag_input(&s,FES_IN_ACCEPT);
        CHECK(fmag_bind(&s,&scr,&assets));
        if(scr.loaded) {
            fmag_sync(&s,&scr); int at=node(&scr,0x000e093fu);
            CHECK(at>=0 && s.saved_texture>0);
            if(at>=0 && s.saved_texture>0) {
                CHECK(scr.scene.nodes[at].tex_override==s.saved_texture && !scr.scene.nodes[at].app_hidden);
                CHECK(assets.tex.t[s.saved_texture-1].rgba[0]==73);
            }
            gv_screen_free(&scr);
        }
    }
    /* Missing captures use the selected setup for both award categories, and reuse
     * the same generated image on the selector and viewer. */
    if (cd) {
        cd->nmagazine = 1;
        cd->magazine[0].title_key = 0x601417c3u;
        cd->dvd_title_key[0] = 0x601417c3u;
        int fallback = 0;
        for (int i = 0; i < 2; i++) {
            char body[sizeof s.body];
            if (i) fmag_open_dvds(&s, &cs, cd); else fmag_open(&s, &cs, cd, 0);
            fmag_set_storage(&s, dir, "Missing");
            CHECK(fmag_bind(&s, &scr, &assets));
            if (!scr.loaded) continue;
            fmag_sync(&s, &scr);
            snprintf(body, sizeof body, "%s", s.body);
            int thumb = ug_scene_find_name(&scr.scene, 0xb04669e3u);
            CHECK(thumb >= 0 && !scr.scene.nodes[thumb].app_hidden);
            int tex = thumb >= 0 ? scr.scene.nodes[thumb].tex_override : 0;
            CHECK(tex > 0 && tex <= assets.tex.n);
            if (i) CHECK(tex == fallback); else fallback = tex;
            gv_screen_free(&scr);
            fmag_input(&s, FES_IN_ACCEPT);
            CHECK(fmag_bind(&s, &scr, &assets));
            if (scr.loaded) {
                fmag_sync(&s, &scr);
                int at = node(&scr, 0x000e093fu);
                CHECK(at >= 0 && !scr.scene.nodes[at].app_hidden && scr.scene.nodes[at].tex_override == tex);
                CHECK(!s.saved_texture);
                if (i && at >= 0) {
                    UgCanvas canvas; ug_cv_init(&canvas);
                    scr.scene.nodes[at].app_hidden = 1;
                    fmag_draw(&s, &scr, &canvas);
                    CHECK(!strcmp(s.body, body));
                    ug_cv_free(&canvas);
                }
                gv_screen_free(&scr);
            }
        }
        if (fallback > 0) {
            UgTexture *t = &assets.tex.t[fallback - 1];
            CHECK(t->w == 333 && t->h == 430 && t->rgba && t->rgba[3] == 255);
            uint32_t seed = 0x601417c3u;
            int layers[4];
            CHECK(fe_cover_art_load(&assets, seed, &seed, layers));
            for (int sample = 0; sample < 3; sample++) {
                int x = sample * 97, y = sample * 131;
                unsigned rgb[3] = {0, 0, 0};
                static const int order[] = {0, 3, 2, 1};
                for (int j = 0; j < 4; j++) {
                    int layer = order[j];
                    if (!layers[layer]) continue;
                    UgTexture *src = &assets.tex.t[layers[layer] - 1];
                    size_t sx = (size_t)(x + 2) * src->w / 512;
                    size_t sy = (size_t)(y + 1) * src->h / 512;
                    const uint8_t *p = src->rgba + (sy * src->w + sx) * 4;
                    for (int c = 0; c < 3; c++)
                        rgb[c] = (p[c] * p[3] + rgb[c] * (255 - p[3]) + 127) / 255;
                }
                const uint8_t *p = assets.tex.t[fallback - 1].rgba + ((size_t)y * 333 + x) * 4;
                CHECK(p[0] == rgb[0] && p[1] == rgb[1] && p[2] == rgb[2] && p[3] == 255);
            }
        }
    }
    /* A missing title still selects the default setup record. */
    if (cd) {
        cd->dvd_title_key[0] = 0;
        fmag_open_dvds(&s, &cs, cd);
        fmag_set_storage(&s, dir, "Missing");
        CHECK(fmag_bind(&s, &scr, &assets));
        if (scr.loaded) {
            fmag_sync(&s, &scr);
            int thumb = ug_scene_find_name(&scr.scene, 0xb04669e3u);
            CHECK(thumb >= 0 && !scr.scene.nodes[thumb].app_hidden);
            gv_screen_free(&scr);
        }
    }
    CHECK(gv_screen_load(&scr, &assets, "UI_MagazineBack.fng"));
    if (scr.loaded) {
        int at=ug_scene_find_name(&scr.scene, 0xb65d77fcu);
        CHECK(at >= 0);
        uint32_t state=7; int layers[4];
        CHECK(fe_cover_art_load(&assets, 0x601417c3u, &state, layers) && layers[0] > 0);
        fe_cover_art_bind_back(&scr.scene, layers[0]);
        if (at >= 0) CHECK(scr.scene.nodes[at].tex_override == layers[0] && !scr.scene.nodes[at].app_hidden);
        for (int i=0;i<scr.scene.n;i++) if (i!=at) CHECK(scr.scene.nodes[i].app_hidden);
        ug_scene_relayout(&scr.scene);
        UgCanvas canvas; UgCtx ui; ug_cv_init(&canvas); ug_ctx_init(&ui); ug_cv_clear(&canvas);
        CHECK(gv_screen_draw(&scr, &ui, &canvas) && canvas.n > 0);
        for (int i=0;i<canvas.n;i++) CHECK(canvas.v[i].tex == layers[0]);
        ug_cv_free(&canvas);
        fe_cover_art_bind_back(&scr.scene, 0);
        if (at >= 0) CHECK(scr.scene.nodes[at].app_hidden);
        gv_screen_free(&scr);
    }
    free(cd); ug_assets_close(&assets); free(image);
    if(fe_cover_path(dir,"Driver",mag,path,sizeof path)) remove(path);
    if(fe_cover_path(dir,"Driver",dvd,path,sizeof path)) remove(path);
    rmdir(profile); rmdir(dir);
#else
    puts("fe_cover_view_test: filesystem fixture skipped on Windows");
#endif
    printf("fe_cover_view_test: %d checks, %d failures\n",checks,failures);
    return failures!=0;
}

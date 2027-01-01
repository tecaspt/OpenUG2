#include "music_player.h"
#include "rhi_gl.h"
#include <png.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "fe_menu.h"
#include "fe_entries.h"
#include "postrace.h"
#include <assert.h>
#include "game_catalog.h"
#include "race.h"
#include "career_data.h"
#include "pause_menu.h"
#include "gui_view.h"
#include "career.h"
#include "garage.h"
#include "touch_controls.h"
#include <math.h>

/* Count visible pixels in a 960x720 reference rectangle, scaled with the fixture. */
static int pixels_in(const unsigned char *px,int w,int h,int x0,int y0,int x1,int y1,int threshold) {
    int count=0;
    for(int y=y0*h/720;y<y1*h/720;y++)for(int x=x0*w/960;x<x1*w/960;x++) {
        size_t at=((size_t)y*w+x)*3;
        if(px[at]>threshold || px[at+1]>threshold || px[at+2]>threshold)count++;
    }
    return count;
}

static void save(const char *path, int w, int h) {
    unsigned char *px = malloc((size_t)w * h * 3);
    if (rhi_read_pixels(0, 0, w, h, RHI_READ_RGB8, px, 0) != RHI_OK) { printf("read failed\n"); free(px); return; }
    if(getenv("FE_TRACK_ONLY")) {
        int green=0,blue=0;
        int x0=(w-h*4/3)/2+42*h/720, x1=(w-h*4/3)/2+434*h/720;
        for(int y=241*h/720;y<633*h/720;y++)for(int x=x0;x<x1;x++) {
            size_t p=((size_t)y*w+x)*3;
            green+=px[p+1]>px[p]+3 && px[p+1]>px[p+2]+2 && px[p+1]>20;
            blue+=px[p+2]>px[p]+4 && px[p+2]>px[p+1]+2 && px[p+2]>20;
        }
        fprintf(stderr,"track map colored pixels: green=%d blue=%d\n",green,blue);
        assert(green>50 && blue>50);
        goto write_png;
    }
    int back_pixels=0;
    /* QR Car Select and the car lot use the middle PC help-bar pill, scaled to 960x720. */
    int pc_back = strstr(path, "/lot") != NULL || strstr(path, "/car.png") != NULL ||
        strstr(path, "/cell-track.png") != NULL || strstr(path, "/cell-mode.png") != NULL || strstr(path, "/options.png") != NULL || strstr(path, "/mode_options.png") != NULL;
    int x0=pc_back?486:36, x1=pc_back?702:255, y0=pc_back?646:660, y1=pc_back?683:708;
    for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++) {
        size_t at=((size_t)y*w+x)*3;
        if(px[at]>80 || px[at+1]>80 || px[at+2]>80)back_pixels++;
    }
    /* Screens on the retail help bar: its right columns, or Continue at (219,174) on the results. */
    if(!pc_back && strstr(path,"/title.png")==NULL)
        back_pixels+=pixels_in(px,w,h,486,646,923,717,80)+(strstr(path,"/results.png")?pixels_in(px,w,h,700,603,916,639,150):0);
    if(strstr(path,"/title.png")==NULL && strstr(path,"/postmenu.png")==NULL)
        fprintf(stderr,"visible Back %s: %d pixels\n",path,back_pixels);
    /* The stock purchase modal (GenericDialog_SMALL, FrontB 0x4e7480) has a 1070x650 backdrop dimmer
       (0x014245e2) over the help bar, so no Back pill: require the centred panel instead. */
    if (strstr(path, "lot_confirm") != NULL) {
        int panel=0;
        for(int y=h/2-60;y<h/2+60;y++)for(int x=w/2-200;x<w/2+200;x++) {
            size_t at=((size_t)y*w+x)*3;
            if(px[at]>80 || px[at+1]>80 || px[at+2]>80)panel++;
        }
        fprintf(stderr,"visible modal %s: %d pixels\n",path,panel);
        assert(panel>1000);
    } else if (strstr(path, "/postmenu.png") != NULL) {
        /* UI_postrace's panel footer uses PC help-bar button art at virtual
         * centres (106,302) and (534,302), not the bottom-left Back target.
         * Check both horizontal edges and the text inside each pill. */
        const int rects[2][4]={{73,120,198,245},{716,753,849,888}};
        for(int i=0;i<2;i++) {
            int top=pixels_in(px,w,h,rects[i][0],444,rects[i][3],447,80);
            int bottom=pixels_in(px,w,h,rects[i][0],459,rects[i][3],462,80);
            int label=pixels_in(px,w,h,rects[i][1],447,rects[i][2],457,150);
            fprintf(stderr,"post-race %s pill: top=%d bottom=%d label=%d pixels\n",
                    i?"Continue":"Back",top,bottom,label);
            assert(top>100 && bottom>100 && label>40);
        }
    } else if (strstr(path, "/title.png") == NULL && strstr(path, "/quit_ask.png") == NULL && strstr(path, "/pills-quit.png") == NULL) assert(back_pixels>100);
    if (strstr(path, "/cell-track.png") != NULL) {
        /* UI_QRTrackSelect third row: "Best Lap:" label (0xe2103) and the 0.00 value (0xe231d); retail
         * r04-trackselect.png. */
        int icon=pixels_in(px,w,h,440,105,520,170,100);
        fprintf(stderr,"track icon %s: %d pixels\n",path,icon);
        assert(icon>30);
        int label=pixels_in(px,w,h,455,515,560,542,150);
        int value=pixels_in(px,w,h,465,570,530,602,150);
        fprintf(stderr,"best lap %s: label=%d value=%d pixels\n",path,label,value);
        assert(label>100 && value>40);
    }
write_png:;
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
static void click(FeMenu *m, SDL_Window *win, int x, int y) {
    SDL_Event e; memset(&e, 0, sizeof e);
    e.type = SDL_MOUSEBUTTONDOWN; e.button.button = SDL_BUTTON_LEFT; e.button.x = x; e.button.y = y; e.button.which = SDL_TOUCH_MOUSEID;
    fem_event(m, &e, win);
    e.type = SDL_MOUSEBUTTONUP;
    fem_event(m, &e, win);
}
static void mouse_click(FeMenu *m, SDL_Window *win, int x, int y) {
    SDL_Event e; memset(&e, 0, sizeof e);
    e.type=SDL_MOUSEBUTTONDOWN;e.button.button=SDL_BUTTON_LEFT;e.button.x=x;e.button.y=y;
    fem_event(m,&e,win);e.type=SDL_MOUSEBUTTONUP;fem_event(m,&e,win);
}
static void finger_click(FeMenu *m, SDL_Window *win, float x, float y) {
    SDL_Event e;memset(&e,0,sizeof e);
    e.type=SDL_FINGERDOWN;e.tfinger.fingerId=1;e.tfinger.x=x;e.tfinger.y=y;
    fem_event(m,&e,win);e.type=SDL_FINGERUP;fem_event(m,&e,win);
}
/* Host browse adapter receives only finger down/up; SDL's duplicate mouse events are suppressed. */
static void browse_finger_click(FeMenu *m, SDL_Window *win, TouchControls *tc, float x, float y) {
    SDL_Event e={0}, translated[2]; int w,h;
    SDL_GetWindowSize(win,&w,&h);
    e.tfinger.fingerId=19;e.tfinger.x=x;e.tfinger.y=y;
    e.type=SDL_FINGERDOWN;
    assert(fem_browse(m));
    int n=tc_browse_events(tc,&e,w,h,translated);
    for(int i=0;i<n;i++)fem_event(m,&translated[i],win);
    e.type=SDL_FINGERUP;
    n=tc_browse_events(tc,&e,w,h,translated);
    for(int i=0;i<n;i++)fem_event(m,&translated[i],win);
}
static const char *dir;
static int W = 960, H = 720;
static FemRequest frames(FeMenu *m, int n, const char *png) {
    FemRequest r = {0};
    for (int k = 0; k < n; k++) {
        FemRequest q = fem_update(m, 1.0f / 30);
        if (q.kind) r = q;
        rhi_frame_begin(NULL);
        static const float black[4]={0,0,0,1};rhi_cmd_clear_main(black,1);
        fem_draw(m, W, H);
        if (png && k == n - 1) { char p[600]; snprintf(p, sizeof p, "%s/%s", dir, png); save(p, W, H); }
        rhi_frame_end();
    }
    return r;
}
static void report(FeMenu *m, const char *tag) {
    printf("[%s] open=%d screen=%d visual=%d status='%s'\n", tag, fem_is_open(m), fem_screen(m), fem_visual_available(m), fem_status(m));
}
static void perf_preview_check(FeMenu *m) {
    FePerfShop shop = { .bank = 1000, .rated = 1, .rating = { .25f, .5f, .5f } };
    FePerfLevel *pkg = &shop.cat[3].lvl[0];
    pkg->n = pkg->open = pkg->rated = 1;
    pkg->price = 500;
    pkg->rating[0] = .5f;
    pkg->rating[1] = .25f;
    pkg->rating[2] = .5f;

    fem_open_perf(m, &shop);
    frames(m, 30, NULL);
    key(m, SDLK_RETURN);
    frames(m, 30, "perf-package-preview.png");
    report(m, "perf-package-preview");
    assert(fem_screen(m) == FEM_SCR_CAREER_PERF && fem_visual_available(m));
}
static void worldmap_checks(FeMenu *m, SDL_Window *win, const char *data) {
    /* The original footer uses Back first and the localized GPS action second. */
    UgAssets art={0};GvScreen bar={0};
    assert(ug_assets_open(&art,data,"English",NULL,0));
    assert(gv_screen_load(&bar,&art,"UI_PC_Help_Bar.fng"));
    unsigned shown=GV_BAR_BACK|GV_BAR_ACTIVATE_GPS|GV_BAR_DEACTIVATE_GPS;
    for(int active=0;active<2;active++) {
        unsigned action=active?GV_BAR_DEACTIVATE_GPS:GV_BAR_ACTIVATE_GPS;
        uint32_t key=active?0x11159f62u:0x43512519u;
        gv_helpbar_mask(&bar,&art,0x18400u|action,shown,NULL,NULL);
        gv_screen_update(&bar,0);
        int first=ug_scene_find_name(&bar.scene,0xb8a7c6ccu);
        int second=ug_scene_find_name(&bar.scene,0xb8a7c6cdu);
        const char *label=ug_strtab_get(&art.strings,key);
        assert(first>=0 && second>=0 && label && label[0]);
        assert(!strcmp(bar.scene.nodes[first].text_override,ug_strtab_get(&art.strings,0x1c0787e6u)));
        assert(!strcmp(bar.scene.nodes[second].text_override,label));
        unsigned bits[6];float x[6],y[6];
        assert(gv_helpbar_pills(&bar,0x18400u|action,shown,bits,x,y)==2);
        assert(bits[0]==GV_BAR_BACK && bits[1]==action);
    }
    gv_screen_free(&bar);ug_assets_close(&art);
    CareerData *cd=calloc(1,sizeof *cd); assert(cd && cd_load(cd,data));
    FeMapIcon icons[4]={{0}};
    const char *shops[]={"UC_CAR_LOT","CRIB_1"};
    for(int i=0;i<2;i++) {
        int k=cd_find_shop(cd,cd_hash(shops[i])); assert(k>=0);
        int z=cd_find_zone(cd,cd->shop[k].zone_hash); assert(z>=0);
        icons[i].kind=FWM_ICON_SHOP;icons[i].id=cd->shop[k].hash;
        icons[i].label_key=ug_hash_upper(i==0?"MINIMAP_CARLOT":"MINIMAP_GARAGE");  /* the keys main.c wm_snapshot gives shops */
        int marker=cd_find_marker(cd,cd->shop[k].hash);assert(marker>=0);
        icons[i].x=cd->marker[marker].x;icons[i].y=cd->marker[marker].y;
        printf("map control shop %s marker: %.6f %.6f\n",shops[i],icons[i].x,icons[i].y);
    }
    const char *const labels[]={"","QR_CIRCUIT","QR_SPRINT","QR_DRAG","QR_DRIFT","QR_STREET_CROSS","QR_URL"};
    int used=2;
    for(int i=0;i<cd->nrace && used<4;i++) {
        int z=cd_find_zone(cd,cd->race[i].locator_hash);if(z<0)continue;
        FeMapIcon *o=&icons[used++];o->kind=FWM_ICON_EVENT;o->id=cd->race[i].name_hash;
        o->label_key=cd->race[i].kind>0 && cd->race[i].kind<7?ug_hash_upper(labels[cd->race[i].kind]):0;
        /* This diagnostic deliberately chooses known zones, independent of current unlock stage. */
        for(int j=0;j<4;j++){o->x+=cd->zone[z].poly[j][0]*.25f;o->y+=cd->zone[z].poly[j][1]*.25f;}
        printf("map control event %s %s: %.6f %.6f\n",cd->race[i].name,cd->race[i].locator,o->x,o->y);
    }
    assert(used==4);
    for(int i=0;i<4;i++) {
        char png[48];snprintf(png,sizeof png,"worldmap-control%d.png",i);
        fem_open_world_map(m,icons,4,icons[i].x,icons[i].y,(float)i*1.57079632679f);
        frames(m,5,png);report(m,"worldmap");assert(fem_visual_available(m));
        const FeWorldMap *state=fem_world_map_state(m);assert(state && state->selected==i);
        float x,y;double wx,wy;
        assert(fwm_project(&state->projection,icons[i].x,icons[i].y,&x,&y));
        assert(fwm_unproject(&state->projection,x,y,&wx,&wy));
        assert(fabs(wx-icons[i].x)<.001 && fabs(wy-icons[i].y)<.001);
        printf("map projection control%d world %.6f %.6f -> virtual %.6f %.6f\n",i,icons[i].x,icons[i].y,x,y);
        key(m,SDLK_RETURN); assert(frames(m,2,NULL).kind==FEM_REQ_NONE);
        key(m,SDLK_ESCAPE); assert(frames(m,8,NULL).kind==FEM_REQ_NONE);
        assert(fem_screen(m)==FEM_SCR_WORLD_MAP && fem_world_map_state(m)->selected==i);
        key(m,SDLK_RETURN); assert(frames(m,2,NULL).kind==FEM_REQ_NONE);
        key(m,SDLK_LEFT); key(m,SDLK_RETURN); FemRequest r=frames(m,8,NULL);
        assert(fem_screen(m)==FEM_SCR_WORLD_MAP);
        assert(r.kind==FEM_REQ_SET_DESTINATION && r.destination.kind==icons[i].kind && r.destination.id==icons[i].id);
        assert(r.destination.x==icons[i].x && r.destination.y==icons[i].y);
        assert(frames(m,1,NULL).kind==FEM_REQ_NONE);
    }
    fem_open_world_map(m,icons,4,icons[0].x,icons[0].y,1);frames(m,5,NULL);
    const FeWorldMap *state=fem_world_map_state(m);float x,y;
    assert(fwm_project(&state->projection,icons[3].x,icons[3].y,&x,&y));
    /* The game host only translates finger taps into pointer clicks on browse screens. */
    assert(fem_browse(m));
    TouchControls tc; tc_init(&tc,1,1,0);
    browse_finger_click(m,win,&tc,(x+320)/640,(y+240)/480);
    assert(frames(m,1,NULL).kind==FEM_REQ_NONE);
    browse_finger_click(m,win,&tc,810.0f/W,663.0f/H); /* Activate GPS on the in-game help bar */
    assert(frames(m,2,NULL).kind==FEM_REQ_NONE);
    finger_click(m,win,170.0f/640,314.0f/480); /* Yes, raw finger events */
    FemRequest touch=frames(m,8,"worldmap-destination.png");
    assert(touch.kind==FEM_REQ_SET_DESTINATION && touch.destination.id==icons[3].id);
    assert(frames(m,1,NULL).kind==FEM_REQ_NONE);
    /* Active guidance changes the map action to Deactivate GPS. */
    fem_world_map_guidance(m,1); frames(m,2,"worldmap-active.png");
    browse_finger_click(m,win,&tc,810.0f/W,663.0f/H);
    assert(frames(m,2,NULL).kind==FEM_REQ_NONE);
    finger_click(m,win,320.0f/640,314.0f/480); /* one-button OK notice */
    FemRequest clear=frames(m,8,NULL);
    assert(clear.kind==FEM_REQ_CLEAR_DESTINATION && fem_screen(m)==FEM_SCR_WORLD_MAP);
    assert(frames(m,1,NULL).kind==FEM_REQ_NONE);
    fem_world_map_guidance(m,0);frames(m,2,NULL);
    /* Select a different target with a real mouse, then answer Yes by finger. */
    assert(fwm_project(&state->projection,icons[2].x,icons[2].y,&x,&y));
    mouse_click(m,win,(int)lroundf((x+320)*W/640),(int)lroundf((y+240)*H/480));
    assert(fem_world_map_state(m)->selected==2);
    mouse_click(m,win,810,663);
    assert(frames(m,2,NULL).kind==FEM_REQ_NONE);
    finger_click(m,win,170.0f/640,314.0f/480);
    click(m,win,255,471); /* SDL may also generate a touch-mouse click for that finger. */
    FemRequest replacement=frames(m,8,NULL);
    assert(replacement.kind==FEM_REQ_SET_DESTINATION && replacement.destination.id==icons[2].id);
    assert(frames(m,1,NULL).kind==FEM_REQ_NONE);
    fem_world_map_guidance(m,1);frames(m,2,NULL);
    key(m,SDLK_RETURN);frames(m,2,NULL);
    key(m,SDLK_ESCAPE); /* Back on the one-button notice has its OK response. */
    assert(frames(m,8,NULL).kind==FEM_REQ_CLEAR_DESTINATION);
    assert(frames(m,1,NULL).kind==FEM_REQ_NONE);
    fem_world_map_guidance(m,0);
    fem_open_world_map(m,icons,4,icons[0].x,icons[0].y,0);frames(m,5,NULL);
    SDL_Event e={0};e.type=SDL_MOUSEBUTTONDOWN;e.button.button=SDL_BUTTON_LEFT;
    e.button.x=810;e.button.y=663;e.button.which=SDL_TOUCH_MOUSEID;fem_event(m,&e,win);
    SDL_Event lost={0};lost.type=SDL_WINDOWEVENT;lost.window.event=SDL_WINDOWEVENT_FOCUS_LOST;fem_event(m,&lost,win);
    e.type=SDL_MOUSEBUTTONUP;fem_event(m,&e,win);
    assert(frames(m,1,NULL).kind==FEM_REQ_NONE);

    fem_open_world_map(m,NULL,0,icons[0].x,icons[0].y,0);frames(m,5,NULL);key(m,SDLK_RETURN);
    assert(frames(m,1,NULL).kind==FEM_REQ_NONE);key(m,SDLK_ESCAPE);
    assert(frames(m,1,NULL).kind==FEM_REQ_CAREER_ROAM);
    fem_open_world_map(m,NULL,0,icons[0].x,icons[0].y,0);
    fem_world_map_guidance(m,1);frames(m,5,NULL);
    mouse_click(m,win,810,663);frames(m,2,NULL);
    mouse_click(m,win,480,471); /* centered OK on the single-button notice */
    assert(frames(m,8,NULL).kind==FEM_REQ_CLEAR_DESTINATION);
    assert(frames(m,1,NULL).kind==FEM_REQ_NONE);
    fem_world_map_guidance(m,0);
    fem_open_world_map(m,icons,4,icons[0].x,icons[0].y,0);frames(m,5,NULL);
    click(m,win,155,663);assert(frames(m,1,NULL).kind==FEM_REQ_CAREER_ROAM);
    free(cd);
}
static void pause_key(PauseMenu *p, SDL_Keycode k) {
    SDL_Event e={0};e.type=SDL_KEYDOWN;e.key.keysym.sym=k;pause_menu_event(p,&e,NULL);
}
static int pause_find(PauseMenu *p, PeId id) {
    const PauseScreen *ps=pause_menu_screen(p);
    for(int i=0;i<ps->n;i++)if(ps->entries[i].id==id)return i;
    return -1;
}
static void pause_worldmap_checks(const char *data) {
    PauseMenu *p=pause_menu_create(data);assert(p);PauseContext c;pe_context_default(&c);
    pause_menu_set_context(p,&c);pause_menu_open(p);assert(pause_find(p,PE_WORLD_MAP)<0);
    pause_menu_set_world_map_enabled(p,1);pause_menu_open(p);pause_menu_update(p,.05f);
    int at=pause_find(p,PE_WORLD_MAP);assert(at>=0);
    for(int i=0;i<PE_MAX && ps_selected(pause_menu_screen(p))!=at;i++) {
        pause_key(p,SDLK_RIGHT);pause_menu_update(p,.5f);
    }
    assert(ps_selected(pause_menu_screen(p))==at);
    pause_key(p,SDLK_RETURN);pause_menu_update(p,.05f);assert(ps_dialog_open(pause_menu_screen(p)));
    pause_key(p,SDLK_ESCAPE);pause_menu_update(p,.5f);assert(pause_menu_is_open(p));
    assert(!ps_dialog_open(pause_menu_screen(p)));
    pause_key(p,SDLK_RETURN);pause_menu_update(p,.05f);
    pause_key(p,SDLK_LEFT);pause_menu_update(p,.05f);pause_key(p,SDLK_RETURN);
    assert(pause_menu_update(p,.5f)==FE_ACTION_WORLD_MAP);
    pause_menu_open(p);pause_menu_update(p,.05f);pause_key(p,SDLK_ESCAPE);
    assert(pause_menu_update(p,.5f)==FE_ACTION_RESUME);
    c.mode=0;pause_menu_set_context(p,&c);pause_menu_open(p);assert(pause_find(p,PE_WORLD_MAP)<0);
    c.mode=PE_MODE_CAREER;c.garage_flag=1;pause_menu_set_context(p,&c);
    pause_menu_set_world_map_enabled(p,0);pause_menu_open(p);pause_menu_update(p,.05f);
    at=pause_find(p,PE_GARAGE);assert(at>=0);
    for(int i=0;i<PE_MAX && ps_selected(pause_menu_screen(p))!=at;i++) {
        pause_key(p,SDLK_RIGHT);pause_menu_update(p,.5f);
    }
    assert(ps_selected(pause_menu_screen(p))==at);
    pause_key(p,SDLK_RETURN);pause_menu_update(p,.05f);
    pause_key(p,SDLK_LEFT);pause_menu_update(p,.05f);pause_key(p,SDLK_RETURN);
    assert(pause_menu_update(p,.5f)==FE_ACTION_RESUME);

    pause_menu_destroy(p);
}
typedef struct { UgAssets *assets; int count; } TrackIconCheck;
static unsigned icon_u32(const unsigned char *p) {
    return (unsigned)p[0] | (unsigned)p[1]<<8 | (unsigned)p[2]<<16 | (unsigned)p[3]<<24;
}
static int check_track_icons(void *user,const UgChunkRef *chunk) {
    TrackIconCheck *check=user;
    if(chunk->id!=0x34201u)return 0;
    assert(chunk->size%296==0);
    for(size_t at=0;at<chunk->size;at+=296) {
        const unsigned char *b=chunk->payload+at;
        unsigned flags=icon_u32(b+148);
        int kind=flags&8192?N2_RACE_URL:flags&2048?N2_RACE_STREETX:
            flags&8?N2_RACE_DRIFT:flags&2?N2_RACE_DRAG:
            flags&1?N2_RACE_CIRCUIT:flags&4?N2_RACE_SPRINT:N2_RACE_UNKNOWN;
        if(kind==N2_RACE_UNKNOWN)continue;
        uint32_t key=gcat_track_icon((int)icon_u32(b+124),kind);
        assert(gv_texture(check->assets,key) || gv_texture(check->assets,0x74ce8c0bu));
        check->count++;
    }
    return 1;
}
static void track_icon_assets_check(const char *root) {
    UgAssets assets;UgBuf data={0};char path[1024],error[160];
    assert(ug_assets_open(&assets,root,"English",NULL,0));
    snprintf(path,sizeof path,"%s/GLOBAL/GLOBALB.BUN",root);
    assert(ug_bundle_read(path,&data,error,sizeof error));
    TrackIconCheck check={&assets,0};
    assert(ug_chunks_walk(data.data,data.len,check_track_icons,&check,error,sizeof error));
    assert(check.count>0);
    printf("track icon textures: %d event rows PASS\n",check.count);
    ug_buf_free(&data);ug_assets_close(&assets);
}

static void carousel_cell_check(const char *root, GameCatalog *cat) {
    UgAssets assets; GvScreen screen={0}; FeChoice choice={0};
    assert(ug_assets_open(&assets,root,"English",NULL,0));
    FeEntry entries[GC_MAX]; int count=fe_mode_entries(entries);
    for(int i=0;i<count;i++) {
        int tex=gv_texture(&assets,entries[i].icon_key);
        assert(tex>0 && assets.tex.t[tex-1].blend==UG_TEX_BLEND_ADDITIVE);
    }
    choice.cat=cat; choice.kind=N2_RACE_CIRCUIT;
    assert(fet_open(&choice,&screen,&assets,0));
    gv_screen_update(&screen,1000);fet_sync(&choice,&screen,0,0);
    int placeholder=0,backing=0,glow=0;
    for(int i=0;i<screen.scene.n;i++) {
        UgNode *node=&screen.scene.nodes[i];
        if(node->obj->guid==0xddfc3) { assert(node->obj->name_hash==0x1cf6f873u && node->app_hidden);placeholder++; }
        if(node->obj->guid==0xdf143) { assert(node->obj->name_hash==0x687fda31u && node->visible);backing++; }
        if(node->obj->guid==0xdf304) { assert(node->obj->name_hash==0xdf422345u && node->visible);
            assert(node->pl.cur && node->pl.cur->id==0x5a8e4ebeu);glow++; }
    }
    assert(placeholder==1 && backing==1 && glow==1);
    gv_screen_free(&screen);fet_free(&choice);ug_assets_close(&assets);
}

static void lot_logo_check(const char *root) {
    UgAssets assets;
    GvScreen screen = {0};
    FeLotCar cars[] = {{.name="MIATA"}, {.name="COROLLA"}};
    const uint32_t expected[] = {0xc332ae6du, 0x3ad994a0u};
    FeLot lot;
    assert(ug_assets_open(&assets,root,"English",NULL,0));
    fel_open(&lot,cars,2,0,0);
    assert(fel_bind(&lot,&screen,&assets));
    for (int car=0; car<2; car++) {
        lot.sel=car;
        fel_sync(&lot,&screen);
        int matched=0;
        for (int i=0; i<screen.scene.n; i++) {
            const UgNode *node=&screen.scene.nodes[i];
            if (node->obj->guid!=0xdcac4) continue;
            assert(!node->app_hidden && node->tex_override>0);
            assert(assets.tex.t[node->tex_override-1].key==expected[car]);
            matched++;
        }
        assert(matched==1);
    }
    puts("lot manufacturer logos: MAZDA and TOYOTA PASS");
    gv_screen_free(&screen);
    ug_assets_close(&assets);
}

static int sms_read_ok(void *user,uint32_t hash) { (void)user;(void)hash; return 1; }
static int tip_sms_read(void *user,uint32_t hash) { return cr_sms_read((CareerState *)user,hash); }
/* A collected airport tip is a received SMS; exercise the ordinary mailbox by both inputs. */
static void tip_sms_check(FeMenu *m, SDL_Window *win, const char *data) {
    CareerData *cd=calloc(1,sizeof *cd); CareerState *st=calloc(1,sizeof *st);
    assert(cd && st && cd_load(cd,data));
    uint32_t hash=0x5f04c43au; int at=cd_find_sms(cd,hash); assert(at>=0);
    UgAssets assets={0}; assert(ug_assets_open(&assets,data,"English",NULL,0));
    FeSmsItem item={0}; assert(fe_sms_build(cd,&assets.strings,&at,1,&item,1)==1);
    const char *subject=ug_strtab_get(&assets.strings,0x3a64a189u);
    const char *body=ug_strtab_get(&assets.strings,0x22c71a87u);
    assert(subject && body && subject[0] && body[0]);
    assert(!strcmp(item.subject,subject) && !strcmp(item.body,body));
    ug_assets_close(&assets);
    assert(cr_sms_receive(st,hash,0));
    fem_open_sms(m,cd,st,tip_sms_read,st);frames(m,5,NULL);
    key(m,SDLK_RETURN);frames(m,8,"tip-sms-keyboard.png");
    assert(st->sms[0].read && fem_screen(m)==FEM_SCR_SMS && fem_visual_available(m));
    st->sms[0].read=0;
    fem_open_sms(m,cd,st,tip_sms_read,st);frames(m,5,NULL);
    TouchControls tc;tc_init(&tc,1,1,0);
    browse_finger_click(m,win,&tc,103.0f/640,442.0f/480);
    frames(m,8,"tip-sms-touch.png");
    assert(st->sms[0].read && fem_screen(m)==FEM_SCR_SMS && fem_visual_available(m));
    fem_close(m);free(st);free(cd);
}
static unsigned char *grab(FeMenu *m) {
    unsigned char *px=malloc((size_t)W*H*3);
    rhi_frame_begin(NULL);static const float black[4]={0,0,0,1};rhi_cmd_clear_main(black,1);fem_draw(m,W,H);
    assert(rhi_read_pixels(0,0,W,H,RHI_READ_RGB8,px,0)==RHI_OK);
    rhi_frame_end();return px;
}
/* Pixels brighter than `threshold` in a 640x480 rectangle. */
static int virtual_pixels(const unsigned char *px,int x0,int y0,int x1,int y1,int threshold) {
    float k=fminf(W/640.0f,H/480.0f),ox=(W-640*k)/2,oy=(H-480*k)/2;int count=0;
    for(int y=(int)(oy+y0*k);y<(int)(oy+y1*k);y++)for(int x=(int)(ox+x0*k);x<(int)(ox+x1*k);x++)
        if(px[((size_t)y*W+x)*3]>threshold)count++;
    return count;
}
static void virtual_click(FeMenu *m,SDL_Window *win,int x,int y) {
    float k=fminf(W/640.0f,H/480.0f);
    click(m,win,(int)lroundf((W-640*k)/2+x*k),(int)lroundf((H-480*k)/2+y*k));
}
/* The opened message, against retail-emu/ref-retail-sms-instructions.png. */
static void sms_check(FeMenu *m,SDL_Window *win,const char *data) {
    static UgAssets assets; char msg[256];
    assert(ug_assets_open_ingame(&assets,data,NULL,msg,sizeof msg));
    static GvScreen scr;
    assert(gv_screen_load(&scr,&assets,"UI_EngageMessageDialog.fng"));
    int texts=0;
    for(int i=0;i<scr.scene.n;i++) {
        const UgNode *n=&scr.scene.nodes[i];uint32_t g=n->obj->name_hash;
        if(g!=0x42adb44cu && g!=0x2c167533u && g!=0xfeced617u && g!=0xde075b61u)continue;
        assert(n->face && !strcmp(n->face->name,"conduitmditc_tt21i"));
        assert(fabsf(n->props.w[UG_P_SIZE]-.7f)<.001f);texts++;
    }
    assert(texts==4);gv_screen_free(&scr);ug_assets_close(&assets);
    CareerData *cd=calloc(1,sizeof *cd);CareerState *st=calloc(1,sizeof *st);assert(cd && st && cd_load(cd,data));
    uint32_t hash=cd_hash("SMS_INSTRUCTION");st->nsms=1;st->sms[0].hash=hash;
    assert(fem_open_sms_message(m,cd,st,sms_read_ok,NULL,hash));
    frames(m,30,"sms.png");
    {   /* the panel lies over whatever the host drew: the menu must not clear it */
        unsigned char *px=malloc((size_t)W*H*3);
        rhi_frame_begin(NULL);static const float red[4]={1,0,0,1};rhi_cmd_clear_main(red,1);fem_draw(m,W,H);
        assert(rhi_read_pixels(0,0,W,H,RHI_READ_RGB8,px,0)==RHI_OK);rhi_frame_end();
        assert(px[0]>200 && px[1]<60 && px[2]<60);free(px);
    }report(m,"sms");assert(fem_visual_available(m));
    unsigned char *top=grab(m);
    int from=virtual_pixels(top,43,128,180,148,150),body=virtual_pixels(top,43,184,550,204,120),
        gap=virtual_pixels(top,43,230,550,247,120),right=virtual_pixels(top,558,182,576,410,120);
    int cont=virtual_pixels(top,70,436,140,450,150),back=virtual_pixels(top,510,436,570,450,150),
        middle=virtual_pixels(top,200,434,440,450,100);
    fprintf(stderr,"sms: from=%d body=%d gap=%d right=%d continue=%d back=%d middle=%d\n",from,body,gap,right,cont,back,middle);
    assert(from>50 && body>200 && gap==0 && right==0 && cont>20 && back>10 && middle==0);
    key(m,SDLK_DOWN);key(m,SDLK_DOWN);frames(m,3,NULL);
    unsigned char *down=grab(m);assert(memcmp(top,down,(size_t)W*H*3));
    virtual_click(m,win,591,134);frames(m,3,NULL);virtual_click(m,win,591,134);frames(m,3,NULL);
    unsigned char *up=grab(m);assert(!memcmp(top,up,(size_t)W*H*3));
    free(top);free(down);free(up);
    virtual_click(m,win,320,300);assert(frames(m,3,NULL).kind==FEM_REQ_NONE);
    virtual_click(m,win,103,443);assert(frames(m,3,NULL).kind==FEM_REQ_CAREER_ROAM);
    assert(fem_open_sms_message(m,cd,st,sms_read_ok,NULL,hash));frames(m,30,NULL);
    virtual_click(m,win,540,443);assert(frames(m,30,NULL).kind==FEM_REQ_NONE);
    assert(fem_screen(m)==FEM_SCR_SMS && fem_visual_available(m));
    free(cd);free(st);
}
/* Quit Game asks first; No is the default. */
static void quit_check(const char *data,const GameCatalog *cat) {
    FeMenu *m=fem_create(data,cat,1);assert(m);
    frames(m,5,NULL);fem_open(m,FEM_SCR_MAIN);frames(m,60,NULL);
    key(m,SDLK_ESCAPE);assert(frames(m,30,"quit_ask.png").kind==FEM_REQ_NONE);
    key(m,SDLK_RETURN);assert(frames(m,30,NULL).kind==FEM_REQ_NONE && fem_screen(m)==FEM_SCR_MAIN);
    frames(m,30,NULL);key(m,SDLK_ESCAPE);assert(frames(m,30,NULL).kind==FEM_REQ_NONE);
    key(m,SDLK_LEFT);key(m,SDLK_RETURN);assert(frames(m,30,NULL).kind==FEM_REQ_QUIT);
    fem_destroy(m);
}

/* A screen on retail's bar: a labelled pill at each centre (centre-origin 640x480), no touch box. */
typedef struct { float x, y; } Pill;
static const Pill QUIT={223,226}, CONT={223,203}, BACK3={76,203};
static void pills_check(FeMenu *m,const char *name,int n,const Pill *at) {
    char png[64];snprintf(png,sizeof png,"pills-%s.png",name);
    frames(m,45,png);report(m,name);assert(fem_visual_available(m));
    unsigned char *px=grab(m);
    float k=fminf(W/640.0f,H/480.0f),ox=(W-640*k)/2,oy=(H-480*k)/2;
    for(int i=0;i<n;i++) {
        int cx=(int)at[i].x+320,cy=(int)at[i].y+240;
        int label=virtual_pixels(px,cx-40,cy-7,cx+40,cy+5,110);
        fprintf(stderr,"pills %s (%.0f,%.0f): %d\n",name,at[i].x,at[i].y,label);
        assert(label>10);
    }
    /* the touch box's green border at (100,441) */
    size_t q=((size_t)(oy+441*k)*W+(size_t)(ox+100*k))*3;
    assert(!(px[q]>160 && px[q]<200 && px[q+1]>200 && px[q+2]>100 && px[q+2]<160));
    free(px);
}
static void pill_click(FeMenu *m,SDL_Window *win,Pill p) { virtual_click(m,win,(int)p.x+320,(int)p.y+240); }
/* The career and front-end screens that had the touch box. */
static void bar_screens_check(SDL_Window *win,const char *data,const GameCatalog *cat,const char *out) {
    char root[600];snprintf(root,sizeof root,"%s/pills-profile",out);mkdir(root,0700);
    char ini[700];snprintf(ini,sizeof ini,"%s/config.ini",root);
    FeMenu *m=fem_create(data,cat,1);assert(m);
    assert(fem_set_storage(m,ini,root)==0);
    fem_set_current(m,"MIATA","STREAML4RA");
    CareerData *cd=calloc(1,sizeof *cd);CareerState *st=calloc(1,sizeof *st);assert(cd && st && cd_load(cd,data));
    st->nsms=1;st->sms[0].hash=cd_hash("SMS_INSTRUCTION");
    {   /* mailbox 0x1a500: Read Message and Back on the in-game row */
        const Pill p[2]={{-217,202},{220,202}};
        fem_open_sms(m,cd,st,sms_read_ok,NULL);pills_check(m,"mailbox",2,p);
        pill_click(m,win,p[1]);assert(frames(m,3,NULL).kind==FEM_REQ_CAREER_ROAM);
        fem_open_sms(m,cd,st,sms_read_ok,NULL);frames(m,45,NULL);
        pill_click(m,win,p[0]);frames(m,30,"pills-mailbox-read.png");
        pill_click(m,win,(Pill){220,203});assert(frames(m,30,NULL).kind==FEM_REQ_NONE && fem_screen(m)==FEM_SCR_SMS);
    }
    {   /* Retail appends Activate GPS to the driving map's Back bar. */
        const Pill p[2]={{-217,202},{220,202}};
        FeMapIcon icon={0};icon.kind=FWM_ICON_SHOP;icon.label_key=ug_hash_upper("MINIMAP_GARAGE");
        fem_open_world_map(m,&icon,1,0,0,0);pills_check(m,"worldmap",2,p);
        pill_click(m,win,p[0]);assert(frames(m,8,NULL).kind==FEM_REQ_CAREER_ROAM);
    }
    const Pill three[3]={QUIT,CONT,BACK3};
    fem_open(m,FEM_SCR_PROFILE);pills_check(m,"profile",3,three);
    pill_click(m,win,QUIT);assert(frames(m,30,"pills-quit.png").kind==FEM_REQ_NONE);
    key(m,SDLK_RETURN);assert(frames(m,30,NULL).kind==FEM_REQ_NONE && fem_screen(m)==FEM_SCR_PROFILE);
    pill_click(m,win,BACK3);frames(m,30,NULL);assert(fem_screen(m)==FEM_SCR_MAIN);
    fem_open(m,FEM_SCR_OPTIONS);pills_check(m,"options",3,three);
    pill_click(m,win,BACK3);frames(m,30,NULL);assert(fem_screen(m)==FEM_SCR_MAIN);
    fem_open(m,FEM_SCR_OPTIONS);frames(m,45,NULL);pill_click(m,win,CONT);
    {const Pill sub[2]={QUIT,CONT};pills_check(m,"options-page",2,sub);}
    pill_click(m,win,CONT);frames(m,45,NULL);assert(fem_screen(m)==FEM_SCR_OPTIONS);
    fem_open_crib(m);pills_check(m,"crib",3,three);
    {   /* Back to Main goes through the host before a profile can be changed. */
        for (int i = 1; i < FE_CRIB_COUNT; i++) { key(m, SDLK_RIGHT); frames(m, 15, NULL); }
        key(m, SDLK_RETURN);
        FemRequest r = frames(m, 30, NULL);
        assert(r.kind == FEM_REQ_CRIB && r.event_id == FE_CRIB_MAIN_MENU);
        assert(fem_screen(m) == FEM_SCR_CRIB);
        fem_open_crib(m); frames(m, 45, NULL);
    }
    pill_click(m,win,BACK3);assert(frames(m,30,NULL).kind!=FEM_REQ_QUIT);
    fem_open_crib_rewards(m,~0u);pills_check(m,"crib-rewards",3,three);
    pill_click(m,win,BACK3);frames(m,30,NULL);assert(fem_screen(m)==FEM_SCR_CRIB);
    {   /* status 0x18400: Back alone */
        const Pill p={-217,202};
        fem_open_status(m,st,cd,"PLAYER");pills_check(m,"status",1,&p);
        pill_click(m,win,p);assert(frames(m,30,NULL).kind==FEM_REQ_CAREER_ROAM);
    }
    fem_open_magazines(m,st,cd,0);pills_check(m,"magazine",3,three);
    {   FePaintShop shop={.bank=1000};
        const Pill p[3]={QUIT,CONT,{-72,203}};   /* 0x605: the Cancel Changes slot stays empty */
        fem_open_paint(m,&shop);pills_check(m,"paint",3,p);
        pill_click(m,win,p[2]);assert(frames(m,30,NULL).kind==FEM_REQ_CAREER_ROAM);
    }
    {   FePerfShop shop={.bank=1000,.rated=1};
        fem_open_perf(m,&shop);pills_check(m,"performance",3,three);
        pill_click(m,win,BACK3);assert(frames(m,30,NULL).kind==FEM_REQ_CAREER_ROAM);
    }
    {   static FeVinylShop shop;
        fem_open_vinyl(m,&shop);pills_check(m,"vinyl",3,three);
    }
    {GarageConfig cfg={0};assert(garage_config_valid(&cfg) && fem_garage_current(m,"MIATA",&cfg));}
    fem_open(m,FEM_SCR_GARAGE);pills_check(m,"garage",3,three);
    fem_open_sponsor(m,cd,st);frames(m,45,"pills-sponsor.png");report(m,"sponsor");
    free(cd);free(st);fem_destroy(m);
}

int main(int argc, char **argv) {
    if(argc!=3){fprintf(stderr,"usage: fe_screens_check DATA OUTPUT_DIR\n");return 2;}
    dir = argv[2];
    SDL_Init(SDL_INIT_VIDEO);
    rhi_prepare_window(RHI_BACKEND_DEFAULT);
    /* FE_SMS_SIZE=WxH: only the SMS message check, on a surface of that size (pictures). */
    const char *sms_size = getenv("FE_SMS_SIZE");
    if (sms_size && sscanf(sms_size, "%dx%d", &W, &H) != 2) return 2;
    const char *track_size=getenv("FE_TRACK_SIZE");
    if(track_size && sscanf(track_size,"%dx%d",&W,&H)!=2)return 2;
    SDL_Window *win = SDL_CreateWindow("fe smoke", 0, 0, W, H, rhi_window_flags(RHI_BACKEND_DEFAULT) | SDL_WINDOW_HIDDEN);
    RhiDeviceDesc dev = { RHI_BACKEND_DEFAULT, 0, win };
    if (rhi_device_create(&dev) != RHI_OK) { printf("rhi fail\n"); return 1; }
    if (getenv("FE_WORLDMAP_ONLY")) {
        FeMenu *one=fem_create(argv[1],NULL,1);assert(one);
        fem_set_current(one,"MIATA","STREAML4RA");
        worldmap_checks(one,win,argv[1]);
        tip_sms_check(one,win,argv[1]);
        fem_destroy(one);rhi_device_destroy();
        return 0;
    }
    if (getenv("FE_BARS_ONLY")) {   /* only the help-bar screens */
        static GameCatalog none;
        bar_screens_check(win, argv[1], &none, dir);
        rhi_device_destroy();
        return 0;
    }
    if (sms_size) {
        FeMenu *one = fem_create(argv[1], NULL, 1);
        fem_set_current(one, "MIATA", "STREAML4RA");
        sms_check(one, win, argv[1]);
        fem_destroy(one); rhi_device_destroy();
        return 0;
    }
    if (getenv("FE_TRACK_ONLY")) {
        static GameCatalog track;
        const char *cat_path=getenv("FE_TRACK_CATALOG");assert(cat_path);
        FILE *file=fopen(cat_path,"rb");assert(file && fread(&track,sizeof track,1,file)==1);fclose(file);
        CareerData *cd=calloc(1,sizeof *cd);assert(cd && cd_load(cd,argv[1]));
        FeChoice check={0};check.cat=&track;check.track_career_data=cd;
        static const int counts[]={0,31,23,10,17,8,11};
        for(int network=0;network<2;network++)for(int split=0;split<2;split++)for(int mode=1;mode<=6;mode++) {
            check.kind=mode;check.network=network;check.split=split;check.network_event=0;
            assert(fet_build_events(&check));assert(check.nevents==counts[mode]);
            assert(fet_selected_unlocked(&check));
            if(mode==1)assert(track.ev[check.event_index].id==4014);
        }
        check.network=0;check.kind=1;check.remembered[1]=0;assert(fet_build_events(&check));
        int locked_id=0,last_race=-1,matches=0;
        for(int i=0;i<check.nevents && matches<2;i++)if(check.event_locked[i]) {
            int id=track.ev[check.event_indices[i]].id;matches=0;last_race=-1;
            for(int r=0;r<cd->nrace;r++)for(int h=0;h<cd->race[r].nheat;h++)
                if(cd->race[r].heat[h].track==id){matches++;last_race=r;break;}
            if(matches>=2)locked_id=id;
        }
        assert(matches>=2 && last_race>=0);
        assert(locked_id);check.remembered[1]=locked_id;assert(fet_build_events(&check));
        assert(track.ev[check.event_index].id==4014 && fet_selected_unlocked(&check));
        CareerState *state=calloc(1,sizeof *state);assert(state);
        state->rec[0].hash=cd->race[last_race].name_hash;state->rec[0].flags=CR_REC_WON;state->nrec=1;
        assert(state->nrec);check.track_career_state=state;check.remembered[1]=locked_id;
        assert(fet_build_events(&check));assert(track.ev[check.event_index].id==locked_id && fet_selected_unlocked(&check));
        check.kind=3;check.remembered[3]=0;assert(fet_build_events(&check));
        static const int drag[]={4201,4401,4402,4212,4213,4221,4222,4223,4404,4211};
        for(int i=0;i<10;i++)assert(track.ev[check.event_indices[i]].id==drag[i]);
        check.kind=1;assert(fet_build_events(&check));assert(track.ev[check.event_index].id==locked_id);
        free(state);
        puts("real event tables: all modes, network and split selection PASS");
        FeMenu *one=fem_create(argv[1],&track,1);assert(one);
        fem_set_track_data(one,cd,NULL,NULL);
        if(getenv("FE_TRACK_DRAG")) {
            fem_open(one,FEM_SCR_QR_MODE);frames(one,60,NULL);
            key(one,SDLK_RIGHT);frames(one,20,NULL);key(one,SDLK_RIGHT);frames(one,20,NULL);
            key(one,SDLK_RETURN);frames(one,30,NULL);assert(fem_screen(one)==FEM_SCR_QR_TRACK);
        } else fem_open(one,FEM_SCR_QR_TRACK);
        frames(one,60,"track.png");
        assert(fem_visual_available(one));
        FeChoice admission={0};admission.cat=&track;admission.track_career_data=cd;
        admission.kind=getenv("FE_TRACK_DRAG")?N2_RACE_DRAG:N2_RACE_CIRCUIT;
        assert(fet_build_events(&admission));
        int locked_at=0;while(locked_at<admission.nevents && !admission.event_locked[locked_at])locked_at++;
        assert(locked_at>0 && locked_at<admission.nevents);
        for(int i=0;i<locked_at;i++){key(one,SDLK_RIGHT);frames(one,20,NULL);}
        key(one,SDLK_RETURN);frames(one,30,NULL);assert(fem_screen(one)==FEM_SCR_QR_TRACK);
        for(int i=0;i<locked_at;i++){key(one,SDLK_LEFT);frames(one,20,NULL);}
        key(one,SDLK_RETURN);frames(one,30,NULL);assert(fem_screen(one)==FEM_SCR_QR_OPTIONS);
        puts("real event tables: locked acceptance blocked, unlocked accepted PASS");
        fem_destroy(one);free(cd);rhi_device_destroy();
        return 0;
    }
    track_icon_assets_check(argv[1]);
    static GameCatalog cat;
    int have = 1;   /* synthetic catalogue (the real builder needs the whole world loader) */
    for (int k = 1; k <= 6; k++) { cat.ev[cat.nev].id = 4000 + k; cat.ev[cat.nev].kind = k; strcpy(cat.ev[cat.nev].region, "RB"); cat.nev++; }
    cat.ev[cat.nev]=cat.ev[0];cat.ev[cat.nev].id=4012;cat.ev[cat.nev].area=1;cat.nev++;
    strcpy(cat.region[0].stem, "RB"); strcpy(cat.region[0].track, "STREAML4RB"); cat.nregion = 1;
    printf("catalogue: %s nev=%d\n", have ? "built" : "none", have ? cat.nev : 0);
    FeMenu *m = fem_create(argv[1], have ? &cat : NULL, 1);
    fem_set_current(m, "MIATA", "STREAML4RA");
    {   /* Title screen (UG_LS_Splash.fng): pulsing prompt on the upper band, copyright on the lower one,
         * the "Licensed by" text hidden, as retail. */
        assert(fem_boot_splash_open(m));
        for(int n=0;n<90;n++){
            rhi_frame_begin(NULL);
            fem_boot_splash_draw(m,W,H,33.0f);
            if(n==89){
                unsigned char *px=malloc((size_t)W*H*3);
                assert(rhi_read_pixels(0,0,W,H,RHI_READ_RGB8,px,0)==RHI_OK);
                int green=0,white=0,licensed=0;
                for(int y=250;y<320;y++)for(int x=190;x<500;x++){size_t at=((size_t)y*W+x)*3;
                    if(px[at+1]>110 && px[at+1]>px[at]+25 && px[at+1]>px[at+2]+50)green++;}
                for(int y=630;y<672;y++)for(int x=225;x<740;x++){size_t at=((size_t)y*W+x)*3;
                    if(px[at]>215&&px[at+1]>215&&px[at+2]>215)white++;}
                for(int y=686;y<712;y++)for(int x=300;x<660;x++){size_t at=((size_t)y*W+x)*3;
                    if(px[at]>215&&px[at+1]>215&&px[at+2]>215)licensed++;}
                fprintf(stderr,"title: prompt=%d copyright=%d licensed=%d pixels\n",green,white,licensed);

                char out[600];snprintf(out,sizeof out,"%s/title.png",dir);save(out,W,H);
                free(px);
                assert(green>150 && white>150 && licensed==0);
            }
            rhi_frame_end();
        }
        fem_boot_splash_close(m);
    }
    {   /* No profile: the Save/Load question sits over the title picture, before Main. */
        char home[600],cfg[700];const char *old=getenv("HOME");char *keep=old?strdup(old):NULL;
        snprintf(home,sizeof home,"%s/no-profile-%d",dir,(int)getpid());mkdir(home,0700);
        snprintf(cfg,sizeof cfg,"%s/.config",home);mkdir(cfg,0700);
        snprintf(cfg,sizeof cfg,"%s/.local",home);mkdir(cfg,0700);
        snprintf(cfg,sizeof cfg,"%s/.local/share",home);mkdir(cfg,0700);
        setenv("HOME",home,1);unsetenv("XDG_CONFIG_HOME");unsetenv("XDG_DATA_HOME");
        FeMenu *fresh=fem_create(argv[1],&cat,0);assert(fresh);
        assert(fem_boot_splash_open(fresh));
        assert(fem_boot_title_prompt(fresh));
        assert(fem_screen(fresh)==FEM_SCR_TITLE && !fem_uses_showroom(fresh) && !fem_wants_picture(fresh));
        frames(fresh,600,"title-prompt.png");   /* long enough for every header script */report(fresh,"title-prompt");assert(fem_visual_available(fresh));
        rhi_frame_begin(NULL);fem_draw(fresh,W,H);
        {
            unsigned char *px=malloc((size_t)W*H*3);
            assert(rhi_read_pixels(0,0,W,H,RHI_READ_RGB8,px,0)==RHI_OK);
            int header=0,copyright=0;
            for(int y=56;y<94;y++)for(int x=40;x<90;x++){size_t at=((size_t)y*W+x)*3;
                if(px[at+1]>170 && px[at+1]>px[at+2]+40)header++;}
            for(int y=630;y<672;y++)for(int x=225;x<740;x++){size_t at=((size_t)y*W+x)*3;
                if(px[at]>215&&px[at+1]>215&&px[at+2]>215)copyright++;}
            fprintf(stderr,"title prompt: header=%d copyright=%d pixels\n",header,copyright);
            assert(header>50 && copyright==0);free(px);
        }
        rhi_frame_end();
        key(fresh,SDLK_RETURN);frames(fresh,30,NULL);   /* No is the default */
        assert(!fem_boot_prompt_open(fresh));
        fem_boot_profile_resume(fresh);assert(fem_screen(fresh)==FEM_SCR_TITLE);
        fem_open(fresh,FEM_SCR_MAIN);assert(fem_showroom_car_ready(fresh,"MIATA"));
        fem_destroy(fresh);
        if(keep){setenv("HOME",keep,1);free(keep);}
    }
    {   /* The title starts the menu song once (main.c splash loop); Main's own configure/mode calls with the
         * same profile must not start another. */
        MusicPlayer *mp=music_player_create(argv[1],44100);
        if(mp){
            StProfile prof;st_profile_defaults(&prof,0);
            music_player_configure(mp,&prof);unsigned s1=0;int song=music_player_song(mp,&s1);
            for(int n=0;n<5;n++){music_player_pump(mp);music_player_configure(mp,&prof);music_player_mode(mp,MUSIC_FRONT);}
            unsigned s2=0;int song2=music_player_song(mp,&s2);
            fprintf(stderr,"title music: song=%d serial=%u -> song=%d serial=%u\n",song,s1,song2,s2);
            assert(song>=0 && s1==1 && s2==1 && song==song2);
            music_player_destroy(mp);
        }else fprintf(stderr,"title music: no music files, skipped\n");
    }
    cat.ev[0].id=4011;cat.ev[0].name_key=ug_hash_upper("TRACK_NAME_4011");
    cat.ev[0].area=1;cat.ev[0].length_m=1300;cat.ev[0].allows_reverse=1;
    strcpy(cat.car[0].name,"MIATA");strcpy(cat.car[1].name,"RX7");cat.ncar=2;
    carousel_cell_check(argv[1],&cat);
    cat.car[0].rated=1;cat.car[0].rating[0]=.093f;cat.car[0].rating[1]=.030f;cat.car[0].rating[2]=.405f;
    #define ASSERT_ROOM(tag) do{assert(fem_uses_showroom(m) && !fem_wants_picture(m));printf("room-backdrop %s ok\n",tag);}while(0)
    fem_open(m,FEM_SCR_QR_MODE);frames(m,60,"cell-mode.png");assert(fem_visual_available(m));ASSERT_ROOM("mode");
    click(m,win,594,664) /* authored help-bar Back pill */;frames(m,30,NULL);assert(fem_screen(m)==FEM_SCR_MAIN);
    fem_open(m,FEM_SCR_QR_MODE);frames(m,5,NULL);click(m,win,815,664) /* Continue pill */;frames(m,30,NULL);assert(fem_screen(m)!=FEM_SCR_QR_MODE);
    fem_open(m,FEM_SCR_QR_TRACK);frames(m,60,"cell-track.png");report(m,"track");assert(fem_visual_available(m));
    ASSERT_ROOM("track");key(m,SDLK_RETURN);frames(m,60,"options.png");report(m,"options");ASSERT_ROOM("options");
    /* One page: Direction, Lap KO, Laps, Traffic, Opponents, Difficulty, Catch Up. */
    key(m,SDLK_RIGHT);frames(m,1,NULL);   /* Direction=Reverse */
    for(int n=0;n<2;n++){key(m,SDLK_DOWN);frames(m,1,NULL);}
    key(m,SDLK_RIGHT);frames(m,1,NULL);   /* Laps 3 -> 4 */
    for(int n=0;n<3;n++){key(m,SDLK_DOWN);frames(m,1,NULL);}
    key(m,SDLK_RIGHT);frames(m,5,NULL);   /* Difficulty Medium -> Hard */
    key(m,SDLK_RETURN);frames(m,60,"car.png");report(m,"car");ASSERT_ROOM("car");
    key(m,SDLK_RIGHT);frames(m,10,NULL);printf("preview=%s\n",fem_preview_car(m));assert(!strcmp(fem_preview_car(m),"RX7"));
    key(m,SDLK_RETURN);FemRequest r=frames(m,2,NULL);
    printf("request=%d event=%d car=%s track=%s laps=%d difficulty=%d\n",r.kind,r.event_id,r.car,r.track,r.laps,r.difficulty);
    assert(r.kind==FEM_REQ_QUICK_RACE && r.event_id==4011 && r.laps==4 && r.difficulty==2 && !strcmp(r.car,"RX7"));
    RrOptions defaults=rr_options_default();
    assert(r.rules.reverse==1 && r.rules.opponents==3 && r.rules.traffic==1 /* Minimum in a new profile */ &&
           r.rules.catch_up==defaults.catch_up && r.rules.lap_knockout==0);
    PostRace *post=pr_create(argv[1]);PostRaceInfo info={.event_id=4001,.finish_place=1,.seconds=62.34};strcpy(info.car,"MIATA");
    pr_open(post,&info);
    for(int n=0;n<60;n++){pr_update(post,1.0f/30);rhi_frame_begin(NULL);static const float black[4]={0,0,0,1};rhi_cmd_clear_main(black,1);pr_draw(post,W,H);if(n==59){char out[600];snprintf(out,sizeof out,"%s/results.png",dir);save(out,W,H);}rhi_frame_end();}
    printf("results open=%d status=%s\n",pr_is_open(post),pr_status(post));
    SDL_Event next={0};next.type=SDL_KEYDOWN;next.key.keysym.sym=SDLK_RETURN;pr_event(post,&next,NULL);
    for(int n=0;n<60;n++){pr_update(post,1.0f/30);rhi_frame_begin(NULL);static const float black[4]={0,0,0,1};rhi_cmd_clear_main(black,1);pr_draw(post,W,H);if(n==59){char out[600];snprintf(out,sizeof out,"%s/postmenu.png",dir);save(out,W,H);}rhi_frame_end();}
    printf("postmenu open=%d status=%s\n",pr_is_open(post),pr_status(post));assert(pr_is_open(post) && !pr_status(post)[0]);
    pr_event(post,&next,NULL);assert(pr_update(post,0)==PR_ACT_RESTART);pr_destroy(post);
    fem_open(m,FEM_SCR_QR_TRACK);click(m,win,594,664) /* authored help-bar Back pill */;frames(m,30,NULL);assert(fem_screen(m)==FEM_SCR_QR_MODE);
    {   /* M6 career Car Lot (UI_CareerCarLot.fng): browse, must-buy Back block, two-step buy (touch), owned car */
        FeLotCar lot[2]={{"MIATA",0,0,1,1,{.093f,.030f,.405f}},{"RX7",0,0,1,1,{.308f,.275f,.361f}}};
        fem_open_lot(m,lot,2,1,0);frames(m,60,"lot.png");report(m,"lot");assert(fem_visual_available(m));
        key(m,SDLK_RIGHT);frames(m,15,NULL);assert(!strcmp(fem_preview_car(m),"RX7"));
        fem_set_current(m,"RX7",NULL);
        click(m,win,594,664);frames(m,30,"lot_must_buy.png") /* help-bar Back pill */;assert(fem_screen(m)==FEM_SCR_CAREER_LOT);
        click(m,win,480,360);frames(m,30,"lot_confirm.png");
        /* The purchase question receives native touches, never the duplicate
         * mouse pair. Only the first answer in one event poll can win. */
        assert(fem_lot_confirming(m) && !fem_browse(m));
        click(m,win,255,471);
        assert(frames(m,15,NULL).kind==FEM_REQ_NONE && fem_lot_confirming(m));
        SDL_Event finger={0},back={0};
        finger.type=SDL_FINGERDOWN;finger.tfinger.fingerId=3;
        finger.tfinger.x=170.f/640;finger.tfinger.y=314.f/480;
        back.type=SDL_MOUSEBUTTONDOWN;back.button.button=SDL_BUTTON_RIGHT;
        fem_event(m,&finger,win);
        assert(frames(m,10,NULL).kind==FEM_REQ_NONE && fem_lot_confirming(m));
        fem_event(m,&back,win);
        finger.type=SDL_FINGERUP;fem_event(m,&finger,win);
        assert(frames(m,15,NULL).kind==FEM_REQ_NONE && !fem_lot_confirming(m));
        click(m,win,480,360);frames(m,15,NULL);
        assert(fem_lot_confirming(m) && !fem_browse(m));
        finger_click(m,win,170.f/640,314.f/480);
        fem_event(m,&back,win);
        click(m,win,255,471);
        FemRequest b=frames(m,15,NULL);
        printf("lot request=%d car=%s\n",b.kind,b.car);assert(b.kind==FEM_REQ_LOT_BUY && !strcmp(b.car,"RX7"));
        assert(frames(m,10,NULL).kind==FEM_REQ_NONE);
        lot[0].owned=1;fem_open_lot(m,lot,2,0,12345);key(m,SDLK_LEFT);frames(m,1,NULL);key(m,SDLK_RETURN);frames(m,30,"lot_same_car.png");
        key(m,SDLK_ESCAPE);assert(frames(m,2,NULL).kind==FEM_REQ_CAREER_ROAM);
    }
    lot_logo_check(argv[1]);
    perf_preview_check(m);
    worldmap_checks(m,win,argv[1]);
    /* Direct World Map opening must load its own map/player art without a preceding QR visit. */
    FeMenu *standalone=fem_create(argv[1],&cat,1);assert(standalone);
    worldmap_checks(standalone,win,argv[1]);fem_destroy(standalone);
    pause_worldmap_checks(argv[1]);
    sms_check(m,win,argv[1]);
    quit_check(argv[1],&cat);
    bar_screens_check(win,argv[1],&cat,dir);
    printf("fe_screens_check: PASS\n");
    fem_destroy(m);
    rhi_device_destroy();
    return 0;
}

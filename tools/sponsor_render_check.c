/* Retail sponsor art, touch routing and credited post-race bonus. */
#include "fe_menu.h"
#include "postrace.h"
#include "race.h"
#include "rhi_gl.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <png.h>
static int checks;
#define CK(x) do {checks++; assert(x);} while(0)
static void save(const char *path, int w, int h) {
    unsigned char *px = malloc((size_t)w * h * 3);
    if (rhi_read_pixels(0, 0, w, h, RHI_READ_RGB8, px, 0) != RHI_OK) { printf("read failed\n"); free(px); return; }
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

static void draw(FeMenu *m,const char *root,const char *name) {
    for(int f=0;f<60;f++) {
        fem_update(m,1.f/30);rhi_frame_begin(NULL);fem_draw(m,960,720);
        if(f==59) {char path[768];snprintf(path,sizeof path,"%s/%s.png",root,name);save(path,960,720);}
        rhi_frame_end();CK(fem_visual_available(m));
    }
}
static FemRequest tap(FeMenu *m,SDL_Window *win,int x,int y) {
    SDL_Event e={0};e.type=SDL_MOUSEBUTTONDOWN;e.button.button=SDL_BUTTON_LEFT;e.button.which=SDL_TOUCH_MOUSEID;e.button.x=x;e.button.y=y;
    fem_event(m,&e,win);e.type=SDL_MOUSEBUTTONUP;fem_event(m,&e,win);return fem_update(m,.04f);
}
static void detail_rows(FeMenu *m,char rows[9][1024]) {
    memset(rows,0,9*1024);
    for(int i=0;i<9;i++) {
        const char *text=fem_sponsor_bound_text(m,0xfcc58ddau+(uint32_t)i);
        CK(text);snprintf(rows[i],1024,"%s",text?text:"");
    }
}
static FemRequest drag(FeMenu *m,SDL_Window *win,int x0,int y0,int x1,int y1) {
    SDL_Event e={0};e.type=SDL_MOUSEBUTTONDOWN;e.button.button=SDL_BUTTON_LEFT;
    e.button.which=SDL_TOUCH_MOUSEID;e.button.x=x0;e.button.y=y0;fem_event(m,&e,win);
    e=(SDL_Event){0};e.type=SDL_MOUSEMOTION;e.motion.which=SDL_TOUCH_MOUSEID;
    e.motion.x=x1;e.motion.y=y1;fem_event(m,&e,win);
    e=(SDL_Event){0};e.type=SDL_MOUSEBUTTONUP;e.button.button=SDL_BUTTON_LEFT;
    e.button.which=SDL_TOUCH_MOUSEID;e.button.x=x1;e.button.y=y1;fem_event(m,&e,win);
    return fem_update(m,.04f);
}
int main(int argc,char **argv) {
    CK(argc==3);CK(SDL_Init(SDL_INIT_VIDEO)==0);
    rhi_prepare_window(RHI_BACKEND_DEFAULT);
    SDL_Window *win=SDL_CreateWindow("Sponsor check",0,0,960,720,rhi_window_flags(RHI_BACKEND_DEFAULT)|SDL_WINDOW_HIDDEN);
    CK(win);RhiDeviceDesc dev={RHI_BACKEND_DEFAULT,0,win};CK(rhi_device_create(&dev)==RHI_OK);
    static CareerData cd;CareerState state;CK(cd_load(&cd,argv[1]));
    cr_new(&state,&cd,"GOLF");state.stage=2;state.bank=1250;
    /* Contracts open after a stage world win; zero average reputation keeps Eurolite locked. */
    for (int i=0;i<cd.nrace;i++) if (cd.race[i].stage==2 && cd.race[i].category==CD_CAT_WORLD && !cd.race[i].suv) {
        state.rec[0]=(CrRaceRec){.hash=cd.race[i].name_hash,.flags=CR_REC_WON};state.nrec=1;state.won=1;break;
    }
    CK(state.nrec==1 && cr_sponsor_eligible(&state,&cd,0) && !cr_sponsor_eligible(&state,&cd,1));
    FeMenu *menu=fem_create(argv[1],NULL,0);CK(menu);
    fem_open_sponsor(menu,&cd,&state);draw(menu,argv[2],"render-popup");
    CK(tap(menu,win,773,451).kind==FEM_REQ_NONE);draw(menu,argv[2],"render-choice");
    /* Up/down arrows and rail use the real 960x720 pointer route. */
    char first[9][1024],current[9][1024],next[9][1024];
    detail_rows(menu,first);
    CK(tap(menu,win,447,344).kind==FEM_REQ_NONE);detail_rows(menu,current);
    CK(!memcmp(first,current,sizeof first));
    CK(tap(menu,win,447,602).kind==FEM_REQ_NONE);detail_rows(menu,current);
    CK(memcmp(first,current,sizeof first)!=0);
    for(int i=0;i<8;i++)CK(!strcmp(first[i+1],current[i]));
    CK(tap(menu,win,447,470).kind==FEM_REQ_NONE);detail_rows(menu,next);
    CK(!memcmp(current,next,sizeof current));
    CK(drag(menu,win,447,602,480,360).kind==FEM_REQ_NONE);detail_rows(menu,next);
    CK(!memcmp(current,next,sizeof current));
    CK(drag(menu,win,480,360,447,602).kind==FEM_REQ_NONE);detail_rows(menu,next);
    CK(!memcmp(current,next,sizeof current));
    int steps=1,clamped=0;
    for(int i=0;i<100;i++) {
        CK(tap(menu,win,447,602).kind==FEM_REQ_NONE);detail_rows(menu,next);
        if(!memcmp(current,next,sizeof current)){clamped=1;break;}
        for(int j=0;j<8;j++)CK(!strcmp(current[j+1],next[j]));
        memcpy(current,next,sizeof current);steps++;
    }
    CK(clamped && steps>1);
    CK(tap(menu,win,447,602).kind==FEM_REQ_NONE);detail_rows(menu,next);
    CK(!memcmp(current,next,sizeof current));
    while(steps-- > 0)CK(tap(menu,win,447,344).kind==FEM_REQ_NONE);
    detail_rows(menu,current);CK(!memcmp(first,current,sizeof first));
    CK(tap(menu,win,447,344).kind==FEM_REQ_NONE);detail_rows(menu,current);
    CK(!memcmp(first,current,sizeof first));
    CK(tap(menu,win,780,360).kind==FEM_REQ_NONE); /* locked Eurolite */
    CK(tap(menu,win,480,360).kind==FEM_REQ_NONE);
    CK(tap(menu,win,180,360).kind==FEM_REQ_NONE); /* Streetglow */
    FemRequest req=tap(menu,win,480,360);
    CK(req.kind==FEM_REQ_SPONSOR_SIGN && req.sponsor_index==0);
    CK(cr_sponsor_choose(&state,&cd,req.sponsor_index));
    fem_sponsor_signed(menu,state.bank);draw(menu,argv[2],"render-signed");
    const char *signing = fem_sponsor_bound_text(menu,0xf25b6bbau);
    const char *url = fem_sponsor_bound_text(menu,0x7d8e1791u);
    const char *purse = fem_sponsor_bound_text(menu,0x195d8d22u);
    CK(signing && !strcmp(signing,"$1275"));
    CK(url && !strcmp(url,"$1100"));
    CK(purse && !strcmp(purse,"$900"));
    const char *description = fem_sponsor_bound_text(menu,0xf13cef3fu);
    CK(description && strstr(description,"Circuit"));
    /* The same rail on the signed contract must not close the page. */
    detail_rows(menu,first);
    CK(tap(menu,win,447,602).kind==FEM_REQ_NONE);detail_rows(menu,current);
    CK(memcmp(first,current,sizeof first)!=0);
    for(int k=0;k<8;k++)CK(!strcmp(first[k+1],current[k]));
    CK(tap(menu,win,447,344).kind==FEM_REQ_NONE);detail_rows(menu,current);
    CK(!memcmp(first,current,sizeof first));
    CK(state.bank==2525);CK(tap(menu,win,480,360).kind==FEM_REQ_CAREER_ROAM);
    fem_destroy(menu);
    PostRace *post=pr_create(argv[1]);CK(post);
    PostRaceInfo info={.kind=N2_RACE_CIRCUIT,.career=1,.finish_place=1,.seconds=60,
        .reward={.available=1,.cash=900,.reputation=100}};strcpy(info.car,"GOLF"); strcpy(info.profile,"DRIVER");
    pr_open(post,&info);
    SDL_Event e={0};e.type=SDL_KEYDOWN;e.key.keysym.sym=SDLK_RETURN;
    pr_event(post,&e,win);pr_update(post,0);CK(pr_screen(post)==PR_SCREEN_REWARD);
    for(int f=0;f<60;f++) {
        pr_update(post,1.f/30);rhi_frame_begin(NULL);static const float black[4]={0,0,0,1};rhi_cmd_clear_main(black,1);pr_draw(post,960,720);
        if(f==59){char path[768];snprintf(path,sizeof path,"%s/render-sponsor-purse.png",argv[2]);save(path,960,720);}
        rhi_frame_end();CK(!pr_status(post)[0]);
    }
    CK(!strcmp(pr_bound_text(post,0x18d97a24u),"900"));
    /* 6699bc9a binds the player profile on the reward page. */
    CK(!strcmp(pr_bound_text(post,0xeb406fecu),"DRIVER"));
    pr_destroy(post);rhi_device_destroy();SDL_DestroyWindow(win);SDL_Quit();
    printf("sponsor_render_check: %d checks PASS (240 rendered frames)\n",checks);return 0;
}

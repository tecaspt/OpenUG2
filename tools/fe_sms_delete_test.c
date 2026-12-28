/* Menu Delete dispatch, confirmation, selection, and host failure handling. */
#include "fe_menu.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <SDL.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#include "gui_view.h"
#include "ugui/ugui_assets.h"

static CareerState state;
static int fail_save;
static int read_sms(void *u,uint32_t h) { return cr_sms_read(u,h); }
static int delete_sms(void *u,uint32_t h) { return !fail_save && cr_sms_delete(u,h); }
static void key(FeMenu *m, SDL_Keycode keycode) {
    SDL_Event e; memset(&e,0,sizeof e); e.type=SDL_KEYDOWN; e.key.keysym.sym=keycode;
    fem_event(m,&e,NULL); fem_update(m,.04f);
}
static void pad(FeMenu *m, int button) {
    SDL_Event e; memset(&e,0,sizeof e); e.type=SDL_CONTROLLERBUTTONDOWN; e.cbutton.button=button;
    fem_event(m,&e,NULL); fem_update(m,.04f);
}
static void settle(FeMenu *m) { for(int i=0;i<8;i++) fem_update(m,.04f); }
static void tap(FeMenu *m,SDL_Window *win,float x,float y) {
    SDL_Event e={0}; e.type=SDL_MOUSEBUTTONDOWN; e.button.which=SDL_TOUCH_MOUSEID; e.button.button=SDL_BUTTON_LEFT;
    e.button.x=(int)x; e.button.y=(int)y; fem_event(m,&e,win); fem_update(m,.04f);
    e.type=SDL_MOUSEBUTTONUP; fem_event(m,&e,win); fem_update(m,.04f);
}
static uint32_t selected(FeMenu *m) {
    const FeSmsItem *i=fe_sms_text(fem_sms_state(m)); return i ? cd_hash(i->name) : 0;
}
int main(void) {
    static CareerData cd;
    mkdir("build/scratch/sms-test-config",0700);
    mkdir("build/scratch/sms-test-data",0700);
    char cwd[1024], config[1200], data[1200]; assert(getcwd(cwd,sizeof cwd));
    snprintf(config,sizeof config,"%s/build/scratch/sms-test-config",cwd);
    snprintf(data,sizeof data,"%s/build/scratch/sms-test-data",cwd);
    setenv("XDG_CONFIG_HOME",config,1); setenv("XDG_DATA_HOME",data,1);
    setenv("SDL_VIDEODRIVER","offscreen",0);
    assert(SDL_Init(SDL_INIT_TIMER|SDL_INIT_VIDEO)==0);
    SDL_Window *win=SDL_CreateWindow("mailbox test",0,0,640,480,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN);
    assert(win); SDL_GLContext ctx=SDL_GL_CreateContext(win); assert(ctx);
    const char *root=getenv("OPENUG2_DATA"); int retail=root && *root;
    if(!retail) root="build/scratch/missing-data";
    const char *names[]={"SMS_A","SMS_B","SMS_C"};
    cd.nsms=3; for(int i=0;i<3;i++) {
        snprintf(cd.sms[i].name,sizeof cd.sms[i].name,"%s",names[i]);
        cd.sms[i].name_hash=cd_hash(names[i]);
        assert(cr_sms_receive(&state,cd.sms[i].name_hash,0));
    }
    FeMenu *m=fem_create(root,NULL,0); assert(m);
    fem_set_sms_delete(m,delete_sms);
    fem_open_sms(m,&cd,&state,read_sms,&state);
    assert(selected(m)==cd_hash("SMS_C"));
    if(retail) {
    /* The visible Delete pill of the help bar, tapped the way SDL reports a finger to the menus. */
    float x=0,y=0,bx=0,by=0;
    fem_draw(m,640,480);
    assert(fem_bar_point(m,GV_BAR_DELETE,&x,&y) && fem_bar_point(m,GV_BAR_BACK,&bx,&by));
    printf("fe_sms_delete_test: Delete pill at %.0f,%.0f, Back at %.0f,%.0f\n",x,y,bx,by);
    assert(fabsf(x-bx)>=144 || fabsf(y-by)>=23);
    tap(m,win,x,y); assert(fem_sms_delete_question(m));
    GdSpec spec; float bounds[4]; gd_spec(&spec,GD_SMS_DELETE,NULL); gd_spec_button_extent(&spec,1,bounds);
    tap(m,win,320+(bounds[0]+bounds[2])/2,240+(bounds[1]+bounds[3])/2); settle(m);
    assert(!fem_sms_delete_question(m) && !state.sms[2].deleted);
    } else puts("fe_sms_delete_test: SKIP retail touch (OPENUG2_DATA unset)");
    key(m,SDLK_DELETE); assert(fem_sms_delete_question(m));
    key(m,SDLK_RETURN); settle(m);
    assert(!fem_sms_delete_question(m) && !state.sms[2].deleted && selected(m)==cd_hash("SMS_C"));
    pad(m,SDL_CONTROLLER_BUTTON_X); assert(fem_sms_delete_question(m));
    pad(m,SDL_CONTROLLER_BUTTON_B); settle(m);
    assert(!state.sms[2].deleted && selected(m)==cd_hash("SMS_C"));
    key(m,SDLK_RETURN); assert(fe_sms_showing(fem_sms_state(m)));
    key(m,SDLK_ESCAPE); assert(!fe_sms_showing(fem_sms_state(m)));
    key(m,SDLK_DOWN); assert(selected(m)==cd_hash("SMS_B"));
    fail_save=1; key(m,SDLK_DELETE); key(m,SDLK_LEFT); key(m,SDLK_RETURN); settle(m);
    assert(!state.sms[1].deleted && selected(m)==cd_hash("SMS_B"));
    fail_save=0; key(m,SDLK_DELETE); key(m,SDLK_LEFT); key(m,SDLK_RETURN); settle(m);
    assert(state.sms[1].deleted && selected(m)==cd_hash("SMS_C"));
    key(m,SDLK_DELETE); key(m,SDLK_LEFT); key(m,SDLK_RETURN); settle(m);
    assert(state.sms[2].deleted && selected(m)==cd_hash("SMS_A"));
    key(m,SDLK_DELETE); key(m,SDLK_LEFT); key(m,SDLK_RETURN); settle(m);
    assert(state.sms[0].deleted && !selected(m));
    key(m,SDLK_DELETE); assert(!fem_sms_delete_question(m));
    fem_destroy(m); SDL_GL_DeleteContext(ctx); SDL_DestroyWindow(win); SDL_Quit(); puts("fe_sms_delete_test: PASS"); return 0;
}

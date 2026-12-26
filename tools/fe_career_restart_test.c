/* Career overwrite is modal and delivers only the existing new-career request. */
#include "fe_menu.h"
#include "gui_dialog.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static FemRequest settle(FeMenu *m) {
    FemRequest r={0};
    for(int i=0;i<20;i++) {
        FemRequest next=fem_update(m,.04f);
        if(next.kind!=FEM_REQ_NONE) { assert(r.kind==FEM_REQ_NONE); r=next; }
    }
    return r;
}
static void key(FeMenu *m,int code) {
    SDL_Event e; memset(&e,0,sizeof e);
    e.type=SDL_KEYDOWN; e.key.keysym.sym=code; fem_event(m,&e,NULL);
}
static void pad(FeMenu *m,int button) {
    SDL_Event e; memset(&e,0,sizeof e);
    e.type=SDL_CONTROLLERBUTTONDOWN; e.cbutton.button=button; fem_event(m,&e,NULL);
}
static FeMenu *career(int saved) {
    FeMenu *m=fem_create("/missing",NULL,0); assert(m);
    fem_set_career(m,1,saved); fem_open(m,FEM_SCR_CAREER);
    assert(settle(m).kind==FEM_REQ_NONE);
    key(m,SDLK_RIGHT); assert(settle(m).kind==FEM_REQ_NONE);
    key(m,SDLK_RETURN);
    return m;
}
static void pointer(FeMenu *m,SDL_Window *win,int touch,int yes) {
    SDL_Event e; memset(&e,0,sizeof e);
    if(touch) {
        e.type=SDL_FINGERDOWN; e.tfinger.x=(yes?170.f:470.f)/640.f; e.tfinger.y=314.f/480.f;
    } else {
        e.type=SDL_MOUSEBUTTONDOWN; e.button.button=SDL_BUTTON_LEFT;
        e.button.x=yes?170:470; e.button.y=314;
    }
    fem_event(m,&e,win);
}
int main(void) {
    GdSpec spec; GuiDialog d;
    gd_spec(&spec,GD_CAREER_OVERWRITE,NULL);
    assert(!strcmp(spec.package,"GenericDialog_SMALL.fng"));
    assert(spec.message_key==0x4E20C880u && !strcmp(spec.message,"Overwrite Existing Save Game?"));
    assert(!strcmp(spec.label[0],"Yes") && !strcmp(spec.label[1],"No") && spec.initial_focus==1);
    gd_open(&d,&spec); gd_input(&d,GD_IN_LEFT); gd_input(&d,GD_IN_BACK); gd_update(&d,1);
    assert(gd_poll(&d)==GD_RES_SECOND && gd_poll(&d)==GD_RES_NONE);
    assert(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_TIMER)==0);
    mkdir("build/scratch/career_restart",0700);
    assert(setenv("XDG_CONFIG_HOME","build/scratch/career_restart",1)==0);
    assert(setenv("XDG_DATA_HOME","build/scratch/career_restart",1)==0);
    SDL_Window *win=SDL_CreateWindow("career test",0,0,640,480,SDL_WINDOW_HIDDEN); assert(win);
    for(int mode=0;mode<8;mode++) {
        FeMenu *m=career(1); assert(settle(m).kind==FEM_REQ_NONE);
        /* The next accept is No, including controller input; Back stays No after selecting Yes. */
        if(mode==0) key(m,SDLK_RETURN);
        if(mode==1) { key(m,SDLK_LEFT); key(m,SDLK_ESCAPE); }
        if(mode==2) pad(m,SDL_CONTROLLER_BUTTON_A);
        if(mode==3) { pad(m,SDL_CONTROLLER_BUTTON_DPAD_LEFT); pad(m,SDL_CONTROLLER_BUTTON_B); }
        if(mode>=4) pointer(m,win,mode>=6,mode&1);
        FemRequest r=settle(m);
        assert(r.kind==((mode==5 || mode==7)?FEM_REQ_CAREER:FEM_REQ_NONE));
        if(r.kind==FEM_REQ_CAREER) assert(r.event_id==1);
        assert(settle(m).kind==FEM_REQ_NONE);
        fem_destroy(m);
    }
    FeMenu *m=career(1); assert(settle(m).kind==FEM_REQ_NONE);
    key(m,SDLK_LEFT); key(m,SDLK_RETURN);
    FemRequest r=settle(m); assert(r.kind==FEM_REQ_CAREER && r.event_id==1);
    assert(settle(m).kind==FEM_REQ_NONE); fem_destroy(m);
    m=career(0); r=settle(m); assert(r.kind==FEM_REQ_CAREER && r.event_id==1); fem_destroy(m);
    m=fem_create("/missing",NULL,0); assert(m); fem_set_career(m,1,1); fem_open(m,FEM_SCR_CAREER);
    assert(settle(m).kind==FEM_REQ_NONE); key(m,SDLK_RETURN); r=settle(m);
    assert(r.kind==FEM_REQ_CAREER && r.event_id==0); fem_destroy(m);
    SDL_DestroyWindow(win); SDL_Quit(); puts("fe_career_restart_test: OK"); return 0;
}

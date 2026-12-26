/* Create Profile: actual menu input/storage, plus installed MC_Main bindings. */
#include "fe_menu.h"
#include "gui_view.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static int checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); } } while (0)
static void key(FeMenu *m, SDL_Keycode k) {
    SDL_Event e; memset(&e,0,sizeof e); e.type=SDL_KEYDOWN;e.key.keysym.sym=k;fem_event(m,&e,NULL);
}
static void text(FeMenu *m, const char *s) {
    SDL_Event e; memset(&e,0,sizeof e);e.type=SDL_TEXTINPUT;snprintf(e.text.text,sizeof e.text.text,"%s",s);fem_event(m,&e,NULL);
}
static void frames(FeMenu *m) { for(int i=0;i<30;i++)fem_update(m,.04f); }
static void open_create(FeMenu *m) {
    fem_open(m,FEM_SCR_PROFILE);frames(m);key(m,SDLK_RETURN);frames(m);
    CHECK(fem_create_profile_dialog(m));
    CHECK(fem_profile_edit_name(m) && !*fem_profile_edit_name(m));
}
static void assets(void) {
    const char *root=getenv("OPENUG2_DATA");
    if (!root || !*root) { puts("installed asset checks skipped: OPENUG2_DATA unset"); return; }
    UgAssets *a=calloc(1,sizeof *a); GvDialog *v=calloc(1,sizeof *v); char err[256],name[ST_NAME_MAX+1]="Driver";
    CHECK(a && v); if(!a || !v)exit(1);
    CHECK(ug_assets_open(a,root,NULL,err,sizeof err));
    GdSpec spec; GuiDialog d;gd_spec(&spec,GD_CREATE_PROFILE,NULL);spec.entry=name;gd_open(&d,&spec);
    CHECK(gv_dialog_open(v,a,&d));
    if(v->open) {
        for(int i=0;i<30;i++)gv_dialog_sync(v,&d,40);
        UgScene *sc=&v->scr.scene;
        CHECK(!strcmp(sc->nodes[v->title].text_override,"Create Profile"));
        CHECK(!strcmp(sc->nodes[v->msg].text_override,"Enter Name:"));
        CHECK(sc->nodes[v->entry].text_override==name);
        CHECK(sc->nodes[v->title].visible && sc->nodes[v->title].wcolor.a>0);
        CHECK(sc->nodes[v->msg].visible && sc->nodes[v->msg].wcolor.a>0);
        CHECK(sc->nodes[v->entry].visible && sc->nodes[v->entry].wcolor.a>0);
        CHECK(sc->nodes[ug_scene_find_name(sc,0xb8a7c6ccu)].app_hidden);
    }
    gv_dialog_close(v);ug_assets_close(a);free(v);free(a);
}
int main(void) {
    char dir[]="build/scratch/create-profile-XXXXXX",profiles[256],config[256];
    if(!mkdtemp(dir))return 1;
    snprintf(profiles,sizeof profiles,"%s/profiles",dir);snprintf(config,sizeof config,"%s/config.ini",dir);
    FeMenu *m=fem_create("/nonexistent-openug2-data",NULL,0);
    CHECK(m && fem_set_storage(m,config,profiles)==ST_OK);
    open_create(m);text(m,"Ana");CHECK(!strcmp(fem_profile_edit_name(m),"Ana"));
    key(m,SDLK_BACKSPACE);CHECK(!strcmp(fem_profile_edit_name(m),"An"));
    text(m,"a");key(m,SDLK_RETURN);frames(m);
    CHECK(!fem_create_profile_dialog(m) && !fem_profile_edit_name(m));
    CHECK(fem_profile_handle(m)->persisted && !strcmp(fem_current_profile(m)->name,"Ana"));
    CHECK(st_profile_status(profiles,"Ana")==ST_OK);
    open_create(m);text(m,"Ana");key(m,SDLK_RETURN);frames(m);
    CHECK(fem_create_profile_dialog(m) && !strcmp(fem_profile_edit_name(m),"Ana"));
    CHECK(fem_profile_handle(m)->last_error==ST_E_ARG && fem_profile_handle(m)->count==1);
    key(m,SDLK_ESCAPE);frames(m);CHECK(!fem_create_profile_dialog(m));
    CHECK(!strcmp(fem_current_profile(m)->name,"Ana"));
    open_create(m);key(m,SDLK_RETURN);frames(m);CHECK(fem_create_profile_dialog(m));
    text(m,"bad/name");key(m,SDLK_RETURN);frames(m);CHECK(fem_create_profile_dialog(m));
    CHECK(fem_profile_handle(m)->count==1);key(m,SDLK_ESCAPE);frames(m);
    open_create(m);text(m,"123456789012345");text(m,"6");CHECK(strlen(fem_profile_edit_name(m))==ST_NAME_MAX);
    key(m,SDLK_ESCAPE);frames(m);CHECK(st_profile_status(profiles,"123456789012345")==ST_E_NOTFOUND);
    open_create(m);text(m,"Jos\xc3\xa9");key(m,SDLK_BACKSPACE);CHECK(!strcmp(fem_profile_edit_name(m),"Jos"));
    SDL_Event e;memset(&e,0,sizeof e);e.type=SDL_CONTROLLERBUTTONDOWN;e.cbutton.button=SDL_CONTROLLER_BUTTON_A;
    fem_event(m,&e,NULL);CHECK(!fem_create_profile_dialog(m) && !strcmp(fem_profile_edit_name(m),"Jos"));
    text(m,"e");key(m,SDLK_RETURN);frames(m);CHECK(st_profile_status(profiles,"Jose")==ST_OK);
    open_create(m);text(m,"Touch");e.type=SDL_FINGERDOWN;fem_event(m,&e,NULL);
    CHECK(!fem_create_profile_dialog(m) && !strcmp(fem_profile_edit_name(m),"Touch"));
    key(m,SDLK_ESCAPE);frames(m);CHECK(st_profile_status(profiles,"Touch")==ST_E_NOTFOUND);
    /* A controller opening Create starts on the keyboard page. */
    fem_open(m,FEM_SCR_PROFILE);frames(m);e.type=SDL_CONTROLLERBUTTONDOWN;e.cbutton.button=SDL_CONTROLLER_BUTTON_A;
    fem_event(m,&e,NULL);frames(m);CHECK(!fem_create_profile_dialog(m) && fem_profile_edit_name(m));
    key(m,SDLK_ESCAPE);frames(m);
    /* The tap that switches is over with its release. */
    open_create(m);e.type=SDL_MOUSEMOTION;e.motion.which=SDL_TOUCH_MOUSEID;fem_event(m,&e,NULL);
    CHECK(!fem_create_profile_dialog(m) && fem_name_tap(m));
    memset(&e,0,sizeof e);e.type=SDL_MOUSEBUTTONDOWN;e.button.which=SDL_TOUCH_MOUSEID;fem_event(m,&e,NULL);CHECK(fem_name_tap(m));
    e.type=SDL_MOUSEBUTTONUP;fem_event(m,&e,NULL);CHECK(!fem_name_tap(m));
    key(m,SDLK_ESCAPE);frames(m);
    /* The mouse: only the sheet's Back caption answers. */
    SDL_setenv("SDL_VIDEODRIVER","dummy",1);CHECK(SDL_Init(SDL_INIT_VIDEO)==0);
    SDL_Window *win=SDL_CreateWindow("create-profile",0,0,1280,960,SDL_WINDOW_HIDDEN);CHECK(win!=NULL);
    fem_open(m,FEM_SCR_PROFILE);key(m,SDLK_UP);open_create(m);text(m,"Mouse");
    memset(&e,0,sizeof e);e.type=SDL_MOUSEBUTTONDOWN;e.button.button=SDL_BUTTON_LEFT;e.button.x=640;e.button.y=480;
    fem_event(m,&e,win);frames(m);CHECK(fem_create_profile_dialog(m) && !strcmp(fem_profile_edit_name(m),"Mouse"));
    e.button.x=180;e.button.y=912;fem_event(m,&e,win);frames(m);CHECK(!fem_create_profile_dialog(m) && !fem_profile_edit_name(m));
    SDL_DestroyWindow(win);SDL_Quit();
    CHECK(st_profile_delete(profiles,"Ana")==ST_OK);CHECK(st_profile_delete(profiles,"Jose")==ST_OK);
    fem_destroy(m);unlink(config);rmdir(profiles);rmdir(dir);
    assets();
    printf("fe-create-profile-test: %d checks, %d failures\n",checks,failures);
    return failures!=0;
}

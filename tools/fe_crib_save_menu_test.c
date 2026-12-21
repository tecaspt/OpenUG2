#include "fe_menu.h"
#include "fe_crib_save.h"
#include <stdio.h>
#include <string.h>
static int checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); } } while (0)
static FemRequest press(FeMenu *m, SDL_Keycode key) {
    SDL_Event e; memset(&e,0,sizeof e); e.type=SDL_KEYDOWN; e.key.keysym.sym=key;
    fem_event(m,&e,NULL); return fem_update(m,.04f);
}
int main(void) {
    FeMenu *m=fem_create("/nonexistent-openug2-data",NULL,0); CHECK(m!=NULL);
    if (!m) return 1;
    fem_open_crib(m); fem_open_crib_save(m,"Driver",0,1);
    CHECK(fem_crib_save_page(m)==FCS_CONFIRM);
    CHECK(press(m,SDLK_ESCAPE).kind==FEM_REQ_NONE && fem_crib_save_page(m)==FCS_CONFIRM);
    CHECK(press(m,SDLK_RETURN).kind==FEM_REQ_NONE && fem_crib_save_page(m)==FCS_CLOSED);
    fem_open_crib_save(m,"Driver",0,1);
    CHECK(press(m,SDLK_LEFT).kind==FEM_REQ_NONE);
    CHECK(press(m,SDLK_RETURN).kind==FEM_REQ_NONE && fem_crib_save_page(m)==FCS_OVERWRITE);
    CHECK(press(m,SDLK_RETURN).kind==FEM_REQ_NONE && fem_crib_save_page(m)==FCS_OVERWRITE_NO);
    CHECK(fem_update(m,.04f).kind==FEM_REQ_NONE && fem_crib_save_page(m)==FCS_RECONFIRM);
    CHECK(fem_update(m,.04f).kind==FEM_REQ_NONE && fem_crib_save_page(m)==FCS_CONFIRM);
    CHECK(press(m,SDLK_RETURN).kind==FEM_REQ_NONE && fem_crib_save_page(m)==FCS_CLOSED);
    fem_open_crib_save(m,"Driver",0,1);
    press(m,SDLK_LEFT); press(m,SDLK_RETURN); press(m,SDLK_LEFT);
    CHECK(press(m,SDLK_RETURN).kind==FEM_REQ_NONE && fem_crib_save_page(m)==FCS_OVERWRITE_YES);
    CHECK(fem_update(m,.04f).kind==FEM_REQ_NONE && fem_crib_save_page(m)==FCS_REQUEST);
    CHECK(fem_update(m,.04f).kind==FEM_REQ_CRIB_SAVE_WRITE && fem_crib_save_page(m)==FCS_PENDING);
    CHECK(fem_update(m,.04f).kind==FEM_REQ_NONE);
    fem_crib_save_result(m,0); CHECK(fem_crib_save_page(m)==FCS_DELIVER);
    CHECK(fem_update(m,.04f).kind==FEM_REQ_NONE && fem_crib_save_page(m)==FCS_RESULT);
    int waiting=1;
    for(int i=0;i<60;i++) if(fem_update(m,.04f).kind!=FEM_REQ_NONE || fem_crib_save_page(m)!=FCS_RESULT) waiting=0;
    CHECK(waiting);
    CHECK(press(m,SDLK_ESCAPE).kind==FEM_REQ_NONE && fem_crib_save_page(m)==FCS_RESULT);
    CHECK(press(m,SDLK_RETURN).kind==FEM_REQ_NONE && fem_crib_save_page(m)==FCS_FINISH);
    CHECK(fem_update(m,.04f).kind==FEM_REQ_NONE && fem_crib_save_page(m)==FCS_FINISH);
    CHECK(fem_update(m,.04f).kind==FEM_REQ_NONE && fem_crib_save_page(m)==FCS_CLOSED);
    fem_open_crib_save(m,"Driver",1,1);
    CHECK(fem_update(m,.04f).kind==FEM_REQ_NONE);
    CHECK(fem_update(m,.04f).kind==FEM_REQ_CRIB_SAVE_WRITE);
    fem_crib_save_result(m,1);
    CHECK(fem_update(m,.04f).kind==FEM_REQ_NONE && fem_crib_save_page(m)==FCS_FINISH);
    fem_update(m,.04f); fem_update(m,.04f);
    CHECK(fem_crib_save_page(m)==FCS_CLOSED && fem_screen(m)==FEM_SCR_CRIB);
    fem_destroy(m);
    printf("fe_crib_save_menu_test: %d checks, %d failures\n",checks,failures);
    return failures!=0;
}

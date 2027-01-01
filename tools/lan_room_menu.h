/* Interactive room flow with the in-memory transport fixture above. */
#ifndef OPENUG2_LAN_ROOM_MENU_TEST_H
#define OPENUG2_LAN_ROOM_MENU_TEST_H
#include "fe_menu.h"
#include "fe_lan.h"
#include "gui_dialog.h"
#include <SDL.h>

void fem_test_lan_select(FeMenu *,Lan *,const GameCatalog *,const LanGame *);
int fem_test_lan_sheet(const FeMenu *,GdSpec *);
int fem_test_lan_assets(FeMenu *,const char *);
void fem_test_lan_detach(FeMenu *);

static void room_menu_step(Network *net,FeMenu *menu) {
    tick(net);
    (void)fem_update(menu,.05f);
}
static void room_menu_key(FeMenu *menu,SDL_Keycode key) {
    SDL_Event e={.type=SDL_KEYDOWN};
    e.key.keysym.sym=key;
    fem_event(menu,&e,NULL);
}
static void room_menu_text(FeMenu *menu,const char *text) {
    SDL_Event e={.type=SDL_TEXTINPUT};
    snprintf(e.text.text,sizeof e.text.text,"%s",text);
    fem_event(menu,&e,NULL);
}
static void room_menu_sheet(Network *net,FeMenu *menu,int ask,GdSpec *sheet) {
    for(int k=0;k<400 && fem_test_lan_sheet(menu,sheet)!=ask;k++)room_menu_step(net,menu);
    assert(fem_test_lan_sheet(menu,sheet)==ask);
}
static void room_menu_touch(FeMenu *menu,SDL_Window *window,const GdSpec *sheet,int button) {
    float e[4];gd_spec_button_extent(sheet,button,e);
    SDL_Event input={.type=SDL_FINGERDOWN};
    input.tfinger.x=(320.0f+(e[0]+e[2])*.5f)/640.0f;
    input.tfinger.y=(240.0f+(e[1]+e[3])*.5f)/480.0f;
    assert(input.tfinger.x>=0 && input.tfinger.x<=1 &&
           input.tfinger.y>=0 && input.tfinger.y<=1);
    fem_event(menu,&input,window);
    input.type=SDL_FINGERUP;
    fem_event(menu,&input,window);
}
static FeMenu *room_menu_create(const GameCatalog *catalog) {
    const char *root=getenv("OPENUG2_DATA");
    assert(root && *root);
    FeMenu *menu=fem_create("/nonexistent-lan-test-data",catalog,0);
    assert(menu && fem_test_lan_assets(menu,root));
    return menu;
}
static void room_menu_catalog(GameCatalog *catalog) {
    memset(catalog,0,sizeof *catalog);
    catalog->ncar=1;snprintf(catalog->car[0].name,sizeof catalog->car[0].name,"GOLF");
    catalog->nev=1;catalog->ev[0]=(GcEvent){.id=4142,.kind=N2_RACE_SPRINT};
}
static void room_menu(void) {
    assert(SDL_InitSubSystem(SDL_INIT_VIDEO)==0);
    SDL_Window *window=SDL_CreateWindow("Room menu",SDL_WINDOWPOS_UNDEFINED,
                                      SDL_WINDOWPOS_UNDEFINED,640,480,SDL_WINDOW_HIDDEN);
    assert(window);
    static GameCatalog catalog;room_menu_catalog(&catalog);
    Network *net=calloc(1,sizeof *net);assert(net);init(net);
    LanRace settings=sprint();host_room(net,&settings,"testpass");
    LanGame game=discover(net);
    FeMenu *menu=room_menu_create(&catalog);

    /* The helper enters the chooser's actual car-selected completion path. */
    fem_test_lan_select(menu,net->node[GUEST].lan,&catalog,&game);
    GdSpec sheet;room_menu_sheet(net,menu,FLN_COMPARE_PIN,&sheet);
    assert(!sheet.single && sheet.initial_focus==1);
    assert(!lan_player(net->node[HOST].lan,1) && !fem_profile_edit_name(menu));
    room_menu_key(menu,SDLK_RETURN);
    for(int k=0;k<80 && lan_state(net->node[GUEST].lan)!=LAN_SEARCHING;k++)room_menu_step(net,menu);
    assert(lan_state(net->node[GUEST].lan)==LAN_SEARCHING);
    assert(!lan_player(net->node[HOST].lan,1));

    game=discover(net);
    fem_test_lan_select(menu,net->node[GUEST].lan,&catalog,&game);
    room_menu_sheet(net,menu,FLN_COMPARE_PIN,&sheet);
    room_menu_touch(menu,window,&sheet,0);
    for(int k=0;k<400 && !fem_profile_edit_name(menu);k++)room_menu_step(net,menu);
    assert(fem_screen(menu)==FEM_SCR_PROFILE && fem_profile_edit_name(menu));
    assert(lan_join_step(net->node[GUEST].lan)==LAN_NEED_PASSWORD);
    room_menu_text(menu,"te");room_menu_key(menu,SDLK_RETURN);
    assert(fem_profile_edit_name(menu) && !strcmp(fem_profile_edit_name(menu),"te"));
    room_menu_sheet(net,menu,3,&sheet);
    room_menu_key(menu,SDLK_RETURN);
    for(int k=0;k<80 && fem_test_lan_sheet(menu,NULL);k++)room_menu_step(net,menu);
    assert(fem_profile_edit_name(menu) && !strcmp(fem_profile_edit_name(menu),"te"));
    room_menu_text(menu,"stpass");room_menu_key(menu,SDLK_RETURN);
    for(int k=0;k<400 && fem_screen(menu)!=FEM_SCR_LAN_ROOM;k++)room_menu_step(net,menu);
    assert(lan_state(net->node[GUEST].lan)==LAN_LOBBY && fem_screen(menu)==FEM_SCR_LAN_ROOM);
    assert(lan_player(net->node[HOST].lan,1) && !fem_profile_edit_name(menu));
    fem_test_lan_detach(menu);fem_destroy(menu);cleanup(net);free(net);

    /* A comparison left unanswered cannot admit a guest after its deadline. */
    net=calloc(1,sizeof *net);assert(net);init(net);host_room(net,&settings,"");
    game=discover(net);menu=room_menu_create(&catalog);
    fem_test_lan_select(menu,net->node[GUEST].lan,&catalog,&game);
    room_menu_sheet(net,menu,FLN_COMPARE_PIN,&sheet);
    for(int k=0;k<2600 && lan_state(net->node[GUEST].lan)==LAN_JOINING;k++)
        room_menu_step(net,menu);
    for(int k=0;k<40;k++)room_menu_step(net,menu);
    assert(lan_state(net->node[GUEST].lan)!=LAN_JOINING &&
           !lan_player(net->node[HOST].lan,1) && !fem_profile_edit_name(menu));
    assert(fem_test_lan_sheet(menu,NULL)!=FLN_COMPARE_PIN);
    fem_test_lan_detach(menu);fem_destroy(menu);cleanup(net);free(net);
    SDL_DestroyWindow(window);SDL_QuitSubSystem(SDL_INIT_VIDEO);
    puts("private room menu checks passed");
}
#endif

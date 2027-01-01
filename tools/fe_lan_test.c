/* The network pages without a renderer: choosing, joining, ready, start and Back over the local machine (docs/parity/M12-LAN.md). */
#include "fe_lan.h"
#include "fe_menu.h"
#include "race.h"
#include "lan_event.h"
#include "lan_timed_fixture.h"
#include "fe_entries.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <stdlib.h>
static Lan *net[2]; static double now = 100;
static void run(double s) {
    for (double end=now+s;now<end;now+=.01) {
        struct timespec t={0,300000};
        lan_update(net[0],now);lan_update(net[1],now);
        lan_fixture_confirm(net[0],net[1]);
        nanosleep(&t,NULL);
    }
}
void lan_test_lobby(Lan *, Lan *);
size_t lan_test_packet(Lan *, unsigned char *);
size_t lan_test_to(Lan *,int,unsigned char *);
void lan_test_guest(Lan *,Lan *,int);
void fem_test_lan_change(FeMenu *,Lan *,const GameCatalog *,int,GdSpec *);
void fem_test_lan_launch(FeMenu *,Lan *,const GameCatalog *,FemRequest *);
static void edit_room(void) {
    Lan *a = lan_create(), *b = lan_create();
    FeLan host = {.net = a, .in_room = 1, .slot = 1}, guest = {.net = b, .in_room = 1, .slot = 1};
    unsigned char packet[LAN_PACKET]; const unsigned char from[4] = {127,0,0,1};
    assert(fln_mode_available(N2_RACE_STREETX, 0) && fln_mode_available(N2_RACE_DRIFT, 0));
    assert(fln_mode_available(N2_RACE_DRIFT, 1) && fln_mode_available(N2_RACE_DRAG, 0) && fln_mode_available(N2_RACE_URL, 0));
    static GameCatalog cat; cat.nev = 1; cat.ev[0] = (GcEvent){.kind = N2_RACE_DRIFT};
    FeChoice choice = {.cat = &cat, .kind = N2_RACE_DRIFT, .network = 1, .laps = 4};
    assert(fet_row_count(&choice) == 1); fet_move(&choice, -1, 0, 1); assert(choice.laps == 10);
    fet_move(&choice, 1, 0, 1); assert(choice.laps == 4);
    choice.kind = N2_RACE_STREETX; choice.laps = 4;
    fet_move(&choice, -1, 0, 1); assert(choice.laps == 10);
    fet_move(&choice, 1, 0, 1); assert(choice.laps == 4);
    lan_test_lobby(a, b);
    lan_set_ready(a, 1); lan_set_ready(b, 1);
    assert(fln_can_edit(&host) && !fln_can_edit(&guest));
    assert(fln_input(&host, FLN_IN_ACCEPT) == FLN_EDIT);
    assert(fln_input(&guest, FLN_IN_ACCEPT) == FLN_PRIVATE);
    GdSpec sheet; fln_sheet(&sheet, 5, 0, "Change the room event?");
    assert(!strcmp(sheet.label[0], "Change Event") && sheet.initial_focus == 1 && !sheet.single);
    GuiDialog dialog; gd_open(&dialog, &sheet); gd_input(&dialog, GD_IN_ACCEPT); gd_update(&dialog, 1);
    assert(gd_poll(&dialog) == GD_RES_SECOND && lan_player(b, 1)->ready && lan_race(a)->event == 4142);
    assert(fln_tap(&host, -142, -95) == FLN_IN_ACCEPT);
    assert(lan_set_race(a, &(LanRace){.event = 4242, .laps = 4, .reverse = 1}));
    size_t n = lan_test_packet(a, packet); lan_receive(b, packet, n, from, 1234, 1);
    assert(lan_race(b)->event == 4242 && !lan_player(b, 1)->ready);
    assert(lan_player(a, 0)->ready && lan_player(a, 1) && lan_player(b, 0));
    assert(lan_start_in(a, -1) < 0 && lan_start_in(b, -1) < 0);
    assert(!lan_set_race(b, &(LanRace){.event = 1, .laps = 2}));
    assert(lan_start(a, lan_race(a)));
    assert(!fln_can_edit(&host) && fln_input(&host, FLN_IN_ACCEPT) == FLN_NONE);
    lan_destroy(a); lan_destroy(b);
}
/* A transport can announce a course this adapter cannot run. Never enter it
 * through Join, Ready or Start, even after a valid settings round trip. */
static void refused_modes(void) {
    static GameCatalog cat;
    cat.nev=4;
    cat.ev[0]=(GcEvent){.id=4142,.kind=N2_RACE_CIRCUIT,.circuit=1};
    cat.ev[1]=(GcEvent){.id=1,.kind=N2_RACE_DRIFT,.downhill=1};
    cat.ev[2]=(GcEvent){.id=2,.kind=N2_RACE_URL,.circuit=1};
    cat.ev[3]=(GcEvent){.id=3,.kind=N2_RACE_UNKNOWN};
    assert(fet_race_options((RrOptions){.opponents=-1},N2_RACE_DRIFT,1,1,0).opponents==0);
    assert(lan_event_min_laps(N2_RACE_URL)==2 && lan_event_min_laps(N2_RACE_STREETX)==4);
    for(int k=1;k<cat.nev;k++) {
        if(cat.ev[k].kind!=N2_RACE_UNKNOWN)continue;
        Lan *a=lan_create(),*b=lan_create();lan_test_lobby(a,b);
        FeLan host={.net=a,.cat=&cat,.in_room=1},guest={.net=b,.cat=&cat,.in_room=1};
        LanRace race={.event=(uint32_t)cat.ev[k].id,.laps=cat.ev[k].circuit?2:1,.seed=77};
        assert(lan_set_race(a,&race));
        unsigned char packet[LAN_PACKET],from[4]={127,0,0,1};size_t n=lan_test_packet(a,packet);
        lan_receive(b,packet,n,from,1234,1);
        assert(lan_race(b)->event==race.event && lan_race(b)->laps==race.laps && lan_race(b)->seed==77);
        assert(fln_event(&host)<0 && fln_event(&guest)<0 && !fln_can_start(&host));
        assert(fln_input(&host,FLN_IN_ACCEPT)==FLN_NONE);
        assert(fln_input(&guest,FLN_IN_ACCEPT)==FLN_NONE && !lan_player(b,1)->ready);
        FeLan list={.cat=&cat,.games=1,.button=1};list.game[0]=(LanGame){.open=1,.race=*lan_race(b)};
        assert(fln_input(&list,FLN_IN_ACCEPT)==FLN_NONE);
        lan_leave(b);assert(lan_state(b)==LAN_OFF && lan_state(a)==LAN_LOBBY);
        lan_destroy(a);lan_destroy(b);
    }
    LanRace race={.event=4142,.laps=2};
    assert(lan_event_index(&cat,&race)<0);
    race.kind=N2_RACE_SPRINT;assert(lan_event_index(&cat,&race)<0);
    race.kind=N2_RACE_CIRCUIT;
    assert(lan_event_index(&cat,&race)==0);
    race.laps=1;assert(lan_event_index(&cat,&race)<0);race.laps=11;assert(lan_event_index(&cat,&race)<0);
    race.laps=2;race.reverse=1;assert(lan_event_index(&cat,&race)<0);
    race.reverse=0;race.opponents=1;assert(lan_event_index(&cat,&race)<0);
    race.opponents=0;race.traffic=1;assert(lan_event_index(&cat,&race)<0);
    race.traffic=0;cat.ev[0].id=4000;race.event=4000;assert(lan_event_index(&cat,&race)<0);
    cat.ev[0].id=4801;race.event=4801;assert(lan_event_index(&cat,&race)<0);
}
static void drag_menu(void) {
    static GameCatalog cat;cat.nev=3;
    cat.ev[0]=(GcEvent){.id=4142,.kind=N2_RACE_CIRCUIT,.circuit=1};
    cat.ev[1]=(GcEvent){.id=4402,.kind=N2_RACE_DRAG};
    cat.ev[2]=(GcEvent){.id=4201,.kind=N2_RACE_DRAG,.allows_reverse=1};
    FeChoice options={.cat=&cat,.kind=N2_RACE_DRAG,.network=1,.event_index=1,.laps=10};
    assert(fet_row_count(&options)==0);options.event_index=2;assert(fet_row_count(&options)==1);
    Lan *a=lan_create(),*b=lan_create(),*c=lan_create(),*d=lan_create();
    lan_test_lobby(a,b);lan_test_guest(a,c,2);lan_test_guest(a,d,3);
    FeMenu *m=fem_create("/nonexistent-lan-test-data",NULL,0);GdSpec notice;
    LanRace before=*lan_race(a);
    fem_test_lan_change(m,a,&cat,1,&notice);
    assert(fem_screen(m)==FEM_SCR_LAN_ROOM && !memcmp(&before,lan_race(a),sizeof before));
    assert(notice.single && !strcmp(notice.package,"GenericDialog_LARGE.fng") && !notice.message_key &&
        !strcmp(notice.message,"This course has fewer places than players in the room."));
    fem_test_lan_change(m,a,&cat,2,&notice);assert(lan_race(a)->event==4201 && lan_race(a)->laps==1);
    /* The real network launch path removes computer cars/traffic and keeps direction. */
    LanRace race=*lan_race(a);race.reverse=1;assert(lan_set_race(a,&race));
    for(int k=1;k<4;k++) {
        Lan *guest=k==1?b:k==2?c:d;unsigned char packet[LAN_PACKET],from[4]={127,0,0,(unsigned char)k};
        /* In-memory guest readiness must use this revision. */
        size_t n=lan_test_to(a,k,packet);unsigned char host[4]={127,0,0,1};
        lan_receive(guest,packet,n,host,1234,1);lan_set_ready(guest,1);
        n=lan_test_packet(guest,packet);lan_receive(a,packet,n,from,1234,1);
    }
    assert(lan_start(a,&race) && lan_state(a)==LAN_LOADING);
    FemRequest req={0};fem_test_lan_launch(m,a,&cat,&req);
    assert(req.kind==FEM_REQ_QUICK_RACE && req.event_id==4201 && req.laps==1 && req.rules.reverse &&
        req.rules.traffic==0 && req.rules.opponents==0);
    fem_destroy(m);lan_destroy(a);lan_destroy(b);lan_destroy(c);lan_destroy(d);
}
/* Run separately by the owner: these checks open loopback sockets. */
static void refused_socket_modes(void) {
    static GameCatalog cat;cat.nev=1;
    const int kind[]={N2_RACE_DRIFT,N2_RACE_URL,N2_RACE_UNKNOWN};
    for(int k=0;k<3;k++) {
        if(kind[k]!=N2_RACE_UNKNOWN)continue;
        cat.ev[0]=(GcEvent){.id=100+k,.kind=kind[k],.downhill=k==0,.circuit=k==1};
        net[0]=lan_create();net[1]=lan_create();
        assert(lan_host(net[0],"Host","GOLF",0));
        assert(lan_set_race(net[0],&(LanRace){.event=(uint32_t)cat.ev[0].id,.laps=k==1?2:1}));
        assert(lan_search(net[1],lan_port(net[0])));run(.3);
        LanGame game;assert(lan_games(net[1],&game,1)==1);
        FeLan list={.cat=&cat,.games=1,.button=1};list.game[0]=game;
        assert(fln_input(&list,FLN_IN_ACCEPT)==FLN_NONE);
        /* Inject a join below the menu to check the room's second gate. */
        assert(lan_join(net[1],&game,"Guest","GOLF"));run(.3);
        FeLan host={.net=net[0],.cat=&cat,.in_room=1};
        assert(lan_race(net[1])->event==game.race.event && !fln_can_start(&host));
        lan_leave(net[1]);run(.3);
        assert(!lan_player(net[0],1) && lan_state(net[0])==LAN_LOBBY);
        lan_destroy(net[0]);lan_destroy(net[1]);
    }
}
/* Admission, selected laps and leaving use the same path for a room URL. */
static void supported_room(int mode) {
    int downhill=mode==1,drag=mode==2,point=downhill || drag;
    static GameCatalog cat;cat.nev=1;
    cat.ev[0]=(GcEvent){.id=drag?4402:downhill?4174:4701,.kind=drag?N2_RACE_DRAG:downhill?N2_RACE_DRIFT:N2_RACE_URL,.circuit=!point,.downhill=downhill};
    FeChoice choice={.cat=&cat,.kind=cat.ev[0].kind,.network=1,.laps=point?1:2};
    assert(fet_row_count(&choice)==!point);
    if(!point) {
        fet_move(&choice,-1,0,1);assert(choice.laps==10);
        fet_move(&choice,1,0,1);assert(choice.laps==2);
    }
    Lan *a=lan_create(),*b=lan_create();lan_test_lobby(a,b);
    FeLan host={.net=a,.cat=&cat,.in_room=1},guest={.net=b,.cat=&cat,.in_room=1};
    for(int laps=point?1:2;laps<=(point?1:10);laps++) {
        LanRace race={.event=(uint32_t)cat.ev[0].id,.kind=(uint8_t)cat.ev[0].kind,.laps=(uint8_t)laps};
        assert(lan_event_index(&cat,&race)==0 && lan_set_race(a,&race));
        unsigned char packet[LAN_PACKET],from[4]={127,0,0,1};size_t n=lan_test_packet(a,packet);
        lan_receive(b,packet,n,from,1234,1);
        assert(fln_event(&host)==0 && fln_event(&guest)==0 && lan_race(b)->laps==laps);
        FeLan list={.cat=&cat,.games=1,.button=1};list.game[0]=(LanGame){.open=1,.race=*lan_race(b)};
        assert(fln_input(&list,FLN_IN_ACCEPT)==FLN_JOIN);
    }
    assert(fln_input(&guest,FLN_IN_ACCEPT)==FLN_NONE && lan_player(b,1)->ready);
    assert(fln_can_start(&host) && lan_start(a,lan_race(a)));
    lan_leave(b);assert(lan_state(b)==LAN_OFF);
    lan_destroy(a);lan_destroy(b);
}
/* Owner-run loopback check: discovery, options, start, finish, room and leave. */
static void supported_socket_room(int mode) {
    int downhill=mode==1,drag=mode==2,point=downhill || drag;
    static GameCatalog cat;cat.nev=1;cat.ev[0]=(GcEvent){.id=drag?4402:downhill?4174:4701,.kind=drag?N2_RACE_DRAG:downhill?N2_RACE_DRIFT:N2_RACE_URL,.circuit=!point,.downhill=downhill};
    net[0]=lan_create();net[1]=lan_create();
    assert(lan_host(net[0],"Host","GOLF",0));
    LanRace race={.event=(uint32_t)cat.ev[0].id,.kind=(uint8_t)cat.ev[0].kind,.laps=point?1:10};assert(lan_set_race(net[0],&race));
    assert(lan_search(net[1],lan_port(net[0])));run(.3);
    LanGame game;assert(lan_games(net[1],&game,1)==1 && game.race.laps==race.laps);
    FeLan list={.cat=&cat,.games=1,.button=1};list.game[0]=game;
    assert(fln_input(&list,FLN_IN_ACCEPT)==FLN_JOIN);
    assert(lan_join(net[1],&game,"Guest","GOLF"));run(.3);
    lan_set_ready(net[1],1);run(.3);
    FeLan host={.net=net[0],.cat=&cat,.in_room=1};assert(fln_can_start(&host));
    assert(lan_start(net[0],&race));run(.3);
    LanTimedFixture timing;
    if(lan_replay_mode(race.kind)) { lan_fixture_host(&timing,net[0],race.kind,race.laps);run(.3); }
    for(int k=0;k<2;k++) {
        assert(lan_state(net[k])==LAN_LOADING);
        if(lan_replay_mode(race.kind))lan_fixture_loaded(&timing,net[k]);
        else lan_loaded(net[k]);
    }
    run(6);assert(lan_state(net[0])==LAN_RACE && lan_state(net[1])==LAN_RACE);
    uint32_t scores[2]={5000,1000};
    if(!downhill){lan_set_score(net[0],scores[0]);lan_set_score(net[1],scores[1]);}
    if(lan_replay_mode(race.kind)) {
        if(downhill) { scores[0]=lan_fixture_drift(&timing,net[0],200);scores[1]=lan_fixture_drift(&timing,net[1],100); }
        else { lan_fixture_finish(&timing,net[0],200);lan_fixture_finish(&timing,net[1],100); }
        run(12);
    } else { lan_finished(net[0],200);lan_finished(net[1],100);run(.3); }
    for(int k=0;k<2;k++)assert(lan_state(net[k])==LAN_RESULTS &&
        lan_player(net[k],1)->finish_tick<lan_player(net[k],0)->finish_tick);
    for(int k=0;k<2;k++)assert(lan_player(net[k],0)->score==scores[0] &&
        lan_player(net[k],1)->score==scores[1] && lan_score_after(0,scores[1],0,scores[0]));
    lan_lobby(net[0]);run(.3);assert(lan_state(net[1])==LAN_LOBBY && lan_race(net[1])->laps==race.laps);
    lan_leave(net[1]);run(.3);assert(!lan_player(net[0],1));
    lan_destroy(net[0]);lan_destroy(net[1]);
}
static void passwords(void) {
    FeChoice c={.network=1,.lan_create=1,.kind=N2_RACE_CIRCUIT,.laps=2};
    assert(fet_row_count(&c)==2 && fet_password_valid(&c));
    fet_move(&c,1,0,1);assert(c.password_on && fet_row_count(&c)==4 && !fet_password_valid(&c));
    c.option=1;assert(fet_password_entry(&c)==1);c.option=2;assert(fet_password_entry(&c)==2);
    strcpy(c.password,"abc");strcpy(c.confirmation,"abd");assert(!fet_password_valid(&c));
    strcpy(c.confirmation,"abc");assert(fet_password_valid(&c));
    strcpy(c.password,"ab");strcpy(c.confirmation,"ab");assert(!fet_password_valid(&c));
    c.lan_create=0;assert(fet_row_count(&c)==1 && !fet_password_entry(&c));
}
static void filters(void) {
    static GameCatalog cat;cat.nev=2;cat.ev[0]=(GcEvent){.id=1,.kind=N2_RACE_CIRCUIT};cat.ev[1]=(GcEvent){.id=2,.kind=N2_RACE_DRIFT};
    FeLan f={.cat=&cat,.button=3};LanGame g={.race={.event=1},.collision=1};
    assert(fln_input(&f,FLN_IN_ACCEPT)==FLN_FILTER && f.filter_open);
    assert(fln_filter_match(&f,&g,&f.pending_filter));
    g.locked=1;g.open=0;assert(fln_filter_match(&f,&g,&f.pending_filter));
    g.restrictions=1;assert(!fln_filter_match(&f,&g,&f.pending_filter));g.restrictions=0;
    g.collision=0;assert(!fln_filter_match(&f,&g,&f.pending_filter));g.collision=1;
    g.breaker=1;assert(!fln_filter_match(&f,&g,&f.pending_filter));g.breaker=0;
    g.race.event=999;assert(!fln_filter_match(&f,&g,&f.pending_filter));
    fln_input(&f,FLN_IN_RIGHT);assert(f.pending_filter.mode==1);
    assert(fln_input(&f,FLN_IN_BACK)==FLN_FILTER_DONE && !f.filtered);
    fln_input(&f,FLN_IN_ACCEPT);f.pending_filter.mode=3;g.race.event=2;
    assert(fln_filter_match(&f,&g,&f.pending_filter));
    f.filter_row=1;fln_input(&f,FLN_IN_DOWN);assert(f.filter_row==3);
    f.filter_row=4;assert(fln_input(&f,FLN_IN_ACCEPT)==FLN_FILTER_DONE && f.filtered && f.filter.mode==3);
}
int fem_test_lan_assets(FeMenu *, const char *);
void fem_test_lan_entry(FeMenu *, int);
const char *fem_test_lan_password(const FeMenu *);
int fem_test_lan_key(FeMenu *, const char *);
int fem_test_lan_tap(FeMenu *);
void lan_test_clock(Lan *, double);
void lan_test_searcher(Lan *);
size_t lan_test_sent(Lan *, unsigned char *);
static void assets(void) {
    const char *root=getenv("OPENUG2_DATA");if(!root || !*root)return;
    UgAssets *a=calloc(1,sizeof *a);GvScreen screen={0};char error[256];
    assert(a && ug_assets_open(a,root,NULL,error,sizeof error));
    for(int ask=FLN_COMPARE_PIN;ask<=FLN_ROOM_OPTIONS;ask++) {
        unsigned char example[32]={0};char message[192]="Room options";
        GdSpec sheet;GuiDialog dialog;GvDialog view;
        if(ask!=FLN_ROOM_OPTIONS)assert(fln_pin_text(message,sizeof message,example,ask==FLN_SHOW_PIN));
        fln_sheet(&sheet,ask,0,message);gd_open(&dialog,&sheet);
        assert(gv_dialog_open(&view,a,&dialog));
        for(int frame=0;frame<20;frame++)gv_dialog_sync(&view,&dialog,40);
        assert(view.bound && view.msg>=0 && view.scr.scene.nodes[view.msg].text_override);
        assert(!strcmp(view.scr.scene.nodes[view.msg].text_override,message));
        if(ask==FLN_COMPARE_PIN)assert(view.seen_focus==1 && view.b1>=0 && view.b2>=0);
        if(ask==FLN_ROOM_OPTIONS)assert(view.seen_focus==2 && view.b3>=0);
        gv_dialog_close(&view);
    }
    /* A Circuit's retained two laps must not escape through Street X options. */
    static GameCatalog tracks;tracks.nev=1;
    tracks.ev[0]=(GcEvent){.id=4142,.kind=N2_RACE_STREETX,.circuit=1};
    FeChoice choice={.cat=&tracks,.kind=N2_RACE_STREETX,.network=1,.laps=2};
    assert(fet_open(&choice,&screen,a,1) && choice.laps==4);
    fet_free(&choice);gv_screen_free(&screen);
    tracks.nev=3;
    tracks.ev[0]=(GcEvent){.id=4301,.kind=N2_RACE_DRIFT,.circuit=1};
    tracks.ev[1]=(GcEvent){.id=4174,.kind=N2_RACE_DRIFT,.downhill=1};
    tracks.ev[2]=(GcEvent){.id=4701,.kind=N2_RACE_URL,.circuit=1};
    choice=(FeChoice){.cat=&tracks,.kind=N2_RACE_DRIFT,.network=1,.network_event=4174,.laps=4};
    assert(fet_open(&choice,&screen,a,0) && choice.nevents==2 && choice.event_index==1);
    fet_free(&choice);gv_screen_free(&screen);
    choice=(FeChoice){.cat=&tracks,.kind=N2_RACE_URL,.network=1,.laps=1};
    assert(fet_open(&choice,&screen,a,1) && choice.laps==2 && fet_row_count(&choice)==1);
    fet_free(&choice);gv_screen_free(&screen);
    Lan *host=lan_create(),*guest=lan_create();lan_test_lobby(host,guest);
    FeLan f={.net=host,.filter_open=1,.pending_filter={.collision=1}};
    assert(gv_screen_load(&screen,a,"UI_OLFilters.fng") && fln_bind(&f,&screen,0));
    assert(f.filter_list.nslots>=5);fln_sync(&f, 0);
    assert(!strcmp(screen.scene.nodes[f.filter_list.row[1].name].text_override,"Game Mode"));
    gv_screen_free(&screen);
    f.filter_open=0;
    assert(gv_screen_load(&screen,a,"PC_OL_GameRoom.fng") && fln_bind(&f,&screen,1));
    for(int k=0;k<6;k++){lan_test_clock(host,k+1);assert(lan_chat_send(host,-1,k==5?"literal %s ^$~":"line"));}
    for(int k=0;k<20;k++)gv_screen_update(&screen,40);
    fln_sync(&f, 0);assert(strstr(f.chat_text,"literal %s ???"));
    int lines=1;for(const char *p=f.chat_text;*p;p++)lines+=*p=='\n';assert(lines==4);
    f.slot=3;assert(fln_input(&f,FLN_IN_ACCEPT)==FLN_CHAT);
    int entry=ug_scene_find_name(&screen.scene,0x759898cbu);assert(entry>=0);
    const UgNode *n=&screen.scene.nodes[entry];assert(fln_tap(&f,n->we+1,n->wf+1)==FLN_IN_ACCEPT);
    gv_screen_free(&screen);
    Lan *search=lan_create();lan_test_searcher(search);unsigned char reply[LAN_PACKET],ask[LAN_DISCOVERY_BYTES]={'O','U','G','2',LAN_PROTOCOL,1},from[4]={127,0,0,1};
    lan_receive(host,ask,sizeof ask,from,1234,10);size_t bytes=lan_test_sent(host,reply);assert(bytes==51);reply[27]|=2;
    lan_receive(search,reply,bytes,from,1234,10);
    static GameCatalog cat;cat.nev=2;cat.ev[0]=(GcEvent){.id=4142,.kind=N2_RACE_CIRCUIT};cat.ev[1]=(GcEvent){.id=4242,.kind=N2_RACE_SPRINT};
    f.net=search;f.cat=&cat;assert(gv_screen_load(&screen,a,"PC_OL_Lobby.fng") && fln_bind(&f,&screen,0));
    for(int k=0;k<20;k++)gv_screen_update(&screen,40);
    fln_sync(&f, 0);
    int icon=ug_scene_find_name(&screen.scene,ug_hash_upper("Lock_Icon_1"));assert(icon>=0 && f.games==1 && f.game[0].locked);
    assert(ug_scene_script_id(&screen.scene,icon)==ug_hash_upper("locked"));
    reply[27]&=(unsigned char)~2;lan_receive(search,reply,bytes,from,1234,10);fln_sync(&f, 0);
    assert(!f.game[0].locked && ug_scene_script_id(&screen.scene,icon)==ug_hash_upper("unlocked"));
    reply[6]++;for(int k=0;k<4;k++)reply[32+k]=(unsigned char)(4242u>>(8*k));lan_receive(search,reply,bytes,from,1234,10);fln_sync(&f, 0);assert(f.games==2);
    f.filtered=1;f.filter=(FlnFilter){.collision=1};fln_sync(&f, 0);assert(f.games==1 && f.game[0].race.event==4142);
    f.filter.mode=1;fln_sync(&f, 0);assert(f.games==1 && f.game[0].race.event==4242);
    f.filter.restrictions=1;fln_sync(&f, 0);assert(f.games==0);f.filtered=0;fln_sync(&f, 0);assert(f.games==2);
    /* Two different hosts can have the same room number. Keep both rows
     * and retain the selected endpoint on the next list refresh. */
    f.row=1;
    lan_receive(search,reply,bytes,from,1235,10);fln_sync(&f,0);
    assert(f.games==3 && f.row==1 && f.game[1].port==1234 && f.game[2].port==1235);
    f.row=2;fln_sync(&f,0);assert(f.row==2);
    gv_screen_free(&screen);ug_assets_close(a);free(a);lan_destroy(search);lan_destroy(host);lan_destroy(guest);
    /* Real menu text routing and pad key activation, without a renderer or socket. */
    FeMenu *m=fem_create("/nonexistent-lan-test-data",NULL,0);assert(m && fem_test_lan_assets(m,root));
    fem_test_lan_entry(m,1);SDL_Event e={.type=SDL_TEXTINPUT};strcpy(e.text.text,"abc %s");fem_event(m,&e,NULL);
    assert(!strcmp(fem_profile_edit_name(m),"abc %s"));strcpy(e.text.text,"\n");fem_event(m,&e,NULL);assert(!strcmp(fem_profile_edit_name(m),"abc %s"));
    e=(SDL_Event){.type=SDL_KEYDOWN};e.key.keysym.sym=SDLK_RETURN;fem_event(m,&e,NULL);
    assert(!strcmp(fem_test_lan_password(m),"abc %s") && fem_screen(m)==FEM_SCR_QR_OPTIONS);
    fem_test_lan_entry(m,1);assert(fem_test_lan_key(m,"A"));
    e=(SDL_Event){.type=SDL_CONTROLLERBUTTONDOWN};e.cbutton.button=SDL_CONTROLLER_BUTTON_A;fem_event(m,&e,NULL);
    assert(!strcmp(fem_profile_edit_name(m),"A"));e.cbutton.button=SDL_CONTROLLER_BUTTON_START;fem_event(m,&e,NULL);
    assert(!strcmp(fem_test_lan_password(m),"A"));
    fem_test_lan_entry(m,1);assert(fem_test_lan_key(m,"B"));assert(fem_test_lan_tap(m));
    assert(!strcmp(fem_profile_edit_name(m),"B"));
    e=(SDL_Event){.type=SDL_KEYDOWN};e.key.keysym.sym=SDLK_ESCAPE;fem_event(m,&e,NULL);
    assert(!strcmp(fem_test_lan_password(m),"A"));fem_destroy(m);
}
static void six_room(void) {
    Lan *p[LAN_PLAYERS];for(int k=0;k<LAN_PLAYERS;k++)p[k]=lan_create();
    lan_test_lobby(p[0],p[1]);
    assert(lan_set_race(p[0],&(LanRace){.event=4701,.kind=N2_RACE_URL,.laps=2}));
    for(int k=2;k<LAN_PLAYERS;k++)lan_test_guest(p[0],p[k],k);
    static GameCatalog cat;cat.nev=2;
    cat.ev[0]=(GcEvent){.id=4701,.kind=N2_RACE_URL,.circuit=1};
    cat.ev[1]=(GcEvent){.id=4142,.kind=N2_RACE_CIRCUIT,.circuit=1};
    FeMenu *m=fem_create("/nonexistent-lan-test-data",NULL,0);GdSpec notice;
    LanRace before=*lan_race(p[0]);fem_test_lan_change(m,p[0],&cat,1,&notice);
    assert(!memcmp(&before,lan_race(p[0]),sizeof before) && notice.single &&
        !strcmp(notice.message,"This course has fewer places than players in the room."));
    const char *root=getenv("OPENUG2_DATA");
    if(root && *root) {
        UgAssets *a=calloc(1,sizeof *a);char error[256];GvScreen screen={0};
        assert(a && ug_assets_open(a,root,NULL,error,sizeof error));
        FeLan f={.net=p[0],.cat=&cat};
        assert(gv_screen_load(&screen,a,"PC_OL_GameRoom.fng") && fln_bind(&f,&screen,1));
        for(int k=0;k<20;k++)gv_screen_update(&screen,40);
        fln_sync(&f,0);
        for(int k=0;k<LAN_PLAYERS;k++) {
            int node=ug_scene_find_name(&screen.scene,0xbd1c275cu+(uint32_t)k);
            assert(node>=0 && !strcmp(screen.scene.nodes[node].text_override,lan_player(p[0],k)->name));
        }
        f.slot=6;assert(fln_input(&f,FLN_IN_ACCEPT)==FLN_KICK && f.kick_slot==5);
        gv_screen_free(&screen);
        Lan *search=lan_create();lan_test_searcher(search);
        unsigned char ask[LAN_DISCOVERY_BYTES]={'O','U','G','2',LAN_PROTOCOL,1},b[LAN_PACKET],from[4]={127,0,0,1};
        lan_receive(p[0],ask,sizeof ask,from,1234,1);size_t n=lan_test_sent(p[0],b);
        lan_receive(search,b,n,from,1234,1);
        f=(FeLan){.net=search}; /* no receiver catalogue */
        assert(gv_screen_load(&screen,a,"PC_OL_Lobby.fng") && fln_bind(&f,&screen,0));
        fln_sync(&f,0);assert(f.games==1 && !strcmp(f.cell[0][1],"6/6"));
        gv_screen_free(&screen);lan_destroy(search);ug_assets_close(a);free(a);
    }
    for(int k=1;k<LAN_PLAYERS;k++) {
        unsigned char b[LAN_PACKET],from[4]={127,0,0,1},peer[4]={127,0,0,(unsigned char)k};
        size_t n=lan_test_to(p[0],k,b);lan_receive(p[k],b,n,from,1234,1);lan_set_ready(p[k],1);
        n=lan_test_packet(p[k],b);lan_receive(p[0],b,n,peer,1234,1);
        assert(lan_player(p[0],k)->ready);
    }
    assert(lan_start(p[0],lan_race(p[0])) && lan_state(p[0])==LAN_LOADING);
    FemRequest req={0};fem_test_lan_launch(m,p[0],&cat,&req);
    assert(req.kind==FEM_REQ_QUICK_RACE && req.event_id==4701 && req.rules.opponents==0 && req.rules.traffic==0);
    fem_destroy(m);for(int k=0;k<LAN_PLAYERS;k++)lan_destroy(p[k]);
}
void fem_test_lan_mode(FeMenu *,Lan *,const GameCatalog *,int);
void fem_test_lan_apply(FeMenu *);
void fem_test_lan_detach(FeMenu *);
void fem_test_lan_start(FeMenu *,GdSpec *);
static void outrun_menu(void) {
    FeEntry entries[GC_MAX];assert(fe_lan_mode_entries(entries)==7);
    assert(entries[5].id==FE_MODE_URL && entries[6].id==FE_MODE_OUTRUN && !entries[6].disabled);
    assert(fe_mode_race_kind(FE_MODE_OUTRUN)==-1 && entries[6].label_key==0x613d3106u);
    assert(fe_mode_entries(entries)==7 && entries[6].id==FE_MODE_FREE_RUN);
    static GameCatalog cat;cat.nev=5;
    cat.ev[0]=(GcEvent){.id=4142,.kind=N2_RACE_CIRCUIT,.circuit=1};
    for(int k=1;k<5;k++)cat.ev[k]=(GcEvent){.id=4090+k,.kind=N2_RACE_UNKNOWN};
    FeChoice c={.cat=&cat,.network=1,.lan_create=1,.kind=LAN_RACE_OUTRUN,.laps=1,.outrun_target=10};
    assert(fet_row_count(&c)==3);c.password_on=1;assert(fet_row_count(&c)==5);
    c.password_on=0;c.lan_create=0;c.option=0;
    static const int points[]={10,20,30,40,50,100,0};
    static const int minutes[]={0,2,5,8,10};
    for(int k=0;k<7;k++){assert(c.outrun_target==points[k]);fet_move(&c,1,0,1);}
    assert(c.outrun_target==10);c.option=1;
    for(int k=0;k<5;k++){assert(c.outrun_minutes==minutes[k]);fet_move(&c,1,0,1);}
    assert(!c.outrun_minutes && c.laps==1);
    Lan *a=lan_create(),*b=lan_create();lan_test_lobby(a,b);
    LanRace race={.event=4091,.kind=LAN_RACE_OUTRUN,.laps=1,.target=10};
    assert(lan_set_race(a,&race) && lan_event_index(&cat,&race)==1);
    FeLan host={.net=a,.cat=&cat},guest={.net=b,.cat=&cat};
    unsigned char wire[LAN_PACKET],from[4]={127,0,0,1};size_t bytes=lan_test_packet(a,wire);
    lan_receive(b,wire,bytes,from,1234,1);
    guest.in_room=1;assert(fln_event(&guest)==1 && fln_input(&guest,FLN_IN_ACCEPT)==FLN_NONE);
    bytes=lan_test_packet(b,wire);lan_receive(a,wire,bytes,from,1234,1);
    assert(fln_can_start(&host));
    const char *root=getenv("OPENUG2_DATA");
    if(root && *root){
        UgAssets *assets=calloc(1,sizeof *assets);GvScreen screen={0};char error[256];
        assert(assets && ug_assets_open(assets,root,NULL,error,sizeof error));
        c=(FeChoice){.cat=&cat,.network=1,.lan_create=1,.kind=LAN_RACE_OUTRUN,.laps=1,.outrun_target=10};
        assert(fet_open(&c,&screen,assets,1));fet_sync(&c,&screen,0,1);
        assert(!strcmp(screen.scene.nodes[c.list.row[2].name].text_override,gv_text(assets,0x81caa8e6u,"Number of Points to Win")));
        fet_free(&c);gv_screen_free(&screen);
        assert(gv_screen_load(&screen,assets,"PC_OL_GameRoom.fng") && fln_bind(&host,&screen,1));
        fln_sync(&host,0);
        const uint32_t nodes[]={0x34d3579bu,0x5f47bcdbu,0x566bf78bu,0x8039c059u};
        for(int k=0;k<4;k++){
            int node=ug_scene_find_name(&screen.scene,nodes[k]);assert(node>=0);
            assert(!screen.scene.nodes[node].app_hidden);
        }
        gv_screen_free(&screen);ug_assets_close(assets);free(assets);
        FeMenu *m=fem_create("/nonexistent-lan-test-data",&cat,0);assert(m && fem_test_lan_assets(m,root));
        GdSpec notice;
        fem_test_lan_mode(m,a,&cat,FE_MODE_OUTRUN);assert(fem_screen(m)==FEM_SCR_QR_OPTIONS);
        fem_test_lan_apply(m);assert(lan_race(a)->kind==LAN_RACE_OUTRUN);
        lan_set_ready(b,1);bytes=lan_test_packet(b,wire);lan_receive(a,wire,bytes,from,1234,1);
        fem_test_lan_mode(m,a,&cat,FE_MODE_SPRINT);assert(fem_screen(m)==FEM_SCR_QR_TRACK);
        /* Circuit provides a concrete non-Outrun course for Change Event. */
        fem_test_lan_mode(m,a,&cat,FE_MODE_CIRCUIT);fem_test_lan_apply(m);
        assert(lan_race(a)->kind==N2_RACE_CIRCUIT && lan_race(a)->event==4142);
        fem_test_lan_mode(m,a,&cat,FE_MODE_OUTRUN);fem_test_lan_apply(m);
        bytes=lan_test_packet(a,wire);lan_receive(b,wire,bytes,from,1234,1);
        lan_set_ready(b,1);bytes=lan_test_packet(b,wire);lan_receive(a,wire,bytes,from,1234,1);
        fem_test_lan_start(m,&notice);assert(lan_state(a)==LAN_LOADING && lan_outrun_state(a));
        fem_test_lan_detach(m);fem_destroy(m);
    }
    lan_destroy(a);lan_destroy(b);
}

static void fingerprint_sheets(void) {
    char host[192],guest[192],short_text[16];
    unsigned char example[32];
    for(unsigned k=0;k<32;k++)example[k]=(unsigned char)k;
    assert(!fln_pin_text(short_text,sizeof short_text,example,1) && !short_text[0]);
    assert(fln_pin_text(host,sizeof host,example,1) && fln_pin_text(guest,sizeof guest,example,0));
    const char *rows="^0001 0203 0405 0607^0809 0A0B 0C0D 0E0F^1011 1213 1415 1617^1819 1A1B 1C1D 1E1F^";
    assert(strstr(host,rows) && strstr(guest,rows));
    GdSpec sheet;GuiDialog dialog;
    fln_sheet(&sheet,FLN_SHOW_PIN,0,host);
    assert(sheet.single && sheet.frame && gd_message_lines(host,sheet.frame->box_w)<=sheet.frame->lines);
    fln_sheet(&sheet,FLN_COMPARE_PIN,0,guest);
    assert(!sheet.single && sheet.initial_focus==1 && !strcmp(sheet.label[1],"Cancel"));
    assert(gd_message_lines(guest,sheet.frame->box_w)<=sheet.frame->lines);
    gd_open(&dialog,&sheet);gd_input(&dialog,GD_IN_ACCEPT);gd_update(&dialog,1);
    assert(gd_poll(&dialog)==GD_RES_SECOND);
    gd_open(&dialog,&sheet);gd_input(&dialog,GD_IN_LEFT);gd_input(&dialog,GD_IN_ACCEPT);gd_update(&dialog,1);
    assert(gd_poll(&dialog)==GD_RES_FIRST);
    for(int k=0;k<2;k++) {
        float e[4];gd_spec_button_extent(&sheet,k,e);gd_open(&dialog,&sheet);
        assert(gd_pointer_click(&dialog,(e[0]+e[2])/2,(e[1]+e[3])/2));
        gd_update(&dialog,1);assert(gd_poll(&dialog)==(k ? GD_RES_SECOND : GD_RES_FIRST));
    }
    fln_sheet(&sheet,FLN_ROOM_OPTIONS,0,"Room options");
    assert(sheet.initial_focus==2 && !strcmp(sheet.label[1],"Room Fingerprint"));
    gd_open(&dialog,&sheet);gd_input(&dialog,GD_IN_DOWN);gd_input(&dialog,GD_IN_ACCEPT);gd_update(&dialog,1);
    assert(gd_poll(&dialog)==GD_RES_SECOND);
}
int main(int argc, char **argv) {
    fingerprint_sheets();
    outrun_menu(); edit_room(); refused_modes(); drag_menu(); supported_room(0); supported_room(1); supported_room(2); passwords(); filters(); assets(); six_room();
    if (argc == 2 && !strcmp(argv[1], "--no-sockets")) { puts("fe-lan-test: socket-free Outrun menus/start, password, filter, chat, assets and room edit ok"); return 0; }
    refused_socket_modes(); supported_socket_room(0); supported_socket_room(1); supported_socket_room(2);
    static GameCatalog cat; static FeLan host, guest; LanGame g;
    static GvScreen screen; static UgFngObject object[8]; static UgNode node[8]; static int order[8];
    const uint32_t names[8] = {0xa6f52ee0u, 0xba9ba7e3u, 0xbd1c275cu, 0xbd1c275du, 0xbd1c275eu, 0xbd1c275fu, 0xbd1c2760u, 0xbd1c2761u};
    for (int k = 0; k < 8; k++) { object[k].name_hash = names[k]; object[k].type = UG_OBJ_TEXT; node[k].obj = &object[k]; node[k].parent = -1; }
    screen.loaded = screen.enter_done = 1; screen.scene.nodes = node; screen.scene.n = 8; screen.scene.order = order;
    screen.own_pkg = 1; screen.pkg.obj = object; screen.pkg.nobj = 8; object[0].flags = UG_OF_INVISIBLE;
    static UgAssets assets; screen.assets = &assets;
    host.scr = &screen;
    cat.nev = 1; cat.ev[0]=(GcEvent){.id=4142,.kind=N2_RACE_CIRCUIT,.circuit=1};
    net[0] = lan_create(); net[1] = lan_create();
    host.net = net[0]; guest.net = net[1]; host.cat = guest.cat = &cat;
    /* the list, still empty: Left and Right stop at the ends, joining nothing does nothing */
    assert(lan_search(net[1], 9));
    assert(fln_input(&guest, FLN_IN_ACCEPT) == FLN_CREATE);
    fln_input(&guest, FLN_IN_LEFT); assert(guest.button == 0);
    fln_input(&guest, FLN_IN_RIGHT); assert(fln_input(&guest, FLN_IN_ACCEPT) == FLN_NONE);
    fln_input(&guest, FLN_IN_RIGHT); fln_input(&guest, FLN_IN_RIGHT); assert(guest.button == 3);      /* Filter */
    assert(fln_input(&guest, FLN_IN_BACK) == FLN_BACK);
    /* one game found */
    assert(lan_host(net[0], "Host", "RX8", 0)); lan_set_ready(net[0], 1); lan_set_race(net[0], &(LanRace){.event = 4142, .kind = N2_RACE_CIRCUIT, .laps = 2});
    assert(lan_search(net[1], lan_port(net[0]))); run(.3);
    guest.games = lan_games(net[1], guest.game, LAN_FOUND); assert(guest.games == 1 && guest.game[0].race.event == 4142);
    guest.button = 0; assert(!fln_tap(&guest, 0, -99) && guest.button == 1);                          /* first tap selects, second joins */
    assert(fln_tap(&guest, 0, -99) == FLN_IN_ACCEPT && fln_input(&guest, FLN_IN_ACCEPT) == FLN_JOIN);
    assert(fln_tap(&guest, 78, -162) == FLN_IN_ACCEPT);                                                           /* Filter */
    g = guest.game[0]; assert(lan_join(net[1], &g, "Guest", "GOLF")); run(.3);
    /* the room */
    host.in_room = guest.in_room = 1;
    assert(lan_state(net[1]) == LAN_LOBBY && fln_event(&guest) == 0);
    assert(fln_can_start(&host) && fln_input(&host, FLN_IN_ACCEPT) == FLN_START);
    fln_sync(&host, 0);
    assert(!strcmp(node[1].text_override, "Start Race") && node[0].app_hidden);
    assert(!strcmp(node[2].text_override, "Host") && !strcmp(node[3].text_override, "Guest") && !strcmp(node[4].text_override, "OPEN SLOT"));
    assert(fln_input(&guest, FLN_IN_BACK) == FLN_BACK);
    fln_input(&guest, FLN_IN_ACCEPT); run(.3); assert(lan_player(net[0], 1)->ready && fln_input(&guest, FLN_IN_BACK) == FLN_NONE);   /* ready: no way back */
    fln_input(&guest, FLN_IN_ACCEPT); run(.3); assert(!lan_player(net[0], 1)->ready && fln_can_start(&host));
    fln_input(&guest, FLN_IN_ACCEPT); run(.3); assert(fln_can_start(&host) && !fln_can_start(&guest));
    for (int k = 0; k < 5; k++) fln_input(&host, FLN_IN_DOWN);
    assert(host.slot == 3 && fln_input(&host, FLN_IN_ACCEPT) == FLN_CHAT);
    host.slot=2;assert(fln_input(&host,FLN_IN_ACCEPT)==FLN_KICK);
    assert(host.kick_slot == 1 && host.kick_id == lan_player_id(net[0], 1));
    host.slot = 1; assert(fln_input(&host, FLN_IN_ACCEPT) == FLN_EDIT); /* host edits through own row */
    guest.slot = 1; assert(fln_input(&guest, FLN_IN_ACCEPT) == FLN_PRIVATE); /* selected other player */
    guest.slot = 2; assert(fln_input(&guest, FLN_IN_ACCEPT) == FLN_NONE);
    assert(fln_notice_key(LAN_WHY_KICKED) == 0x7d162708u);
    {
        GdSpec sheet; GuiDialog dialog;
        fln_sheet(&sheet, 4, 0, host.kick_name);
        assert(!strcmp(sheet.package, "GenericDialog_ThreeButton.fng") && !sheet.single);
        assert(sheet.label_key[0] == 0x35aaa91cu && !strcmp(sheet.label[0], "Kick Player"));
        assert(sheet.label_key[1] == 0x69b36b15u && sheet.label_key[2]==0x541389e5u && sheet.initial_focus == 2);
        gd_open(&dialog, &sheet); gd_input(&dialog, GD_IN_ACCEPT); gd_update(&dialog, 1);
        assert(gd_poll(&dialog) == GD_RES_THIRD && lan_player(net[0], 1)); /* default Cancel */
        fln_sheet(&sheet, 3, fln_notice_key(LAN_WHY_KICKED), "The host has removed you from the game.");
        assert(sheet.single && sheet.message_key == 0x7d162708u && sheet.label_key[0] == 0x639u);
    }
    assert(fln_notice_key(LAN_WHY_TOO_FEW) == 0xd616e55au);
    assert(fln_tap(&host, -147, -158) == FLN_IN_ACCEPT && host.slot == 0 && fln_input(&host, FLN_IN_ACCEPT) == FLN_START);
    assert(fln_input(&host, FLN_IN_BACK) == FLN_BACK);
    lan_set_race(net[0], &(LanRace){.event = 1, .laps = 2}); run(.3); assert(fln_event(&guest) == -1);           /* a course this copy lacks */
    lan_set_ready(net[1], 0); run(.3); guest.slot = 0;
    fln_input(&guest, FLN_IN_ACCEPT); run(.3); assert(!lan_player(net[0], 1)->ready && !fln_can_start(&host));      /* no Ready, no Start for it */
    lan_set_race(net[0], &(LanRace){.event = 4142, .kind = N2_RACE_CIRCUIT, .laps = 2}); run(.3); assert(fln_event(&guest) == 0);
    assert(lan_start(net[0], lan_race(net[0]))); run(.3);
    fln_sync(&host, 0); fln_countdown(&guest);
    assert(!node[0].app_hidden && !(object[0].flags & UG_OF_INVISIBLE) && node[0].text_override == host.countdown);
    assert(!strcmp(host.countdown, "Race Countdown:  10") && !strcmp(host.countdown, guest.countdown));
    assert(!fln_can_start(&host) && fln_input(&host, FLN_IN_ACCEPT) == FLN_NONE);
    run(1); fln_countdown(&host); assert(!strcmp(host.countdown, "Race Countdown:  9"));
    /* The guest can still toggle ready during the countdown. */
    fln_input(&guest, FLN_IN_ACCEPT); run(.3); fln_sync(&host, 0);
    assert(node[0].app_hidden);
    assert(lan_state(net[0]) == LAN_LOADING && !host.countdown[0]);
    lan_destroy(net[0]); lan_destroy(net[1]);
    puts("fe-lan-test: ok");
    return 0;
}

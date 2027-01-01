#!/usr/bin/env python3
"""Exercise the results gate and drift ranking taken from the production host."""
from pathlib import Path
import subprocess
import tempfile
import shlex

source = Path('src/main.c').read_text()
start = source.index('static int drift_result_place(')
end = source.index('\n}\n', start) + 2
rank_function = source[start:end]
start = source.index('            GfCommand gcmd = {0};')
end = source.index('\n            switch (gcmd.kind)', start)
gate = source[start:end]
start = source.index('            if(race_state==2 && url_live && !results_snapshot.valid')
url_gate = source[start:source.index('\n', start)]
start = source.index('            if(!g_net.on && field_live && gone>=0)')
ko_gate = source[start:source.index('\n', start)]
assert 'if (!(pause_frame && gflow.state == GF_RUNNING))' in gate
opened = source[source.index('pr_open(post, &info);'):]
assert '\n                    pause_frame = 1;\n' in opened[:opened.index('\n                } else {')]
movie = source[source.index('static long play_movie_blocking('):source.index('/* The story movies around a career race')]
assert movie.count('movie_input_event(NULL)') == 2
assert movie.index('movie_input_event(&e)') < movie.index('ms_pump_event(ms, &e)')
assert movie.index('movie_input_event(&sev[si])') < movie.index('ms_pump_event(ms, &sev[si])')
assert 'pause_menu_browse(pause_menu)' in source and 'fem_browse(fem)' in source
assert 'TC_CTX_PRESENTATION' in source
assert 'SpeedBlurMotion *motion=split_view ? &blur_motion_p2 : &blur_motion;' in source
assert 'SpeedBlur *view_blur=split_view ? &speed_blur_p2 : &speed_blur;' in source
assert 'speed_blur_draw_view(view_blur,' in source
assert 'speed_blur_destroy(&speed_blur_p2)' in source
assert 'scene_target.active?0:scene_target.view_y' in source
start = source.index('                        int n = field_round.count, order[RR_MAX_CARS];')
end = source.index('                            if (!k) {', start)
standings = source[start:end] + "\n}\n#undef FIELD_KEY\n"
open_start = source.index('                    pr_open(post, &info);')
open_end = source.index('\n                    printf("results stats', open_start)
open_results = source[open_start:open_end]
# The ending scene has its own test; it only sits between opening the panel and pausing.
cut = open_results.index('                    if (ending_anchor_ready')
tail = '                    if (!ending_presenting) race_ending_free(&ending);\n'
open_results = open_results[:cut] + open_results[open_results.index(tail) + len(tail):]
sim_start = source.index('int sim_steps=pause_frame?0:')
sim_end = source.index(';', sim_start) + 1
sim_steps = source[sim_start:sim_end]
projection_start = source.index('                RrRound *open_round=', source.index('case GF_CMD_OPEN_RESULTS:'))
projection_end = source.index('                char opponent_names', projection_start)
projection = source[projection_start:projection_end]
capture_start = source.index('        if(!g_net.on && race_state==2 && !results_snapshot.valid')
capture_end = source.index('        /* TASK-AV 3:', capture_start)
capture = source[capture_start:capture_end]
split_start = source.index('            if(g_p2.slot>=0 && g_p2.slot<nai && !g_net.on && !knockout_live && world.city.race.kind!=N2_RACE_DRIFT) {', source.index('/* M7 P4: round collectors'))
split_end = source.index('            if (g_net.on && field_live)', split_start)
split_places = source[split_start:split_end]
assert 'racetimer+1>=p2_dev_finish[1]' in source
assert 'g_p2.finish_tick=racetimer+1;' in source
assert 'lp_recover(&g_p2,car,&scene)) {\n                driver->progress.px=car->pos[0];driver->progress.py=car->pos[1];\n                if(downhill_split)rr_drift_cancel(&driver->progress.drift);\n                style_host_recover(&style_player[1]);hud_reset_style(hud2);' in source
assert source.index('if(second_finished)\n            printf("2p: player 2 finished') > split_end
program = r'''
#include "game_flow.h"
#include "race.h"
#include "race_results_projection.h"
#include "race_results_host.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#define PHYS_TICKRATE RR_LEGACY_TICK_HZ
''' + rank_function + r'''
static GfCommand host_step(GameFlow *g, GfHost *h, int pause_frame) {
    GameFlow gflow = *g; GfHost gh = *h; float ui_frame_seconds = .1f;
''' + gate + r'''
    *g = gflow; return gcmd;
}
static RrRound project_field(int url_live,int network,int failed) {
    struct { int on; } g_net={network};
    struct { struct { struct { int kind,maxlaps; } race; } city; } world={.city.race={N2_RACE_DRAG,1}};
    int field_live=1;
    RrRound field_round,url_round;
    assert(rr_round_init(&field_round,4));
    int finished[4]={1,1,0,0}, failures[4]={failed,0,0,1};
    float progress[4]={100,100,50,20};
    assert(!rr_round_step_grace(&field_round,finished,failures,progress,40,0));
    url_round=field_round;
    RaceResultsSnapshot results_snapshot={.round=field_round,.progress={1,1,.5f,.2f},.valid=1};
    field_round.seconds=url_round.seconds=43;
''' + projection + r'''
    return url_live?url_round:field_round;
}
static int waiting_second;
static int tournament_state(RrRound url_round,int url_live,int valid) {
    GfHost gh={.race_state=2};
    int race_state=2;
    RaceResultsSnapshot results_snapshot={.valid=valid};
''' + url_gate + r'''
    return gh.race_state;
}
static RrRound apply_knockout(RrRound field_round,int gone,int network) {
    struct { int on; } g_net={network};
    int field_live=1;
''' + ko_gate + r'''
    return field_round;
}
typedef struct { struct { int failed,finished; } progress; struct { int failed; } drive; int eliminated; } AiRace;
static int p2_still_racing(int racing,int count,const AiRace *drivers) {
    (void)count;(void)drivers;return racing && waiting_second;
}
static RaceResultsSnapshot capture_field(int second,int network,int knocked_out) {
    struct { int on; } g_net={network};
    struct { struct { struct { int active,failed,kind; } race; } city; } world={.city.race={1,1,N2_RACE_CIRCUIT}};
    int race_state=2,ai_race=1,nai=3;
    AiRace race_drivers[RR_MAX_CARS]={0};
    race_drivers[1].eliminated=knocked_out!=0;
    int url_live=0,field_live=1,racetimer=1641;
    RrRound field_round={.count=4,.seconds=27.35+1.0/60},url_round={0};
    if(knocked_out==2) {
        race_drivers[1].progress.finished=1;
        field_round.done[2]=1;field_round.finish_time[2]=27.35;
    }
    RrDriftRoute route={0};
    RaceResultsProjection results_projection={.route=&route,.count=4,.initialized={1,1,1,1},
        .progress={.3f,.34438f,.38322f,.40017f}};
    RaceResultsSnapshot results_snapshot={0};waiting_second=second;
''' + capture + r'''
    return results_snapshot;
}
static void split_finish(int first,int second,int collected) {
    struct { int on; } g_net={0};
    struct { int slot,place; } g_p2={.slot=0};
    struct { struct { struct { int kind,finished; } race; } city; } world={.city.race.kind=N2_RACE_CIRCUIT};
    int knockout_live=0,url_live=0,field_live=collected,finish_place=0,nai=1,race_state=1,second_finished=0;
    RrRound field_round,url_round={0};assert(rr_round_init(&field_round,2));
    int fin[2]={0},failed[2]={0};float progress[2]={0};
    for(int tick=1;tick<=first || tick<=second;tick++) {
        fin[0]=tick>=first;fin[1]=tick>=second;
        world.city.race.finished=fin[0];second_finished=tick==second;
        if(second_finished)g_p2.place=7; /* existing fallback is kept without a usable round */
        assert(race_results_round_step(&field_round,tick,fin,failed,progress,1./60,0)>=0);
''' + split_places + r'''
        if(fin[0])race_state=2;
    }
    if(!collected) { assert(g_p2.place==7 && finish_place==0); return; }
    assert(finish_place==(first<=second?1:2));
    assert(g_p2.place==(second<first?1:2));
    assert(fabs(field_round.finish_time[0]-first/60.)<1e-10);
    assert(fabs(field_round.finish_time[1]-second/60.)<1e-10);
}
int main(void) {
    split_finish(1,1,1);split_finish(5,6,1);split_finish(6,5,1);split_finish(1,1,0);
    float points[] = {200, 300, 200, 900, 400};
    int out[] = {0, 0, 0, 1, 0};
    assert(drift_result_place(points,out,5,0)==3);
    assert(drift_result_place(points,out,5,1)==2);
    assert(drift_result_place(points,out,5,2)==3);
    assert(drift_result_place(points,out,5,3)==5);
    assert(drift_result_place(points,out,5,4)==1);
    points[2] = NAN;
    assert(drift_result_place(points,out,5,0)==0);
    GameFlow g = {0}; GfHost h = {0};
    g.enabled = 1; g.state = GF_RUNNING; h.race_state = 2;
    for (int i=0;i<100;i++) assert(host_step(&g,&h,1).kind==GF_CMD_NONE);
    assert(g.state==GF_RUNNING && g.timer==0);
    int seen=0;
    for (int i=0;i<100;i++) {
        GfCommand c=host_step(&g,&h,0);
        if (c.kind==GF_CMD_OPEN_RESULTS) seen++;
    }
    assert(seen==1 && g.state==GF_RESULTS);
    g.state=GF_QUIT_MAIN;
    assert(host_step(&g,&h,1).kind==GF_CMD_SHOW_LOADING);
    for(int url=0;url<2;url++)for(int failed=0;failed<2;failed++) {
        RrRound r=project_field(url,0,failed);
        assert(r.ready && r.done[2] && !r.failed[2] && r.finish_time[2]==80);
        assert(r.seconds==40 && r.progress[2]==50);
        assert(r.finish_time[0]==40 && r.failed[0]==failed);
        assert(r.finish_time[1]==40 && !r.failed[1]);
        assert(r.failed[3] && r.finish_time[3]==40);
    }
    RrRound net=project_field(0,1,0);
    assert(!net.ready && !net.done[2] && net.finish_time[2]==0);
    RaceResultsSnapshot stopped=capture_field(0,0,0);
    assert(stopped.valid && fabs(stopped.round.seconds-27.35)<1e-10);
    assert(stopped.round.done[0] && stopped.round.failed[0]);
    assert(fabs(stopped.round.finish_time[0]-27.35)<1e-10);
    assert(!capture_field(1,0,0).valid && !capture_field(0,1,0).valid);
    RaceResultsSnapshot ko=capture_field(0,0,1);
    assert(ko.valid && ko.round.done[2] && ko.round.failed[2]);
    RrRound projected;
    assert(race_results_project(&ko,1,&projected) && projected.failed[2]);
    assert(projected.done[1] && !projected.failed[1]);
    /* A last-lap tie can eliminate a rival already stamped by the collector. */
    ko=capture_field(0,0,2);
    assert(ko.valid && ko.round.done[2] && ko.round.failed[2]);
    assert(race_results_project(&ko,1,&projected) && projected.failed[2]);
    assert(projected.finish_time[2]==27.35);
    /* GO has no elapsed time. The two finishers are one tick apart. */
    RrRound round;assert(rr_round_init(&round,3));
    int finished[3]={0},failed[3]={0};float distance[3]={0};
    assert(!race_results_round_step(&round,0,finished,failed,distance,1./60,0));
    assert(round.seconds==0);
    for(int tick=1;tick<=121;tick++) {
        finished[1]=tick>=120;finished[0]=tick>=121;
        failed[2]=race_results_driver_out(0,0,tick<60,0,0);
        assert(!race_results_round_step(&round,tick,finished,failed,distance,1./60,0));
    }
    assert(fabs(round.finish_time[1]-2)<1e-10);
    assert(fabs(round.finish_time[0]-121./60)<1e-10);
    assert(!round.done[2] && !round.failed[2]);
    finished[2]=1;
    assert(race_results_round_step(&round,122,finished,failed,distance,1./60,0)==1);
    assert(round.done[2] && !round.failed[2]);
    assert(!apply_knockout(round,1,1).failed[1]);
    round=apply_knockout(round,1,0);
    assert(round.failed[1] && fabs(round.finish_time[1]-2)<1e-10);
    for(int late=0;late<=1;late++) {
        RrRound heat;assert(rr_round_init(&heat,2));
        int fin[2]={1,0},out[2]={0},places[RR_MAX_CARS]={0};
        float progress[2]={1,.9f};
        assert(tournament_state(heat,1,0)==1 && tournament_state(heat,1,1)==2);
        assert(tournament_state(heat,0,0)==2);
        for(int tick=1;tick<=31 && !heat.ready;tick++) {
            fin[1]=late && tick==5;
            assert(race_results_round_step(&heat,tick,fin,out,progress,1,RR_URL_FINISH_GRACE_SECONDS)>=0);
            if(tick==4)assert(!heat.ready && tournament_state(heat,1,0)==1);
        }
        assert(heat.ready && tournament_state(heat,1,0)==2);
        assert(rr_round_places(&heat,places) && places[0]==1 && places[1]==(late?2:0));
    }
    assert(race_results_driver_out(0,0,1,0,1)); /* drag or network */
    assert(!race_results_driver_out(0,0,1,1,1)); /* finished earlier */
    assert(race_results_driver_out(0,1,0,0,0)); /* elimination */
    assert(race_results_driver_out(1,0,0,0,0)); /* explicit race failure */
    return 0;
}
'''
movie_start = source.index('static void movie_input_event(')
movie_end = source.index('\n}\n', movie_start) + 2
movie_function = source[movie_start:movie_end]
skip_start = source.index('            if (e.type == SDL_QUIT)', source.index('while (SDL_PollEvent(&e))', source.index('int sim_reset=0')))
skip_end = source.index('            if (ending_presenting && ending.playing)', skip_start)
skip_gate = source[skip_start:skip_end]
movie_program = r'''
#include "controls_sdl.h"
#include "touch_controls.h"
#include <assert.h>
#include <string.h>
static CxInput g_cx;
static TouchControls g_touch;
''' + movie_function + r'''
static int skip_frame_event(SDL_Event e, int ending_skip_input) {
    int running=1, delivered=0;
    for (int i=0; i<1; ++i) {
''' + skip_gate + r'''
        delivered++;
    }
    return running ? delivered : -1;
}
int main(void) {
    assert(SDL_Init(SDL_INIT_JOYSTICK)==0);
    int device=SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,6,12,1);
    assert(device>=0);
    g_cx.joy[0]=SDL_JoystickOpen(device); assert(g_cx.joy[0]);
    g_cx.b.pad[0].info.std=1; g_cx.b.pad[0].info.vbtn_axis[0]=4;
    g_cx.b.pad[0].dev.binding[CB_VBTN_FIRST]=CB_ACT_SHIFT_UP;
    g_cx.b.pad[0].dev.binding[CB_BIND_BUTTONS+1]=CB_ACT_CAMERA;
    SDL_JoystickID id=SDL_JoystickInstanceID(g_cx.joy[0]);
    SDL_Event e; memset(&e,0,sizeof e);
    e.type=SDL_CONTROLLERAXISMOTION; e.caxis.which=id; e.caxis.axis=SDL_CONTROLLER_AXIS_TRIGGERLEFT; e.caxis.value=30000;
    assert(cx_joy_edges(&g_cx,&e)==(1u<<CB_ACT_SHIFT_UP));
    e.caxis.value=0; movie_input_event(&e);
    e.caxis.value=30000; assert(cx_joy_edges(&g_cx,&e)==(1u<<CB_ACT_SHIFT_UP));
    memset(&e,0,sizeof e); e.type=SDL_JOYHATMOTION; e.jhat.which=id; e.jhat.hat=0; e.jhat.value=SDL_HAT_UP;
    assert(cx_joy_edges(&g_cx,&e)==(1u<<CB_ACT_CAMERA));
    e.jhat.value=SDL_HAT_CENTERED; movie_input_event(&e);
    e.jhat.value=SDL_HAT_UP; assert(cx_joy_edges(&g_cx,&e)==(1u<<CB_ACT_CAMERA));
    /* Releases during the skip frame update state without reaching the UI. */
    e.jhat.value=SDL_HAT_CENTERED; assert(skip_frame_event(e,1)==0);
    e.jhat.value=SDL_HAT_UP; assert(cx_joy_edges(&g_cx,&e)==(1u<<CB_ACT_CAMERA));
    memset(&e,0,sizeof e); e.type=SDL_CONTROLLERAXISMOTION; e.caxis.which=id;
    e.caxis.axis=SDL_CONTROLLER_AXIS_TRIGGERLEFT; e.caxis.value=0;
    assert(skip_frame_event(e,1)==0);
    e.caxis.value=30000; assert(cx_joy_edges(&g_cx,&e)==(1u<<CB_ACT_SHIFT_UP));
    memset(&e,0,sizeof e); e.type=SDL_CONTROLLERBUTTONDOWN; e.cbutton.button=SDL_CONTROLLER_BUTTON_A;
    assert(skip_frame_event(e,1)==0 && skip_frame_event(e,0)==1);
    e.type=SDL_QUIT; assert(skip_frame_event(e,1)==-1);
    tc_init(&g_touch,1,1,0); g_touch.touch[0].used=1; g_touch.touch[0].btn=TC_GAS;
    g_touch.menu_finger=1; g_cx.virt_held=1u<<CB_ACT_THROTTLE;
    movie_input_event(NULL);
    assert(!g_cx.virt_held && !tc_held(&g_touch) && !g_touch.menu_finger);
#ifdef N2_IOS
    /* Exercise the mobile connection path on the host's virtual device. */
    memset(&e,0,sizeof e); e.type=SDL_JOYDEVICEREMOVED; e.jdevice.which=id;
    assert(skip_frame_event(e,1)==0 && !g_cx.joy[0]);
    assert(!g_cx.hat_prev[0][0] && !g_cx.vbtn_prev[0][0]);
    e.type=SDL_JOYDEVICEADDED; e.jdevice.which=device;
    assert(skip_frame_event(e,1)==0 && g_cx.joy[0] && g_cx.b.pad[0].present);
    e.type=SDL_JOYDEVICEREMOVED; e.jdevice.which=id;
    assert(skip_frame_event(e,1)==0 && !g_cx.joy[0] && !g_cx.b.pad[0].present);
#else
    SDL_JoystickClose(g_cx.joy[0]);
#endif
    SDL_JoystickDetachVirtual(device); SDL_Quit();
    return 0;
}
'''
# Extract the production capture and run it with synthetic finalized banks.
start = source.index('        const int drag_runout =')
end = source.index('        int p2_drives=', start)
runout = source[start:end]
standings_program = r'''
#include "game_flow.h"
#include "race_results_host.h"
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "race.h"
#define PR_STAND_OUT 2
#define PR_STAND_RUNNING 1
#define PR_STAND_FINISHED 0
#define PR_FAIL_DISCONNECTED 100
#define LAN_FAIL_ENGINE 1
#define LAN_FAIL_CRASH 2
typedef struct { float bank; } Drift;
typedef struct { Drift drift; int failed,finished; } Progress;
typedef struct { int failed; } Drive;
typedef struct { Progress progress; Drive drive,gearbox; int eliminated; } AiRace;
typedef struct { int count, done[RR_MAX_CARS], failed[RR_MAX_CARS]; double finish_time[RR_MAX_CARS]; float progress[RR_MAX_CARS]; } Round;
typedef struct { uint32_t points; int place,status,failure; double seconds; } PostRaceStanding;
typedef struct { int kind,failed,finish_place,have_standings,standing_count; uint32_t drift_points; double seconds; PostRaceStanding standing[RR_MAX_CARS]; } Result;
typedef struct { uint32_t score; int failed,quit; } Peer;
typedef Peer LanPlayer;
static Peer peer;
static Peer *ng_player(void *p,int n){(void)p;(void)n;return &peer;}
static int ng_result_key(void *p,Round *r,int k){(void)p;(void)r;(void)k;return 0;}
static int ng_score_place(void *p,uint32_t s,int f){(void)p;(void)s;(void)f;return 1;}
static int lan_result_after(int a,double b,float c,int d,double e,float f){(void)a;(void)b;(void)c;(void)d;(void)e;(void)f;return 0;}
static int lan_score_after(int a,uint32_t s,int b,uint32_t t){return a>b || (a==b && s<t);}
''' + rank_function + r'''
static int keep_racing(int race_state,int ai_race,int drag_active,int failure,int peer,int slot,int career) {
    struct { struct { struct { int failed; } race; } city; } world = {{{failure}}};
    struct { int on; } g_net = {peer};
    struct { int slot; } g_p2 = {slot};
    struct { int active,race; } g_career = {career,0};
    struct { int ready; } url_round={1},field_round={1};
    int p2_racing_on=0,net_racing_on=0,url_live=0,field_live=1;
''' + runout + r'''
    return finish_field;
}
static Result capture(int drag) {
    struct { struct { struct { Drift drift; } race; } city; } world = {{{{200}}}};
    struct { int on; } g_net = {0};
    Round field_round = {0}; field_round.count=5;
    AiRace race_drivers[RR_MAX_CARS] = {0};
    race_drivers[0].progress.drift.bank=300;
    race_drivers[1].progress.drift.bank=200;
    race_drivers[1].progress.finished=1; race_drivers[1].drive.failed=1;
    race_drivers[2].progress.drift.bank=900; race_drivers[2].drive.failed=1;
    race_drivers[3].progress.drift.bank=400;
    float drift_final_score[RR_MAX_CARS] = {200,300,200,900,400};
    int drift_final_out[RR_MAX_CARS] = {0,0,0,1,0}, drift_final_count=5;
    /* Later updates to the live cars must not change the frozen result. */
    world.city.race.drift.bank=999;
    race_drivers[0].progress.drift.bank=999;
    race_drivers[1].progress.failed=1;
    race_drivers[2].drive.failed=0;
    Result info = {0}; info.kind=N2_RACE_DRIFT; info.finish_place=3; info.drift_points=200;
    if(drag) {
        info.kind=N2_RACE_DRAG; info.finish_place=5; info.failed=RR_FAIL_ENGINE;
        field_round.done[0]=field_round.failed[0]=field_round.done[1]=field_round.done[2]=1;
        race_drivers[0].gearbox.failed=1; /* after the projected finish */
        field_round.done[3]=field_round.failed[3]=1;
        race_drivers[2].gearbox.failed=1; /* already out on the finish tick */
        race_drivers[3].progress.failed=RR_FAIL_CRASH; /* still running at the cut */
    }
''' + standings + r'''
    return info;
}
static void pr_open(void *p,Result *info){*(Result *)p=*info;}
static int phys_clock_steps(void *p,double dt){(void)p;(void)dt;return 7;}
int main(void) {
    assert(keep_racing(2,1,1,RR_FAIL_ENGINE,0,-1,0));
    assert(keep_racing(2,1,1,RR_FAIL_CRASH,0,-1,0));
    assert(!keep_racing(1,1,1,RR_FAIL_CRASH,0,-1,0));
    assert(!keep_racing(2,1,1,RR_FAIL_NONE,0,-1,0));
    assert(!keep_racing(2,1,1,RR_FAIL_KNOCKOUT,0,-1,0));
    assert(!keep_racing(2,1,0,RR_FAIL_ENGINE,0,-1,0));
    assert(!keep_racing(2,0,1,RR_FAIL_ENGINE,0,-1,0));
    assert(!keep_racing(2,1,1,RR_FAIL_ENGINE,1,-1,0));
    assert(!keep_racing(2,1,1,RR_FAIL_ENGINE,0,0,0));
    assert(!keep_racing(2,1,1,RR_FAIL_ENGINE,0,-1,1));
    Result drag=capture(1);
    assert(drag.standing[0].status==PR_STAND_OUT && drag.standing[0].failure==RR_FAIL_ENGINE);
    assert(drag.standing[1].status==PR_STAND_FINISHED && !drag.standing[1].failure);
    assert(drag.standing[2].status==PR_STAND_FINISHED && !drag.standing[2].failure);
    assert(drag.standing[3].status==PR_STAND_OUT && drag.standing[3].failure==RR_FAIL_ENGINE);
    assert(drag.standing[4].status==PR_STAND_RUNNING && !drag.standing[4].failure);
    Result info=capture(0), frozen={0};
    assert(info.have_standings && info.standing_count==5);
    assert(info.standing[0].place==3 && info.standing[0].points==200 && info.standing[0].status==PR_STAND_FINISHED);
    assert(info.standing[1].place==2 && info.standing[1].points==300 && info.standing[1].status==PR_STAND_FINISHED);
    assert(info.standing[2].place==3 && info.standing[2].points==200 && info.standing[2].status==PR_STAND_FINISHED);
    assert(info.standing[3].place==5 && info.standing[3].status==PR_STAND_OUT);
    assert(info.standing[4].place==1 && info.standing[4].status==PR_STAND_FINISHED);
    int pause_frame=0, deterministic_sim=0, sim_clock=0; double frame_seconds=.1;
    int finish_parked=1; /* Previous event left the car on a downhill finish stripe. */
    void *post=&frozen;
''' + open_results + '\n' + sim_steps + r'''
    assert(!finish_parked);
    assert(sim_steps==0); info.standing[0].points=999; assert(frozen.standing[0].points==200);
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='port-review-', dir='build/scratch') as temp:
    cfile = Path(temp) / 'test.c'
    binary = Path(temp) / 'test'
    cfile.write_text(program)
    subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror', '-ffunction-sections', '-fdata-sections',
                    '-Isrc', str(cfile), 'src/game_flow.c', 'src/race_rules.c',
                    'src/race_results_projection.c', 'src/drift_route_runtime.c',
                    '-Wl,--gc-sections', '-lm', '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
    cfile.write_text(standings_program)
    subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror', '-ffunction-sections', '-fdata-sections',
                    '-Isrc', str(cfile), 'src/race_rules.c', '-Wl,--gc-sections', '-lm', '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
    cfile.write_text(movie_program)
    sdl_cflags = shlex.split(subprocess.check_output(['pkg-config', '--cflags', 'sdl2'], text=True))
    sdl_libs = shlex.split(subprocess.check_output(['pkg-config', '--libs', 'sdl2'], text=True))
    for platform in ([], ['-DN2_IOS', 'src/controls_store.c']):
        subprocess.run(['cc', '-std=c99', '-D_DEFAULT_SOURCE', '-Wall', '-Wextra', '-Werror',
                        '-Wno-unused-function', '-ffunction-sections', '-fdata-sections', '-Isrc', *sdl_cflags,
                        *platform, str(cfile), 'src/controls_sdl.c', 'src/controls_bind.c', 'src/touch_controls.c',
                        '-Wl,--gc-sections', *sdl_libs, '-lm', '-o', str(binary)], check=True)
        subprocess.run([str(binary)], check=True)
print('port review host: PASS')

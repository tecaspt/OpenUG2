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
assert 'if (!(pause_frame && gflow.state == GF_RUNNING))' in gate
assert 'pr_open(post, &info);\n                    pause_frame = 1;' in source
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
open_end = source.index('\n                    printf(', open_start)
open_results = source[open_start:open_end]
sim_start = source.index('int sim_steps=pause_frame?0:')
sim_end = source.index(';', sim_start) + 1
sim_steps = source[sim_start:sim_end]
program = r'''
#include "game_flow.h"
#include <assert.h>
#include <math.h>
''' + rank_function + r'''
static GfCommand host_step(GameFlow *g, GfHost *h, int pause_frame) {
    GameFlow gflow = *g; GfHost gh = *h; float ui_frame_seconds = .1f;
''' + gate + r'''
    *g = gflow; return gcmd;
}
int main(void) {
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
    return 0;
}
'''
movie_start = source.index('static void movie_input_event(')
movie_end = source.index('\n}\n', movie_start) + 2
movie_function = source[movie_start:movie_end]
movie_program = r'''
#include "controls_sdl.h"
#include "touch_controls.h"
#include <assert.h>
#include <string.h>
static CxInput g_cx;
static TouchControls g_touch;
''' + movie_function + r'''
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
    e.type=SDL_JOYAXISMOTION; e.jaxis.which=id; e.jaxis.axis=4; e.jaxis.value=30000;
    assert(cx_joy_edges(&g_cx,&e)==(1u<<CB_ACT_SHIFT_UP));
    e.jaxis.value=0; movie_input_event(&e);
    e.jaxis.value=30000; assert(cx_joy_edges(&g_cx,&e)==(1u<<CB_ACT_SHIFT_UP));
    memset(&e,0,sizeof e); e.type=SDL_JOYHATMOTION; e.jhat.which=id; e.jhat.hat=0; e.jhat.value=SDL_HAT_UP;
    assert(cx_joy_edges(&g_cx,&e)==(1u<<CB_ACT_CAMERA));
    e.jhat.value=SDL_HAT_CENTERED; movie_input_event(&e);
    e.jhat.value=SDL_HAT_UP; assert(cx_joy_edges(&g_cx,&e)==(1u<<CB_ACT_CAMERA));
    tc_init(&g_touch,1,1,0); g_touch.touch[0].used=1; g_touch.touch[0].btn=TC_GAS;
    g_touch.menu_finger=1; g_cx.virt_held=1u<<CB_ACT_THROTTLE;
    movie_input_event(NULL);
    assert(!g_cx.virt_held && !tc_held(&g_touch) && !g_touch.menu_finger);
    SDL_JoystickClose(g_cx.joy[0]); SDL_JoystickDetachVirtual(device); SDL_Quit();
    return 0;
}
'''
# Extract the production capture and run it with synthetic finalized banks.
standings_program = r'''
#include "game_flow.h"
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <string.h>
#define N2_RACE_DRIFT 4
#define PR_STAND_OUT 2
#define PR_STAND_RUNNING 1
#define PR_STAND_FINISHED 0
typedef struct { float bank; } Drift;
typedef struct { Drift drift; int failed,finished; } Progress;
typedef struct { int failed; } Drive;
typedef struct { Progress progress; Drive drive; int eliminated; } AiRace;
typedef struct { int count, done[RR_MAX_CARS], failed[RR_MAX_CARS]; double finish_time[RR_MAX_CARS]; float progress[RR_MAX_CARS]; } Round;
typedef struct { uint32_t points; int place,status; double seconds; } PostRaceStanding;
typedef struct { int kind,failed,finish_place,have_standings,standing_count; uint32_t drift_points; double seconds; PostRaceStanding standing[RR_MAX_CARS]; } Result;
typedef struct { uint32_t score; } Peer;
static Peer peer;
static Peer *ng_player(void *p,int n){(void)p;(void)n;return &peer;}
static int ng_result_key(void *p,Round *r,int k){(void)p;(void)r;(void)k;return 0;}
static int ng_score_place(void *p,uint32_t s,int f){(void)p;(void)s;(void)f;return 1;}
static int lan_result_after(int a,double b,float c,int d,double e,float f){(void)a;(void)b;(void)c;(void)d;(void)e;(void)f;return 0;}
static int lan_score_after(int a,uint32_t s,int b,uint32_t t){return a>b || (a==b && s<t);}
''' + rank_function + r'''
static Result capture(void) {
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
''' + standings + r'''
    return info;
}
static void pr_open(void *p,Result *info){*(Result *)p=*info;}
static int phys_clock_steps(void *p,double dt){(void)p;(void)dt;return 7;}
int main(void) {
    Result info=capture(), frozen={0};
    assert(info.have_standings && info.standing_count==5);
    assert(info.standing[0].place==3 && info.standing[0].points==200 && info.standing[0].status==PR_STAND_FINISHED);
    assert(info.standing[1].place==2 && info.standing[1].points==300 && info.standing[1].status==PR_STAND_FINISHED);
    assert(info.standing[2].place==3 && info.standing[2].points==200 && info.standing[2].status==PR_STAND_FINISHED);
    assert(info.standing[3].place==5 && info.standing[3].status==PR_STAND_OUT);
    assert(info.standing[4].place==1 && info.standing[4].status==PR_STAND_FINISHED);
    int pause_frame=0, deterministic_sim=0, sim_clock=0; double frame_seconds=.1;
    void *post=&frozen;
''' + open_results + '\n' + sim_steps + r'''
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
                    '-Wl,--gc-sections', '-lm', '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
    cfile.write_text(standings_program)
    subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror', '-ffunction-sections', '-fdata-sections',
                    '-Isrc', str(cfile), 'src/race_rules.c', '-Wl,--gc-sections', '-lm', '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
    cfile.write_text(movie_program)
    sdl_cflags = shlex.split(subprocess.check_output(['pkg-config', '--cflags', 'sdl2'], text=True))
    sdl_libs = shlex.split(subprocess.check_output(['pkg-config', '--libs', 'sdl2'], text=True))
    subprocess.run(['cc', '-std=c99', '-D_DEFAULT_SOURCE', '-Wall', '-Wextra', '-Werror',
                    '-Wno-unused-function', '-ffunction-sections', '-fdata-sections', '-Isrc', *sdl_cflags,
                    str(cfile), 'src/controls_sdl.c', 'src/controls_bind.c', 'src/touch_controls.c',
                    '-Wl,--gc-sections', *sdl_libs, '-lm', '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print('port review host: PASS')

#!/usr/bin/env python3
"""Run the production paused replay camera path against the real camera module."""
from pathlib import Path
import subprocess
import tempfile

source = Path('src/main.c').read_text()
def through(start, end):
    a = source.index(start)
    return source[a:source.index(end, a)]

gamecam_type = through('typedef struct {\n    CamState cam, render_before;', '\n\n/* Veto probes')
apply_option = through('static void gamecam_apply_option(', '\nstatic void gamecam_init')
gamecam_tick = through('static void gamecam_tick(', '\n\nstatic int prepare_body_kit')
action = through('            if (ra == RS_CAMERA) {', ' else if (ra == RS_EXIT)')
camera_update = through('            int cut,moved=rh_update(', '\n            rh_pose(replay,0,&replay_pose);')
assert 'gc = replay_camera; replay_return = 1;' in source
assert 'rh_is_open(replay) ? replay_pose.nitro_glow : nitro_fx' in source
program = r'''
#include "camera.h"
#include "replay_director.h"
#include <assert.h>
#include <math.h>
#include <string.h>
#define PHYS_TICKRATE 60
#define RS_CAMERA 1
typedef struct { int contact_mask; } PhysRideState;
typedef struct { int unused; } GameCamProbe;
typedef struct { float pos[3],vel[2],head; int ride_ready; PhysRideState ride; } AiCar;
typedef struct { AiCar *player; } ReplayPose;
typedef struct { struct {struct {int n;} fx;} purge,flame; } Exhaust;
static int resets, audio_calls, consumed, effects;
static ReplayDirector director;
static void rh_camera_cycle(void *r){(void)r;replay_director_cycle(&director);}
static int rh_camera_option(void *r){(void)r;return director.option;}
static int rh_camera_pose(void *r,NisFlyoverPose *p,int *cut){(void)r;(void)p;*cut=0;return 0;}
static int gamecam_blocked(void *p,const float a[3],const float b[3],const float c[3]){(void)p;(void)a;(void)b;(void)c;return 0;}
static void phys_ride_body_up(const PhysRideState *r,float h,float u[3]){(void)r;(void)h;u[0]=u[1]=0;u[2]=1;}
static int rh_update(void *r,double t,int *cut){(void)r;(void)t;*cut=0;return consumed;}
static int rh_playing(void *r){(void)r;return 0;}
static int rh_pose(void *r,int ahead,ReplayPose *p){(void)r;assert(ahead==0);p->player->pos[0]=10;return 1;}
static void replay_effects_clear(int *p){(*p)++;resets++;}
static void audio_replay(int d,int x){(void)d;(void)x;audio_calls++;}
''' + gamecam_type + '\n' + apply_option + '\n' + gamecam_tick + r'''
int main(void) {
    replay_director_reset(&director,0);
    GameCam gc={0}; cam_init(&gc.cam); cam_settings_defaults(&gc.settings);
    gc.settings.opt[0]=CAM_OPT_FAR; gamecam_apply_option(&gc);
    float pos[3]={10,0,0},vel[2]={0,0};
    gamecam_tick(&gc,pos,vel,0,NULL,0,0,NULL,1);
    GameCam replay_camera=gc;
    int replay_authored_camera=0; NisFlyoverPose replay_camera_pose={0};
    int replay_cut=0, replay_camera_cut, deterministic_sim=0, adev=0, gc_drift=0;
    double frame_seconds=.1; float car_body_ride=0; void *replay=&gc;
    AiCar render_player={0}; Exhaust replay_exhaust={0};
    replay_exhaust.purge.fx.n=17; replay_exhaust.flame.fx.n=19;
    int replay_effects=23; effects=29;
    CamCarFrame frame;float up[3]={0,0,1};cam_car_axes(0,up,&frame);frame.pos[0]=10;
    int seen=0, previous=gc.cam.effective;
    CamPose last; cam_render_pose(&gc.render_before,&gc.cam,&frame,0,&last);
    for (int i=0;i<5;i++) {
        int ra=RS_CAMERA; replay_camera_cut=0; replay_cut=0;
''' + action + r'''
''' + camera_update + r'''
        CamPose pose;cam_render_pose(&gc.render_before,&gc.cam,&frame,0,&pose);
        assert(pose.view==cam_view_for_option(gc.settings.opt[0]));
        assert(pose.view!=previous); previous=pose.view;
        assert(memcmp(pose.eye,last.eye,sizeof pose.eye) || memcmp(pose.look,last.look,sizeof pose.look) || pose.fov_bau!=last.fov_bau);
        last=pose;
        seen|=1<<gc.settings.opt[0];
        assert(!cut && !moved && replay_camera_cut && !replay_authored_camera);
        assert(!resets && !audio_calls && replay_cut && replay_effects==23 && effects==29);
        assert(replay_exhaust.purge.fx.n==17 && replay_exhaust.flame.fx.n==19);
    }
    assert(seen==(1<<CAM_NOPT)-1);
    gc=replay_camera;
    assert(gc.settings.opt[0]==CAM_OPT_FAR && gc.cam.effective==replay_camera.cam.effective);
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='replay-view-', dir='build/scratch') as temp:
    cfile = Path(temp)/'test.c'; binary = Path(temp)/'test'
    cfile.write_text(program)
    subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-Wno-unused-function','-ffunction-sections','-fdata-sections',
                    '-Isrc',str(cfile),'src/camera.c','src/replay_director.c','src/replay_camera.c','-Wl,--gc-sections','-lm','-o',str(binary)],check=True)
    subprocess.run([str(binary)],check=True)
print('replay view host: PASS')

/* Headless host lifecycle, using the production tick dispatch and effect routines. */
#include "../src/replay_host.c"
#include "replay_effects.h"
#include <assert.h>
void replay_screen_reveal(ReplayScreen *s) { (void)s; }
void replay_screen_slow(ReplayScreen *s, int slow) { (void)s; (void)slow; }
void replay_screen_close(ReplayScreen *s) { (void)s; }
void replay_screen_sync(ReplayScreen *s, int p, unsigned l, unsigned ls, double a, double b, double c,
                        const double *m, size_t n, float dt) {
    (void)s;(void)p;(void)l;(void)ls;(void)a;(void)b;(void)c;(void)m;(void)n;(void)dt;
}
static ReplayEffects live, saved, shown;
static NosPurge effects[TYRE_FX_SURFACES];
static int ground(void *user, int wheel, float x, float y, float z, float *height) {
    (void)user;(void)wheel;(void)x;(void)y;(void)z; *height=0; return 1;
}
static int update(ReplayHost *h, double dt) {
    int cut; ReplayFrame f; int n=0; TmGround g={ground,NULL,0};
    rh_update(h,dt,&cut);
    if(cut)replay_effects_clear(&shown);
    for(size_t i=0;rh_effect_tick(h,i,&f);i++) { replay_effects_tick(&shown,&f.cars[1],effects,&g); n++; }
    return n;
}
static unsigned shot_hash(const char *p) {
    unsigned h=~0u;while(*p)h=h*33u+(unsigned char)*p++;return h;
}
static void camera_return_test(void) {
    ReplayCameraKey key={0};key.enabled=2;key.curve.lens[0]=key.curve.lens[1]=35;
    key.curve.eye[0][0]=key.curve.eye[1][0]=-5;
    ReplayCameraTrack tracks[4];
    for(int i=0;i<4;i++)tracks[i]=(ReplayCameraTrack){.group=shot_hash("Speed"),.duration=3,.count=1,.keys=&key};
    for(int authored=0;authored<2;authored++)for(int mode=0;mode<3;mode++) {
        ReplayHost h={0};ReplayFrame f={0};int jumped;
        assert(replay_init(&h.rec,3,2));
        f.cars[1].flags=REPLAY_PRESENT;f.cars[1].speed=20.f/REPLAY_HZ;
        for(int w=0;w<4;w++)f.cars[1].fx.wheel[w].flags=1;
        assert(replay_push(&h.rec,&f));f.time=1./REPLAY_HZ;assert(replay_push(&h.rec,&f));
        h.open=1;h.camera_default=3;
        if(authored)h.cameras=(ReplayCameraData){.tracks=tracks,.count=4};
        if(mode==1)assert(replay_seek(&h.rec,1./REPLAY_HZ)); /* end */
        if(mode==2)replay_play(&h.rec,1); /* playing, with no simulation step */
        assert(rh_update(&h,0,&jumped)==0);
        size_t cursor=h.rec.cursor;
        for(int i=1;i<=5;i++) {
            rh_camera_cycle(&h);assert(h.director.selector==i && rh_camera_option(&h)==i-1);
            assert(rh_update(&h,0,&jumped)==0 && !jumped);
            assert(h.rec.cursor==cursor && h.effect_next==h.effect_end);
        }
        h.director.random=1500; /* fallback draw in the last interval */
        double input_clock=h.director.input_clock;
        rh_camera_cycle(&h);assert(!h.director.selector && h.director.manual_return);
        assert(rh_update(&h,mode==2?.001:0,&jumped)==0 && !jumped);
        assert(h.rec.cursor==cursor && h.effect_next==h.effect_end);
        assert(h.director.input_clock==input_clock && !h.director.manual_return);
        if(authored) {
            NisFlyoverPose pose;int cut=0;
            assert(rh_camera_pose(&h,&pose,&cut) && cut && h.director.active);
        } else {
            assert(!h.director.active && rh_camera_option(&h)!=4);
        }
        replay_free(&h.rec);
    }
    {
        ReplayHost h={0};ReplayFrame f={0};int jumped;
        assert(replay_init(&h.rec,3,2));
        f.cars[1].flags=REPLAY_PRESENT;
        assert(replay_push(&h.rec,&f));f.time=1;assert(replay_push(&h.rec,&f));
        h.open=1;h.camera_default=4;
        assert(rh_update(&h,0,&jumped)==0);
        for(int i=1;i<=5;i++) {
            rh_camera_cycle(&h);assert(h.director.selector==i);
        }
        assert(rh_camera_option(&h)==4);
        assert(replay_seek(&h.rec,1));h.jumped=1;
        rh_camera_cycle(&h);
        assert(rh_update(&h,0,&jumped)==0 && jumped);
        assert(h.rec.cursor==1 && !h.director.selector && !h.director.manual_return);
        assert(rh_camera_option(&h)!=4 && !h.director.active);
        assert(h.effect_next==h.effect_end);
        replay_free(&h.rec);
    }
}
int main(void) {
    camera_return_test();
    static ReplayHost h;
    ReplayFrame f={0}; TyreFxWheel wheel[4]={{0}}, got[4];TmWheelIn marks[4]={{0}}, restored[4];
    float pos[3]={100,200,1}, origin[3]={100,200,1}, v[3]={10,-2,0}, o[3], velocity[3];
    for(int i=0;i<4;i++) {
        wheel[i]=(TyreFxWheel){.contact=1,.surface=1,.slip=40,.lateral=-6,.point={100,200,.3f}};
        marks[i]=(TmWheelIn){.contact=1,.sliding=1,.u=1,.N=4,.U={10,-2,0},.C={100,200,.3f},.l={0,1,0},.surface=1,.width=.22f};
    }
    memcpy(f.cars[1].pos,pos,sizeof pos);f.cars[1].flags=REPLAY_PRESENT|REPLAY_NITROUS;
    f.cars[1].fx.flags=REPLAY_FX_MARKS;f.cars[1].fx.flame=.7f;f.cars[1].fx.impact=.2f;
    replay_fx_pack(&f.cars[1].fx,pos,wheel,marks,origin,v);
    replay_fx_unpack(&f.cars[1].fx,pos,got,restored,o,velocity);
    for(int i=0;i<4;i++) {
        assert(got[i].contact && !got[i].gripping && got[i].surface==1 && got[i].slip==40 && got[i].lateral==-6);
        assert(fabsf(got[i].point[2]-.3f)<.001f && restored[i].N==4 && restored[i].u==1);
        assert(fabsf(restored[i].width-.22f)<.002f && restored[i].l[1]==1 && restored[i].sliding);
    }
    assert(!memcmp(v,velocity,sizeof v) && !memcmp(o,origin,sizeof o));
    {
        static ReplayHost captured;
        AiCar car={.pos={100,200,1},.head=.3f,.spd=.5f}, other=car;
        DrivePresentation live_body={.valid=1,.axes={.forward={1,0,0},.lateral={0,1,0},.up={0,0,1}},.origin={100,200,1}};
        DrivePresentation body_before=live_body;
        char present[1]={1};
        ReplayPose input={.player=&car,.body=&live_body,.cars=&other,.count=1,.fx=f.cars[1].fx,.nitrous=1,.rpm=4300,.gear=3,.nitro_glow=.25f};
        for(int w=0;w<4;w++) input.spinner_phase[w]=(w%2?-1.f:1.f)*(w+1)*8.f;
        rh_record(&captured,7,1,1,&input,present);
        ReplayFrame recorded;assert(replay_tick(&captured.rec,0,&recorded));
        assert(!memcmp(&recorded.cars[1].fx,&input.fx,sizeof input.fx));
        assert(recorded.cars[1].rpm==4300 && recorded.cars[2].flags&REPLAY_PRESENT);
        assert(recorded.nitro_glow==.25f);
        assert(!memcmp(recorded.spinner_phase,input.spinner_phase,sizeof input.spinner_phase));
        input.nitro_glow=.75f;
        for(int w=0;w<4;w++) input.spinner_phase[w]*=3;
        present[0]=0;rh_record(&captured,7,2,1,&input,present);
        captured.open=1; replay_play(&captured.rec,1); captured.clock.remainder=.5/PHYS_TICKRATE;
        AiCar shown_car={0};ReplayPose shown_pose={.player=&shown_car};
        assert(rh_pose(&captured,0,&shown_pose) && fabsf(shown_pose.nitro_glow-.5f)<.00001f);
        for(int w=0;w<4;w++) assert(shown_pose.spinner_phase[w]==(w%2?-1.f:1.f)*(w+1)*16.f);
        replay_seek(&captured.rec,2.0/PHYS_TICKRATE); replay_play(&captured.rec,0);
        assert(rh_pose(&captured,0,&shown_pose) && fabsf(shown_pose.nitro_glow-.75f)<.00001f);
        assert(!memcmp(shown_pose.spinner_phase,input.spinner_phase,sizeof input.spinner_phase));
        assert(!rh_present(&captured,0,1));
        assert(rh_present(&captured,1,1) && !rh_present(&captured,-1,0));
        assert(replay_seek(&captured.rec,1.0/PHYS_TICKRATE));
        assert(rh_pose(&captured,0,&shown_pose) && rh_present(&captured,0,0));
        for(int w=0;w<4;w++) assert(shown_pose.spinner_phase[w]==(w%2?-1.f:1.f)*(w+1)*8.f);
        /* Camera's ahead sample must not replace the displayed presence. */
        assert(rh_pose(&captured,1,&shown_pose) && rh_present(&captured,0,0));
        assert(!memcmp(shown_pose.spinner_phase,input.spinner_phase,sizeof input.spinner_phase));
        assert(rh_pose(&captured,0,&shown_pose));
        for(int w=0;w<4;w++) assert(shown_pose.spinner_phase[w]==(w%2?-1.f:1.f)*(w+1)*8.f);
        assert(replay_seek(&captured.rec,2.0/PHYS_TICKRATE));
        assert(rh_pose(&captured,0,&shown_pose) && !rh_present(&captured,0,1));
        captured.open=0;
        assert(rh_present(&captured,0,1) && !rh_present(&captured,0,0));
        assert(captured.rec.fx_mask==(1u<<1) && recorded.cars[2].fx.flame==0);
        rh_flame(&captured,.9f);assert(replay_tick(&captured.rec,1,&recorded) && recorded.cars[1].fx.flame==.9f);
        DrivePresentation shown_body=live_body;rh_effect_body(&captured,&recorded,&shown_body);
        assert(!memcmp(&live_body,&body_before,sizeof live_body) && shown_body.axes.up[2]==1);
        rh_forget(&captured);
        assert(!rh_available(&captured));
        present[0]=1;
        rh_record(&captured,7,2,1,&input,present);
        assert(replay_tick(&captured.rec,0,&recorded) && (recorded.cars[2].flags&REPLAY_PRESENT));
        replay_free(&captured.rec);
    }
    NosPurge *g=&effects[1];g->plain=1;g->nemitter=1;g->part.nozzle[0][0]=1;
    g->emitter[0].def=(ShopFxDef){.cols=1,.rows=1,.rate=2,.life=3,.reach=100};
    for(int i=0;i<3;i++)g->emitter[0].axis[i][i]=1;
    assert(replay_init(&h.rec,180,2));
    for(int i=0;i<180;i++) {
        f.time=i/60.;f.nitro_glow=i/180.f;f.cars[1].pos[0]=100+i*.2f;
        assert(replay_push(&h.rec,&f));
    }
    replay_effects_clear(&live);TmGround floor={ground,NULL,0};
    for(int i=0;i<30;i++)replay_effects_tick(&live,&f.cars[1],effects,&floor);
    assert(live.tyre.fx[1].n>0);memcpy(&saved,&live,sizeof saved);
    AiCar player={.pos={99,88,77},.head=2}, before=player, render=player;
    DrivePresentation body={0}, before_body=body;
    h.open=h.jumped=1;replay_seek(&h.rec,0);replay_play(&h.rec,1);
    for(int i=0;i<30;i++)assert(update(&h,1./60)==1);
    assert(shown.ticks==30 && shown.tyre.fx[1].n>0);
    int strips=0;for(int i=0;i<TM_MAX_STRIPS;i++)strips+=shown.marks.strip[i].used;
    assert(strips>0);
    ReplayPose pose={.player=&render,.body=&body};assert(rh_pose(&h,0,&pose));
    assert(pose.fx.flame==.7f && pose.nitrous && render.pos[0]>100);
    act(&h,RS_PLAY_PAUSE);static ReplayEffects frozen;memcpy(&frozen,&shown,sizeof frozen);
    assert(update(&h,.13)==0 && !rh_playing(&h) && rh_alpha(&h)==0);
    assert(!memcmp(&frozen,&shown,sizeof frozen));
    float pause_glow=pose.nitro_glow;
    act(&h,RS_CAMERA);assert(rh_take_action(&h)==RS_CAMERA);
    assert(update(&h,.13)==0 && !memcmp(&frozen,&shown,sizeof frozen));
    assert(rh_pose(&h,0,&pose) && pose.nitro_glow==pause_glow);
    act(&h,RS_PLAY_PAUSE);act(&h,RS_SLOW);
    for(int i=0;i<3;i++)assert(update(&h,1./60)==0);
    assert(shown.ticks==30);assert(update(&h,1./60)==1 && shown.ticks==31);
    replay_seek(&h.rec,1.5);h.jumped=1;
    act(&h,RS_BACK);assert(update(&h,0)==0);
    assert(shown.ticks==0 && !shown.tyre.fx[1].n && !shown.skids.count);
    for(int i=0;i<TM_MAX_STRIPS;i++)assert(!shown.marks.strip[i].used);
    for(int i=0;i<4;i++)update(&h,1./60);
    assert(shown.ticks==1);
    replay_seek(&h.rec,2.9);h.jumped=1;update(&h,0);
    replay_slow(&h.rec,0);assert(update(&h,.13)==5 && !rh_playing(&h));
    replay_seek(&h.rec,0);h.jumped=1;replay_play(&h.rec,1);update(&h,0);
    assert(!shown.ticks && !shown.tyre.fx[1].n);
    rh_close(&h);assert(!rh_pose(&h,0,&pose));
    assert(!memcmp(&live,&saved,sizeof live) && !memcmp(&player,&before,sizeof player) && !memcmp(&body,&before_body,sizeof body));
    replay_free(&h.rec);
    puts("replay-host-test: quantisation, smoke/marks, seek/loop clear, pause, slow, catch-up, live state: ok");
    return 0;
}

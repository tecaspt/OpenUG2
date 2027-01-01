/* Offline callback and replay checks with the installed pass-by bank. */
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/audio.c"
#include "../src/sfx_game.c"
enum { BLOCK=882 };
static double energy(int blocks,double *left,double *right) {
    double sum=0; *left=*right=0;
    for(int k=0;k<blocks;k++) {
        audio_game_mix(BLOCK);
        for(int i=0;i<BLOCK;i++) {
            float l=g_mix[2*i],r=g_mix[2*i+1];
            *left+=fabsf(l); *right+=fabsf(r); sum+=(double)l*l+(double)r*r;
        }
    }
    return sum;
}
static void start(SDL_AudioDeviceID device,SfxGame *g,TrafficSoundFrame *frame) {
    TrafficSoundFrame disabled=*frame;
    TrafficEmitter car=frame->car[0]; car.enabled=0; disabled.car=&car;
    for(int i=0;i<160;i++) audio_traffic_effects_frame(device,&disabled,.02f,0);
    audio_traffic_effects_frame(device,frame,.02f,0);
    assert(g->traffic.pass[0].event>=STITCH_PASS_FIRST);
}
int main(void) {
    const char *root=getenv("OPENUG2_DATA");
    if(!root || !*root) { puts("pass host needs installed game data"); return 0; }
    assert(SDL_Init(SDL_INIT_AUDIO)==0); SDL_AudioSpec want={0},have;
    want.freq=44100;want.format=AUDIO_S16SYS;want.channels=2;want.samples=1024;
    SDL_AudioDeviceID device=SDL_OpenAudioDevice(NULL,0,&want,&have,0); assert(device);
    output_channels=2;SfxGame *g=g_sfx_game=sfg_create_builtin(root,44100);
    assert(g && (sfg_groups(g)&SFG_HAS_PASS));
    audio_mix_levels_load(root);g_engine.master_volume=0;g_tire_gain=0;g_sfx_master=1;
    TrafficEmitter car={0};car.present=car.enabled=1;car.generation=1;car.car.pos[0]=4;
    TrafficSoundFrame f={.car=&car,.count=1,.locals=1,.look={0,-1},.master=1,.effects=1};
    f.local[0]=traffic_listener((float[]){0,0,0},(float[]){50,0,0},(float[]){1,0,0});
    for(int profile=0;profile<AUDIO_MIX_COUNT;profile++) {
        audio_mix_select(device,(AudioMixProfile)profile);
        assert(mix_available[profile] && game_mix==&game_profiles[profile]);
        assert(game_mix->traffic_reference>0 && game_mix->passing.distance.loaded);
        audio_traffic_effects_frame(device,&f,.02f,1);start(device,g,&f);
        assert(!g->traffic.request[0].patch);
        int db=pass_output_db(&game_mix->passing,traffic_volume_db(game_mix->passing.master,1,1),50);
        TrafficPosition at=traffic_position(4,0,0,-1);
        assert(g->traffic.pass[0].level==pass_level(&game_mix->passing,at,db));
        int full=g->traffic.pass[0].level;
        f.effects=.5f; audio_traffic_effects_frame(device,&f,.02f,0);
        assert(g->traffic.pass[0].level>0 && g->traffic.pass[0].level<full);
        f.effects=0; audio_traffic_effects_frame(device,&f,.02f,0);
        assert(g->traffic.pass[0].event && !g->traffic.pass[0].level);
        f.effects=1; audio_traffic_effects_frame(device,&f,.02f,0);
        double l,r; assert(energy(20,&l,&r)>0 && l>r*10);
        double time=g->traffic.time;uint64_t phase=g->pass.phase;
        audio_traffic_effects_frame(device,NULL,.02f,0); assert(g->traffic.time==time);
        assert(energy(1,&l,&r)==0 && g->pass.phase==phase);
        audio_traffic_effects_frame(device,&f,.02f,0);
        g_sfx_master=0;assert(energy(1,&l,&r)==0);g_sfx_master=1;
        assert(g->pass.graph[0].event && !g->pass.graph[0].finished);
        uint64_t saved_phase=g->pass.phase; double saved_time=g->traffic.time;
        SfxPlayer *saved=g->pass.note[0][0].player;
        audio_replay(device,1);assert(g->present && !g->pass.rate);
        (void)energy(2,&l,&r);audio_replay(device,0);
        assert(g->pass.phase==saved_phase && g->traffic.time==saved_time && g->pass.note[0][0].player==saved);
        int retired=0;
        for(int i=0;i<200;i++) {
            (void)energy(1,&l,&r); audio_traffic_effects_frame(device,&f,.02f,0);
            if(!g->traffic.pass[0].event) { retired=1; break; }
        }
        assert(retired);
        unsigned sequence=g->traffic.variants.next;
        audio_traffic_effects_frame(device,NULL,.02f,1);assert(g->traffic.variants.next==sequence);
        audio_traffic_effects_frame(device,&f,.02f,0);start(device,g,&f);
        f.local[0].speed=f.local[0].velocity[0]=0;audio_traffic_effects_frame(device,&f,.02f,0);
        assert(!g->traffic.pass[0].event && !g->pass.graph[0].event);
        f.local[0].speed=f.local[0].velocity[0]=50;
    }
    audio_mix_select(device,AUDIO_MIX_ROAD);
    game_profiles[AUDIO_MIX_ROAD].horn.distance.loaded=0;
    audio_traffic_effects_frame(device,&f,.02f,1);start(device,g,&f);
    assert(g->traffic.pass[0].event && !g->traffic.request[0].patch);
    game_profiles[AUDIO_MIX_ROAD].horn.distance.loaded=1;
    game_profiles[AUDIO_MIX_ROAD].passing.distance.loaded=0;
    audio_traffic_effects_frame(device,&f,.02f,1);
    car.car.pos[0]=10;car.car.velocity[0]=-10;f.local[0].speed=f.local[0].velocity[0]=20;
    for(int i=0;i<365 && !g->traffic.request[0].patch;i++) audio_traffic_effects_frame(device,&f,.02f,0);
    assert(g->traffic.request[0].patch && !g->traffic.pass[0].event);
    game_profiles[AUDIO_MIX_ROAD].passing.distance.loaded=1;
    sfg_destroy(g);g_sfx_game=NULL;SDL_CloseAudioDevice(device);SDL_Quit();
    puts("pass host tests passed");return 0;
}

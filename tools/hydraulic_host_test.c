/* Installed hydraulic bank through the normal gameplay mixer. */
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/audio.c"
#include "../src/sfx_game.c"

static double energy(int n) {
    double sum=0;
    audio_game_mix(n);
    for (int i=0;i<n;i++) {
        float l=g_mix[2*i],r=g_mix[2*i+1];
        assert(isfinite(l) && l==r);
        sum+=(double)l*l;
    }
    return sum;
}

static void check_profile(SDL_AudioDeviceID device,SfxGame *g,int profile) {
    audio_mix_select(device,(AudioMixProfile)profile);
    assert(mix_available[profile] && game_mix==&game_profiles[profile]);
    assert(game_mix->hydraulic_reference>0 && game_mix->hydraulic.distance.loaded);
    TrafficSoundFrame f={.locals=1,.eye={-6,0},.master=1,.effects=1};
    HydraulicSoundStep lift={{2,2,0,0},0};
    HydraulicSoundStep release={{1,1,0,0},0};
    HydraulicSoundStep burst[]={{{3,3,0,0},3},{{3,3,0,0},0},{{3,3,0,0},0}};
    HydraulicAudio *a=&g->hydraulic;
    assert(!g->hydraulic_on && !energy(128));
    audio_hydraulic_frame(device,&f,&lift,1,1);
    assert(g->hydraulic_on && a->level==5481 && a->triggers.attached==1 && !a->bouncing);
    assert(energy(713)>0);
    uint64_t phase=a->phase;
    SfxPlayer *player=a->motion[0].note[0].player;
    int handle=a->motion[0].note[HYD_TRAVEL].handle;
    assert(sfx_active(player,handle));
    audio_hydraulic_frame(device,NULL,NULL,0,0);
    assert(!energy(882) && phase==a->phase);
    audio_hydraulic_frame(device,&f,&lift,1,0);
    assert(energy(740)>0 && a->motion[0].note[HYD_TRAVEL].handle==handle);
    audio_hydraulic_frame(device,&f,&release,1,0);
    assert(!a->triggers.attached && a->motion[0].graph.released);
    assert(energy(882)>0);
    audio_hydraulic_frame(device,&f,burst,3,0);
    assert(a->bouncing && a->triggers.attached==1 && energy(495)>0);
    phase=a->phase;
    int bounce=a->bounce.handle;
    assert(sfx_active(a->bounce.player,bounce));
    audio_replay(device,1);
    assert(g->present && !a->rate && !g->hydraulic_on);
    audio_hydraulic_frame(device,&f,&lift,1,1);
    assert(!energy(512));
    audio_replay(device,2);
    audio_replay(device,0);
    assert(!g->present && g->hydraulic_on && phase==a->phase);
    assert(a->motion[0].note[0].player==player && sfx_active(a->bounce.player,bounce));
    assert(energy(517)>0);
    g_sfx_master=0;
    assert(!energy(517));
    g_sfx_master=1;
    f.eye[0]=-200;
    audio_hydraulic_frame(device,&f,&lift,1,0);
    assert(!a->level);
    f.eye[0]=-4;f.effects=.5f;
    audio_hydraulic_frame(device,&f,&lift,1,0);
    assert(a->level>0 && a->level<5481);
    f.master=0;
    audio_hydraulic_frame(device,&f,&lift,1,1);
    assert(!a->level && !energy(882));
    f.master=f.effects=1;
    audio_hydraulic_frame(device,&f,&lift,1,1);
    assert(energy(512)>0);
    audio_hydraulic_frame(device,NULL,NULL,0,1);
    assert(!g->hydraulic_started && !a->triggers.attached && !a->bouncing && !energy(882));
}

int main(void) {
    const char *root=getenv("OPENUG2_DATA");
    if (!root || !*root) {
        puts("hydraulic host needs installed game data");
        return 0;
    }
    assert(!SDL_Init(SDL_INIT_AUDIO));
    SDL_AudioSpec want={0},have;
    want.freq=44100;want.format=AUDIO_S16SYS;want.channels=2;want.samples=1024;
    SDL_AudioDeviceID device=SDL_OpenAudioDevice(NULL,0,&want,&have,0);
    assert(device);
    output_channels=2;
    SfxGame *g=g_sfx_game=sfg_create_builtin(root,44100);
    assert(g && (sfg_groups(g)&SFG_HAS_HYDRAULIC));
    g_engine.master_volume=0;g_tire_gain=0;g_sfx_master=1;
    audio_mix_levels_load(root);
    for (int i=0;i<AUDIO_MIX_COUNT;i++) check_profile(device,g,i);
    audio_mix_select(device,AUDIO_MIX_ROAD);
    TrafficSoundFrame f={.locals=1,.master=1,.effects=1};
    HydraulicSoundStep up={{0,0,2,2},1};
    game_profiles[AUDIO_MIX_ROAD].hydraulic.distance.loaded=0;
    audio_hydraulic_frame(device,&f,&up,1,1);
    assert(!g->hydraulic_on && !energy(512));
    game_profiles[AUDIO_MIX_ROAD].hydraulic.distance.loaded=1;
    audio_hydraulic_frame(device,&f,&up,1,0);
    assert(energy(512)>0);
    audio_mix_select(device,AUDIO_MIX_URL);
    assert(!g->hydraulic_started && !energy(882));
    audio_replay(device,1);
    sfg_destroy(g);g_sfx_game=NULL;
    SDL_CloseAudioDevice(device);SDL_Quit();
    puts("hydraulic host tests passed");
    return 0;
}

/* Offline callback and replay checks with the installed wind graphs. */
#undef NDEBUG
#include <assert.h>
#include "../src/audio.c"
#include "../src/sfx_game.c"

enum { BLOCK=877 };
static float reference[2*BLOCK];

static void compare_mix(WindAudio *other, int boosted, int blocks, int audible) {
    double energy=0;
    for (int j=0;j<blocks;j++) {
        memset(reference,0,sizeof reference);
        wind_audio_render(other,&game_mix->wind,40,2,boosted,WIND_OPEN,reference,BLOCK,2,
                          g_sfx_master/powf(10.f,game_mix->wind.engine_db/20.f));
        audio_game_mix(BLOCK);
        for (int i=0;i<2*BLOCK;i++) {
            assert(fabsf(g_mix[i]-reference[i])<.002f);
            energy+=g_mix[i]*g_mix[i];
        }
    }
    fprintf(stderr,"wind mix %ld, %d blocks at master %.3f, RMS %.6f\n",
            (long)(game_mix-game_profiles),blocks,g_sfx_master,sqrt(energy/(2*BLOCK*blocks)));
    assert((energy>0)==audible);
}

static void zones(SDL_AudioDeviceID device,const char *root) {
    /* The track must still supply zones when engine echo is disabled. */
    audio_echo_track(device,root,"L4RA",NULL,0);
    assert(echo_disabled && echo_place<0);
    char path[1024];
    int n=snprintf(path,sizeof path,"%s/TRACKS/ROUTESL4RA/PathsFreeRoam.bin",root);
    assert(n>0 && (size_t)n<sizeof path);
    FILE *installed=fopen(path,"rb");
    if (installed) { fclose(installed);assert(echo_map.zones>0); }
    echo_map_free(&echo_map);
    const float poly[]={-1,-1,1,-1,1,1,-1,1};
    EchoZone z={.points=4,.ceiling=10,.box={-1,-1,1,1},.xy=poly};
    echo_map.zone=&z;echo_map.zones=1;
    const int places[]={ECHO_TUNNEL,ECHO_TUNNEL_SMALL,ECHO_GARAGE};
    const int zone[]={WIND_TUNNEL,WIND_OVERPASS,WIND_GARAGE};
    for (int i=0;i<3;i++) {
        z.place=(unsigned char)places[i];
        float pos[3]={0};
        audio_wind_frame(device,pos,12,4,0);
        assert(g_sfx_game->wind_on && g_sfx_game->wind_zone==zone[i] && g_sfx_game->wind_view==4);
        audio_echo(0,0,0,.1f);assert(echo_place<0 && echo_level==0);
        pos[2]=11;
        audio_wind_frame(device,pos,15,2,0);
        assert(g_sfx_game->wind_zone==WIND_OPEN && g_sfx_game->wind_mps==15);
    }
    echo_map=(EchoMap){0};
}

int main(void) {
    const char *root=getenv("OPENUG2_DATA");
    if (!root || !*root) { puts("wind host needs installed game data");return 0; }
    assert(SDL_Init(SDL_INIT_AUDIO)==0);
    SDL_AudioSpec want={0},have;
    want.freq=44100;want.format=AUDIO_S16SYS;want.channels=2;want.samples=1024;
    SDL_AudioDeviceID device=SDL_OpenAudioDevice(NULL,0,&want,&have,0);
    assert(device);output_channels=2;
    SfxGame *g=g_sfx_game=sfg_create_builtin(root,44100);
    assert(g && (sfg_groups(g)&SFG_HAS_WIND));
    zones(device,root);
    audio_mix_levels_load(root);
    for (int i=0;i<AUDIO_MIX_COUNT;i++) assert(mix_available[i] && game_profiles[i].wind_reference>0);
    g_sfx_master=.625f;
    g_tire_gain=0;g_engine.master_volume=0;
    float pos[3]={0};
    audio_mix_select(device,AUDIO_MIX_DRAG);
    assert(!g->wind_on && !g->wind.clock_started);
    audio_wind_frame(device,pos,40,2,1);
    WindAudio other=g->wind;
    assert(wind_audio_replay(&other,g->rate));
    compare_mix(&other,1,130,1);
    assert(g->wind.control.camera==0);
    uint64_t phase=g->wind.phase;
    int16_t out[512];
    audio_menu_only(device,1);
    audio_cb(NULL,(Uint8 *)out,sizeof out);
    audio_menu_only(device,0);
    audio_wind_frame(device,NULL,0,0,0);
    audio_game_mix(BLOCK);
    for (int i=0;i<2*BLOCK;i++) assert(g_mix[i]==0);
    assert(g->wind.phase==phase);
    audio_wind_frame(device,pos,40,2,0);
    compare_mix(&other,1,5,1);

    SfxPlayer *live=g->wind.player.bus[0];
    audio_replay(device,1);
    assert(g->present && !g->wind_on && g->wind.player.bus[0] && g->wind.player.bus[0]!=live);
    audio_wind_frame(device,pos,25,4,0);
    for (int j=0;j<80;j++) audio_game_mix(BLOCK);
    assert(g->wind.control.camera==4000 && g->wind.phase);
    audio_replay(device,2);
    assert(!g->wind.clock_started && !g->wind_on && !g->wind.control.started);
    audio_replay(device,0);
    assert(g->wind.player.bus[0]==live && g->wind_on && g->wind_view==2 && g->wind_mps==40);
    compare_mix(&other,1,8,1);
    g_sfx_master=0;compare_mix(&other,1,4,0);
    g_sfx_master=.5f;compare_mix(&other,1,8,1);

    /* A restart can select the same profile. The explicit reset still wins. */
    audio_mix_select(device,AUDIO_MIX_DRAG);
    audio_wind_frame(device,pos,40,2,1);
    assert(!g->wind.clock_started);
    wind_audio_reset(&other);compare_mix(&other,1,100,1);
    audio_mix_select(device,AUDIO_MIX_ROAD);
    assert(!g->wind.clock_started && !g->wind_on);
    audio_wind_frame(device,pos,40,2,0);
    /* With the bumper view even the quieter Road route can open the dry gate. */
    wind_audio_reset(&other);compare_mix(&other,0,90,1);
    wind_audio_replay_end(&other);
    /* Closing during replay must release borrowed pools before owned clips. */
    audio_replay(device,1);
    assert(g->present);
    sfg_destroy(g);g_sfx_game=NULL;
    SDL_CloseAudioDevice(device);SDL_Quit();
    puts("wind host tests passed");return 0;
}

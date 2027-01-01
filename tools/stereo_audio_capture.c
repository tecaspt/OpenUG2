/* Deterministic offline full race fixture: no device or game loop. PCM stays in scratch. */
#ifndef CAP_AUDIO
#define CAP_AUDIO "../src/audio.c"
#endif
#ifndef CAP_SFX
#define CAP_SFX "../src/sfx_game.c"
#endif
#include CAP_AUDIO
#include CAP_SFX
#include "../src/music_player.h"
#include <time.h>
static int song_mix(void *p, int16_t *out, int n, float gain) {
    return music_player_render(p, out, n, gain);
}
#ifndef CAPTURE_BEFORE
static int song_stereo(void *p, int16_t *out, int n, float gain) {
    return music_player_render_stereo(p, out, n, gain);
}
#endif
static void controls(unsigned block) {
    g_engine.target_rpm=4500;g_engine.load=block%60<45?.8f:.1f;g_engine.master_volume=.25f;
    g_turbo_present=1;
    for(int k=0;k<OPS_VOICES;k++)audio_opponent_set(k,.4f+k*.02f,.8f,.08f,1,20000);
    for(int k=0;k<TRS_VOICES;k++)audio_traffic_set(k,k+1,1,.5f,.08f);
    g_road_mps=30;g_road_vol=.08f;g_skid=.03f;g_scrape=.01f;
    contact_scrape_level=sfg_scrape_level(g_sfx_game,12);contact_scrape_gain=1;
    g_nitrous_active=1;g_sfx_gear=2+(block/20)%4;
    if(block%20==0)audio_impact(.25f);
    if(block%40==0)speech_play(g_speech[0],.25f);
}
int main(int argc,char **argv) {
    if(argc!=4 && argc!=5)return 2; /* ordinary data root, output prefix, channels, optional recorded */
    int channels=atoi(argv[3]);if(channels!=1 && channels!=2)return 2;
#ifndef CAPTURE_BEFORE
    output_channels=channels;
    if(argc==5)g_sfx_turbo_bank=turbo_sound_select("GOLF",0);
#else
    if(channels!=1)return 2;
#endif
    const char *names[OPS_VOICES]={"GOLF","SKYLINE","GTO","HUMMER","SUPRA","350Z","MIATA","RX7"};
    if(!audio_engine_select(0,argv[1],"GOLF",0))return 3;
    audio_mix_levels_load(argv[1]);audio_opponents_select(0,argv[1],names,OPS_VOICES);
    for(int k=0;k<OPS_VOICES;k++)if(!opp_voice[k].bands.sample_mode)return 9;
    if(!audio_traffic_open(0,argv[1])->loaded)return 4;
    g_sfx_game=sfg_create_builtin(argv[1],44100);g_sfx_fe=sfx_fe_create(argv[1],44100);
    speech_load_cues(argv[1],g_speech);g_sfx_master=.25f;
    if(!g_sfx_game || !g_speech[0] || !g_sfx_game->nos[0].loaded)return 10;
    MusicPlayer *music=music_player_create(argv[1],44100);if(!music)return 5;
    music_player_play(music,0);
    int16_t flush[2]={0};music_player_render(music,flush,1,1);
    g_music_user=music;g_music_render=song_mix;g_music_gain_game=.08f;
#ifndef CAPTURE_BEFORE
    g_music_render_stereo=song_stereo;
#endif
    char path[1024];snprintf(path,sizeof path,"%s.pcm",argv[2]);FILE *f=fopen(path,"wb");if(!f)return 8;
    int16_t out[2048];double total=0,elapsed=0;
    for(unsigned b=0;b<600;b++) {
        music_player_pump(music);controls(b);struct timespec a,z,wa,wz;
        clock_gettime(CLOCK_THREAD_CPUTIME_ID,&a);clock_gettime(CLOCK_MONOTONIC,&wa);
        audio_cb(NULL,(Uint8 *)out,1024*channels*2);
        clock_gettime(CLOCK_MONOTONIC,&wz);clock_gettime(CLOCK_THREAD_CPUTIME_ID,&z);
        total+=(z.tv_sec-a.tv_sec)*1e6+(z.tv_nsec-a.tv_nsec)*.001;
        elapsed+=(wz.tv_sec-wa.tv_sec)*1e6+(wz.tv_nsec-wa.tv_nsec)*.001;
        if(b<100)fwrite(out,(size_t)1024*channels*2,1,f);
    }
    fclose(f);printf("1024 frames full race: %.3f us CPU/callback, %.3f us elapsed/callback (600 blocks); voices %d traffic %d\n",total/600,elapsed/600,opp_voices,TRS_VOICES);
    music_player_destroy(music);
    return 0;
}

/* Offline callback checks for recorded turbo versus the procedural fallback. */
#include "../src/audio.c"
#include "../src/sfx_game.c"
#include <assert.h>
#include <stdio.h>

int main(int argc,char **argv)
{
    if (argc<2) { puts("turbo callback: installed bank checks skipped (supply data root)");return 0; }
    SfxGame *g=sfg_create_builtin(argv[1],44100);assert(g);
    g_sfx_game=g;g_turbo_present=1;g_sfx_turbo_bank=turbo_sound_select("GOLF",0);
    assert(sfg_turbo_available(g,g_sfx_turbo_bank));
    g_engine.master_volume=1;g_engine.current_rpm=g_engine.target_rpm=6000;
    g_engine.current_load=g_engine.load=1;
    int16_t out[1024];
    audio_cb(NULL,(Uint8 *)out,sizeof out);
    assert(g->turbo_on && g_aux.turbo_phase==0 && g_aux.bov_env==0);
    /* Hold the driving mixer during a frontend visit. Returning with a
     * different bank must retire the old loops and both prior handles. */
    int first=g_sfx_turbo_bank;
    int old[2]={g->turbo_voice[0],g->turbo_voice[1]};
    assert(old[0]!=old[1] && sfx_active(g->mix,old[0]) && sfx_active(g->mix,old[1]));
    g_audio_menu_only=1;
    for(int i=0;i<100;i++)audio_cb(NULL,(Uint8 *)out,sizeof out);
    for(int i=0;i<2;i++)assert(g->turbo_voice[i]==old[i] && sfx_active(g->mix,old[i]));
    g_audio_menu_only=0;audio_cb(NULL,(Uint8 *)out,sizeof out);
    for(int i=0;i<2;i++)assert(g->turbo_voice[i]==old[i] && sfx_active(g->mix,old[i]));
    int second=-1;
    for(int i=0;i<TURBO_COUNT;i++)if(i!=g_sfx_turbo_bank && sfg_turbo_available(g,i)){second=i;break;}
    assert(second>=0);
    g_audio_menu_only=1;g_sfx_turbo_bank=second;
    audio_cb(NULL,(Uint8 *)out,sizeof out);
    g_audio_menu_only=0;audio_cb(NULL,(Uint8 *)out,sizeof out);
    int fresh[2]={g->turbo_voice[0],g->turbo_voice[1]};
    assert(fresh[0]!=fresh[1]);
    for(int i=0;i<2;i++) {
        assert(!sfx_active(g->mix,old[i]));
        assert(fresh[i] && sfx_active(g->mix,fresh[i]));
    }
    for(int i=0;i<2;i++)sfx_stop(g->mix,old[i]);
    for(int i=0;i<2;i++)assert(sfx_active(g->mix,fresh[i]));
    g_audio_menu_only=1;
    for(int i=0;i<100;i++)audio_cb(NULL,(Uint8 *)out,sizeof out);
    for(int i=0;i<2;i++)assert(g->turbo_voice[i]==fresh[i] && sfx_active(g->mix,fresh[i]));
    g_turbo_present=0;g_audio_menu_only=0;
    audio_cb(NULL,(Uint8 *)out,sizeof out);
    for(int i=0;i<2;i++)assert(!g->turbo_voice[i] && !sfx_active(g->mix,fresh[i]));
    g_sfx_turbo_bank=first;g_turbo_present=1;audio_cb(NULL,(Uint8 *)out,sizeof out);
    unsigned seed=g->seed;g_engine.load=.1f;
    audio_cb(NULL,(Uint8 *)out,sizeof out);
    assert(g->seed!=seed && sfx_active(g->mix,g->turbo_release[0]));
    g_engine.load=1;
    g_turbo_present=0;audio_cb(NULL,(Uint8 *)out,sizeof out);
    assert(!g->turbo_on && !g->turbo_voice[0] && !g->turbo_voice[1]);
    g_turbo_present=1;g_sfx_turbo_bank=-1;
    audio_cb(NULL,(Uint8 *)out,sizeof out);
    assert(!g->turbo_on && g_aux.turbo_phase>0);
    g_sfx_game=NULL;sfg_destroy(g);
    puts("turbo callback: recorded ownership, menu return, bank change, unfitted stop, procedural fallback PASS");
    return 0;
}

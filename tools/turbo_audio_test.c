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
    puts("turbo callback: recorded ownership, unfitted stop, procedural fallback PASS");
    return 0;
}

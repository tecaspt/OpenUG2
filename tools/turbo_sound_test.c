/* Offline recorded turbo selection, bank schema, and voice lifecycle checks. */
#include "../src/sfx_game.c"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void selection(void)
{
    assert(turbo_sound_select("no such car",0)==-1);
    assert(turbo_sound_select(NULL,2)==-1);
    assert(turbo_sound_select("golf",0)==TURBO_SML1*3);
    assert(turbo_sound_select("GOLF",3)==TURBO_SML1*3+2);
    assert(turbo_sound_select("HUMMER",2)==TURBO_TRUCK*3+1);
    assert(turbo_sound_select("MUSTANGGT",1)==TURBO_TRUCK*3);
    assert(turbo_sound_select("A3",2)==TURBO_SML2*3+1);
    assert(turbo_sound_select("SUPRA",3)==TURBO_MED*3+2);
    assert(turbo_sound_select("RSX",3)==TURBO_SML2*3+2);
    assert(turbo_sound_select("RSX",2)==TURBO_SML1*3+1);
    const char *offset[]={"ECLIPSE","3000GT","SKYLINE","RX7","IMPREZAWRX"};
    for (unsigned i=0;i<sizeof offset/sizeof *offset;i++) {
        assert(turbo_sound_select(offset[i],-1)==TURBO_MED*3);
        assert(turbo_sound_select(offset[i],1)==TURBO_MED*3+1);
        assert(turbo_sound_select(offset[i],2)==TURBO_MED*3+2);
        assert(turbo_sound_select(offset[i],9)==TURBO_MED*3+2);
    }
}
static void loaded(const char *root)
{
    SfxGame *g=sfg_create_builtin(root,44100);assert(g);
    for (int i=0;i<TURBO_COUNT;i++) {
        assert(sfg_turbo_available(g,i));
        SfgTurbo *v=&g->turbo[i];
        for (int k=0;k<5;k++) assert(v->clip[k].pcm && v->clip[k].frames && v->clip[k].rate);
        assert(v->clip[0].pcm!=v->clip[4].pcm && v->blend_scale>0);
        for (int k=0;k<9;k++) assert(v->curve[k].count>0);
        assert(trs_curve(&v->curve[TC_INPUT_GAIN],32767)>trs_curve(&v->curve[TC_INPUT_GAIN],0));
    }
    assert(!sfg_turbo_available(g,-1) && !sfg_turbo_available(g,TURBO_COUNT));
    int16_t out[1024]={0};
    SfgInput in={0};in.turbo_bank=turbo_sound_select("GOLF",0);in.turbo_rpm=6000;
    in.turbo_gain=1;in.turbo_load=.9f;in.turbo_pressure=.8f;
    sfg_render(g,&in,out,1024);assert(!g->turbo_on && !g->turbo_voice[0]);
    in.turbo_present=1;sfg_render(g,&in,out,1024);
    assert(g->turbo_on && sfx_active(g->mix,g->turbo_voice[0]) && sfx_active(g->mix,g->turbo_voice[1]));
    int audible=0;for (int i=0;i<1024;i++) audible|=out[i];assert(audible);
    unsigned seed=g->seed;in.turbo_load=.1f;in.turbo_pressure=.1f;
    sfg_render(g,&in,out,1024);assert(g->seed!=seed && g->turbo_hiload==0);
    seed=g->seed;sfg_render(g,&in,out,1024);assert(g->seed==seed);
    int release_voice=g->turbo_release[0];assert(sfx_active(g->mix,release_voice));
    int unrelated=sfx_play(g->mix,&g->turbo[in.turbo_bank].clip[0],.1f,1,1);assert(unrelated);
    in.turbo_present=0;sfg_render(g,&in,out,1024);
    assert(!g->turbo_on && !g->turbo_voice[0] && !g->turbo_voice[1]);
    for (int i=0;i<4;i++) assert(!g->turbo_release[i]);
    assert(!sfx_active(g->mix,release_voice) && sfx_active(g->mix,unrelated));
    sfx_stop(g->mix,unrelated);
    in.turbo_present=1;in.turbo_bank=-1;sfg_render(g,&in,out,1024);assert(!g->turbo_on);
    in.turbo_bank=0;g->turbo[0].loaded=0;
    sfg_render(g,&in,out,1024);assert(!g->turbo_on && !sfg_turbo_available(g,0));
    g->turbo[0].loaded=1;
    sfg_destroy(g);
}
int main(int argc,char **argv)
{
    selection();
    if (argc>1) loaded(argv[1]);
    else puts("turbo sound: installed bank checks skipped (supply data root)");
    puts("turbo sound: selection, bank curves, voices, release, and fallback PASS");
    return 0;
}

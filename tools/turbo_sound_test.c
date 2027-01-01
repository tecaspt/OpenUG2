/* Offline recorded turbo selection, bank schema, and voice lifecycle checks. */
#include "../src/sfx_game.c"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void map_word(unsigned char *p,unsigned v) {
    for(int i=0;i<4;i++)p[i]=(unsigned char)(v>>(8*i));
}
static void player_mix_fixture(void) {
    unsigned char d[0x110]={0};float gain;
    map_word(d+0x14,0x40);map_word(d+0x40,1);
    map_word(d+0x40+16,0x40);map_word(d+0x40+20,0x80);
    /* Engine -2 dB, output 3 -5 dB, output 4 -4 dB. */
    map_word(d+0x80,3);
    map_word(d+0x90,0xc0000000);map_word(d+0x94,200u<<16);
    map_word(d+0x9c,0xc0000003);map_word(d+0xa0,500u<<16);
    map_word(d+0xa8,0xc0000004);map_word(d+0xac,400u<<16);
    /* Output 3: IDs 2, 0, 1 in physical order; signed hundredths of dB. */
    map_word(d+0xc0,0xe0010303);
    map_word(d+0xc4,0xe0020000u|(unsigned short)-600);
    map_word(d+0xc8,0xe0000000u|(unsigned short)-100);
    map_word(d+0xcc,0xe0010000u|(unsigned short)-300);
    map_word(d+0xd0,0xe0010401);map_word(d+0xd4,0xe0000000u|(unsigned short)-400);
    assert(player_mix_gain(d,sizeof d,3,2,&gain) && fabsf(gain-powf(10,-9.f/20))<1e-5f);
    assert(player_mix_gain(d,sizeof d,3,0,&gain) && fabsf(gain-powf(10,-4.f/20))<1e-5f);
    assert(player_mix_gain(d,sizeof d,3,1,&gain) && fabsf(gain-powf(10,-6.f/20))<1e-5f);
    assert(player_mix_gain(d,sizeof d,4,0,&gain) && fabsf(gain-powf(10,-6.f/20))<1e-5f);
    SfxGame *g=calloc(1,sizeof *g);assert(g);
    assert(player_mix_apply(g,d,sizeof d));
    assert(fabsf(g->turbo_bus[0]-powf(10,-4.f/20))<1e-5f);
    assert(fabsf(g->turbo_bus[1]-powf(10,-6.f/20))<1e-5f);
    assert(fabsf(g->turbo_bus[2]-powf(10,-9.f/20))<1e-5f);
    assert(fabsf(g->nos_bus-powf(10,-6.f/20))<1e-5f);
    /* A missing route must leave the other route usable. */
    map_word(d+0x18,0xd0);
    assert(!player_mix_gain(d,sizeof d,4,0,&gain));
    assert(player_mix_gain(d,sizeof d,3,0,&gain));
    map_word(d+0x18,0);
    assert(!player_mix_gain(d,sizeof d,3,7,&gain));
    assert(!player_mix_gain(d,sizeof d,9,0,&gain));
    assert(!player_mix_gain(d,sizeof d,3,0,NULL));
    assert(!player_mix_gain(NULL,sizeof d,3,0,&gain));
    assert(!player_mix_gain(d,0xcb,3,1,&gain));
    map_word(d+0xcc,0xe0000000u|(unsigned short)-300);
    assert(!player_mix_gain(d,sizeof d,3,0,&gain)); /* duplicate ID */
    for(int k=0;k<3;k++)g->turbo_bus[k]=1;
    g->nos_bus=0;assert(player_mix_apply(g,d,sizeof d));
    assert(g->nos_bus>0 && g->nos_bus<1);
    for(int k=0;k<3;k++)assert(g->turbo_bus[k]==1);
    free(g);
    map_word(d+0xcc,0xa0010000u|(unsigned short)-300);
    assert(!player_mix_gain(d,sizeof d,3,1,&gain)); /* invalid slot tag */
}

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
/* Each run retires every tracked voice before selecting a single bus. */
static void routing_case(SfxGame *g,int bank,float pressure,int bus,int *steady,int *lift) {
    SfgInput in={0};turbo_update(g,&in,735);
    for(int k=0;k<2;k++)assert(!g->turbo_voice[k]);
    for(int k=0;k<4;k++)assert(!g->turbo_release[k]);
    for(int k=0;k<3;k++)g->turbo_bus[k]=k==bus?1:0;
    g->seed=0x12345678u;
    in.turbo_present=1;in.turbo_bank=bank;in.turbo_rpm=7000;
    in.turbo_gain=1;in.turbo_load=1;in.turbo_pressure=pressure;
    *steady=*lift=0;
    for(int block=0;block<60;block++) {
        int16_t out[735]={0};turbo_update(g,&in,735);sfx_mix_s16(g->mix,out,735);
        for(int i=0;i<735;i++)*steady|=out[i]!=0;
    }
    in.turbo_load=0;in.turbo_pressure=0;turbo_update(g,&in,735);
    for(int k=0;k<2;k++){sfx_stop(g->mix,g->turbo_voice[k]);g->turbo_voice[k]=0;}
    for(int block=0;block<60;block++) {
        int16_t out[735]={0};sfx_mix_s16(g->mix,out,735);
        for(int i=0;i<735;i++)*lift|=out[i]!=0;
    }
}
static void routing_test(const char *root) {
    SfxGame *g=sfg_create_builtin(root,44100);assert(g);
    int bank=turbo_sound_select("GOLF",0),steady,lift;
    assert(sfg_turbo_available(g,bank));
    for(int bus=0;bus<3;bus++) {
        routing_case(g,bank,0,bus,&steady,&lift);assert(!steady && !lift);
        routing_case(g,bank,.45f,bus,&steady,&lift);
        assert(steady==(bus==0) && lift==(bus==1));
        routing_case(g,bank,1.f,bus,&steady,&lift);
        assert(steady==(bus==0) && lift==(bus==2));
    }
    sfg_destroy(g);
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
    player_mix_fixture();
    selection();
    if (argc>1) { loaded(argv[1]); routing_test(argv[1]); }
    else puts("turbo sound: installed bank checks skipped (supply data root)");
    puts("turbo sound: selection, mix slots, pressure, voices, release and fallback PASS");
    return 0;
}

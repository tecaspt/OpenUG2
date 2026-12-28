/* Offline checks of selection, asset loading, and overlapping shifts. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/sfx_game.c"

static void check(const char *car, int a, int b, int c, int d)
{
    int expected[4] = {a,b,c,d};
    for (int level=0;level<4;level++) assert(shift_sound_select(car,level)==expected[level]);
    assert(shift_sound_select(car,-10)==a);
    assert(shift_sound_select(car,99)==d);
}

static void overlap(void)
{
    int16_t one[64],two[64],out[16];
    for (int i=0;i<64;i++) { one[i]=10000; two[i]=20000; }
    SfxGame g={0}; g.mix=sfx_player_create(44100); assert(g.mix);
    g.have_shift=1;
    g.shift[0]=(SfgShift){.up={one,64,44100},.down={one,64,44100},.loaded=1};
    g.shift[SHIFT_STAGES]=(SfgShift){.up={two,64,44100},.down={two,64,44100},.loaded=1};
    SfgInput in={.master=1,.gear=1};
    memset(out,0,sizeof out);sfg_render(&g,&in,out,16);assert(!sfg_voices(&g));
    in.gear=2;memset(out,0,sizeof out);sfg_render(&g,&in,out,16);
    int first=out[15];assert(first>0);
    in.shift_bank=SHIFT_STAGES;in.gear=3;memset(out,0,sizeof out);sfg_render(&g,&in,out,16);
    assert(out[15]>=3*first-2 && out[15]<=3*first+2);
    sfx_player_destroy(g.mix);
}

int main(int argc,char **argv)
{
    const int s=SHIFT_SML*SHIFT_STAGES, m=SHIFT_MED*SHIFT_STAGES;
    const int l=SHIFT_LRG*SHIFT_STAGES, t=SHIFT_TK*SHIFT_STAGES;
    const char *small[]={"PEUGOT","PEUGOT106","MIATA","FOCUS","CORSA","COROLLA","240SX","CIVIC",
        "SENTRA","CELICA","GOLF","A3","RSX","LANCEREVO8"};
    const char *medium[]={"TIBURON","IS300","ECLIPSE","G35","3000GT"};
    const char *trucks[]={"HUMMER","NAVIGATOR","ESCALADE"};
    for(unsigned i=0;i<sizeof small/sizeof *small;i++)check(small[i],s,s+1,s+2,s+3);
    for(unsigned i=0;i<sizeof medium/sizeof *medium;i++)check(medium[i],m,m+1,m+2,m+3);
    for(unsigned i=0;i<sizeof trucks/sizeof *trucks;i++)check(trucks[i],t,t+1,t+2,t+3);
    check("GTO",l,l+1,l+2,l+3);check("MUSTANGGT",l,l+1,l+2,l+3);
    check("350z",m+1,m+1,m+2,m+3);check("TT",m+1,m+1,m+2,m+3);
    check("SKYLINE",m+1,m+2,m+2,m+3);check("SUPRA",m+1,m+2,m+3,l+3);
    check("RX7",s+1,s+1,s+2,s+3);check("RX8",s+1,s+1,s+2,s+3);
    check("IMPREZAWRX",s+1,s+2,s+3,s+3);
    assert(shift_sound_select(NULL,2)==0 && shift_sound_select("no-car",2)==0);
    assert(shift_sound_select("GOL",1)==0 && shift_sound_select("GOLF ",1)==0);
    overlap();
    if(argc>1) {
        SfxGame *g=sfg_create_builtin(argv[1],44100);assert(g);
        for(int i=0;i<SHIFT_COUNT;i++) assert(g->shift[i].loaded && g->shift[i].up.frames && g->shift[i].down.frames);
        sfg_destroy(g);
    }
    puts("shift_sound_test: PASS");return 0;
}

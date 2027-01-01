/* Installed turbo-bank playback and independent rival mixer lifecycle. */
#undef NDEBUG
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/sfx_game.c"
#define N 512
static unsigned long long energy(const int16_t *p) {
    unsigned long long sum=0; for (int i=0;i<N;i++) sum+=(unsigned)(p[i]<0?-(int)p[i]:p[i]); return sum;
}
static void block(SfxGame *g,int k,unsigned long long *pan,unsigned long long *center) {
    int16_t a[N]={0},b[N]={0}; sfg_rival_render(g,k,a,b,N); *pan+=energy(a); *center+=energy(b);
}
static SfgRivalInput input(int bank) {
    SfgRivalInput x={.enabled=1,.bank=bank,.rpm=7000,.torque=100,.demand=100,.dt=1.f/60,.gain={1,1,1}}; return x;
}
static void full(SfxGame *g,int k,SfgRivalInput *x) {
    x->torque=100; x->demand=100;
    for (int i=0;i<45;i++) sfg_rival_update(g,k,x);
}
static void finish(SfxGame *g,int k,SfgRivalInput *x) {
    unsigned long long pan=0,center=0;
    x->torque=0; x->demand=0;
    for (int i=0;i<500 && g->rival_turbo[k].turbo.state==2;i++) {
        block(g,k,&pan,&center); sfg_rival_update(g,k,x);
    }
    assert(g->rival_turbo[k].turbo.state!=2);
}
static void banks(SfxGame *g) {
    RivalSustain seconds={0};
    assert((int)(6499*rival_turbo_sustain(&seconds,1,.75f))==6498);
    assert((int)(6499*rival_turbo_sustain(&seconds,1,.5f))==6498);
    assert((int)(6499*rival_turbo_sustain(&seconds,1,.25f))<6498);
    assert((int)(6499*rival_turbo_sustain(&seconds,1,1.5f))==3813);
    assert((int)(6499*rival_turbo_sustain(&seconds,1,.1f))==3813);
    assert(rival_turbo_sustain(&seconds,.9875f,.1f)==1 && seconds.elapsed==0 && !seconds.ramp);
    for (int bank=0; bank<=TURBO_MED*TURBO_STAGES; bank+=TURBO_STAGES) {
        assert(sfg_turbo_available(g,bank)); SfgRivalInput x=input(bank); sfg_rivals_reset(g);
        full(g,0,&x); unsigned long long pan=0,center=0;
        for (int i=0;i<24;i++) block(g,0,&pan,&center);
        assert(pan>0 && center==0);
        x.torque=0; x.demand=0; sfg_rival_update(g,0,&x);
        assert(g->rival_turbo[0].turbo.state==2 && g->rival_turbo[0].release_index>=2);
        pan=center=0; for (int i=0;i<20;i++) block(g,0,&pan,&center);
        assert(center>0); finish(g,0,&x);
    }
}
static void guards(SfxGame *g) {
    SfgRivalInput x=input(0); full(g,0,&x); x.torque=0; x.demand=0; sfg_rival_update(g,0,&x);
    assert(g->rival_turbo[0].release);
    x.enabled=0; sfg_rival_update(g,0,&x);
    assert(!g->rival_turbo[0].enabled && !g->rival_turbo[0].release);
    x=input(0); full(g,0,&x); x.torque=NAN; sfg_rival_update(g,0,&x);
    assert(!g->rival_turbo[0].enabled);
    x=input(0); full(g,0,&x); sfg_rival_update(g,0,NULL); assert(!g->rival_turbo[0].enabled);
    x=input(0); full(g,0,&x); x.bank=TURBO_SML2*TURBO_STAGES; sfg_rival_update(g,0,&x);
    assert(g->rival_turbo[0].bank==TURBO_SML2*TURBO_STAGES && g->rival_turbo[0].turbo.spool<=1);
    x.bank=TURBO_TRUCK*TURBO_STAGES; sfg_rival_update(g,0,&x);
    assert(!g->rival_turbo[0].enabled);
    x=input(0); x.gain[0]=x.gain[1]=x.gain[2]=0; full(g,0,&x);
    x.torque=0; x.demand=0; sfg_rival_update(g,0,&x);
    assert(!g->rival_turbo[0].release);
    x.gain[1]=x.gain[2]=1; sfg_rival_update(g,0,&x);
    assert(!g->rival_turbo[0].release);
}
static void releases(SfxGame *g) {
    sfg_rivals_reset(g); SfgRivalInput x=input(0);
    sfg_rival_update(g,0,&x); x.torque=0; x.demand=0; sfg_rival_update(g,0,&x);
    assert(g->rival_turbo[0].turbo.state==2 && g->rival_turbo[0].release_index==1);
    finish(g,0,&x);
    unsigned choices=0;
    for (int i=0;i<16;i++) {
        full(g,0,&x); x.torque=0; x.demand=0; sfg_rival_update(g,0,&x);
        assert(g->rival_turbo[0].release_index==2 || g->rival_turbo[0].release_index==3);
        choices |= 1u << g->rival_turbo[0].release_index; finish(g,0,&x);
    }
    assert(choices == ((1u<<2)|(1u<<3)));
}
static void independent(SfxGame *g) {
    sfg_rivals_reset(g); SfgRivalInput x=input(0);
    int player=sfx_play(g->mix,&g->turbo[0].clip[0],.5f,1,1); assert(player);
    uint32_t seed=g->seed;
    for (int i=0;i<SFG_RIVALS;i++) full(g,i,&x);
    for (int i=0;i<SFG_RIVALS;i++) {
        assert(g->rival_turbo[i].voice[0] && g->rival_turbo[i].voice[1]);
        unsigned long long pan=0,center=0; for (int j=0;j<20;j++) block(g,i,&pan,&center);
        assert(pan>0 && center==0);
    }
    x.torque=0; x.demand=0;
    for (int i=0;i<SFG_RIVALS;i++) sfg_rival_update(g,i,&x);
    assert(sfx_active(g->mix,player) && g->seed==seed);
    sfg_rivals_reset(g); assert(sfx_active(g->mix,player)); sfx_stop(g->mix,player);
}
static void replay(SfxGame *g) {
    SfgRivalInput x=input(0); full(g,0,&x);
    SfxPlayer *pan=g->rival_turbo[0].pan, *center=g->rival_turbo[0].center;
    assert(sfg_replay(g,1)); assert(g->rival_turbo[0].pan!=pan && g->rival_turbo[0].center!=center);
    full(g,0,&x); assert(sfg_replay(g,2)); assert(!g->rival_turbo[0].enabled);
    assert(sfg_replay(g,0)); assert(g->rival_turbo[0].pan==pan && g->rival_turbo[0].center==center && g->rival_turbo[0].enabled);
    assert(sfg_replay(g,1)); full(g,0,&x);
}
static void rival_tyres(SfxGame *g) {
    SfgRivalTyreInput t={.spin=1,.limit=1,.side=1,.speed=30,.gain={1,1,1}};
    int tested=0;
    for (int bank=0;bank<TYS_BANKS;bank++) {
        if (!g->tyre_bank[bank].loaded) continue;
        tested++; sfg_rivals_reset(g); t.bank=bank;
        t.gain[0]=t.gain[1]=t.gain[2]=1;
        sfg_rival_tyre_update(g,0,&t);
        assert(g->rival_tyre[0].enabled && !g->rival_turbo[0].enabled);
        unsigned long long pan=0,center=0;
        for (int i=0;i<120;i++) block(g,0,&pan,&center);
        assert(pan>0 && center==0);
        t.gain[0]=t.gain[1]=t.gain[2]=0;
        sfg_rival_tyre_update(g,0,&t);
        pan=center=0; for (int i=0;i<20;i++) block(g,0,&pan,&center);
        pan=center=0; for (int i=0;i<10;i++) block(g,0,&pan,&center);
        assert(pan==0 && center==0);
    }
    assert(tested>0); sfg_rivals_reset(g);
    t.bank=TYS_ROAD; assert(g->tyre_bank[t.bank].loaded);
    t.gain[0]=t.gain[1]=t.gain[2]=1;
    sfg_rival_tyre_update(g,0,&t); unsigned long long pan=0,center=0;
    for (int i=0;i<100;i++) block(g,0,&pan,&center);
    SfgRivalInput x=input(0); full(g,0,&x);
    sfg_rival_update(g,0,NULL);
    assert(!g->rival_turbo[0].enabled && g->rival_tyre[0].enabled);
    pan=center=0; for (int i=0;i<10;i++) block(g,0,&pan,&center); assert(pan>0 && center==0);
    full(g,0,&x); sfg_rival_tyre_update(g,0,NULL);
    assert(g->rival_turbo[0].enabled && !g->rival_tyre[0].enabled);
    sfg_rival_tyre_update(g,0,&t);
    SfxPlayer *saved=g->rival_turbo[0].pan;
    assert(sfg_replay(g,1)); assert(!g->rival_tyre[0].enabled);
    sfg_rival_tyre_update(g,0,&t); assert(g->rival_tyre[0].enabled);
    assert(sfg_replay(g,2)); assert(!g->rival_tyre[0].enabled);
    assert(sfg_replay(g,0)); assert(g->rival_turbo[0].pan==saved && g->rival_tyre[0].enabled && g->rival_turbo[0].enabled);
    t.bank=-1; sfg_rival_tyre_update(g,0,&t); assert(!g->rival_tyre[0].enabled && g->rival_turbo[0].enabled);
    t.bank=TYS_BANKS; sfg_rival_tyre_update(g,0,&t); assert(!g->rival_tyre[0].enabled);
    t.bank=TYS_ROAD; t.limit=NAN; sfg_rival_tyre_update(g,0,&t); assert(!g->rival_tyre[0].enabled);
    sfg_rivals_reset(g); assert(!g->rival_turbo[0].enabled && !g->rival_tyre[0].enabled);
}
int main(int argc,char **argv) {
    assert(argc>1); SfxGame *g=sfg_create_builtin(argv[1],44100); assert(g);
    banks(g); guards(g); releases(g); independent(g); rival_tyres(g); replay(g);
    sfg_destroy(g); puts("rival playback tests passed"); return 0;
}

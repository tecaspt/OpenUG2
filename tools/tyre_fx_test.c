/* Socket-free wheel gates and asset-driven emission. Synthetic fixtures contain no recovered tables. */
#include "nfsu2.h"
#include "tyre_fx.h"
#include <assert.h>

static void conditions(void) {
    TyreFxState state = {0};
    TyreFxWheel w = { .contact = 1, .surface = 1, .slip = 22.5f };          /* half way on a road */
    assert(tyre_fx_condition(&state,0,&w,.1f)==0);
    assert(fabsf(tyre_fx_condition(&state,0,&w,.1f)-.125f)<1e-6f);
    assert(fabsf(tyre_fx_condition(&state,0,&w,.6f)-.25f)<1e-6f);
    assert(fabsf(tyre_fx_condition(&state,0,&w,1.3f)-.375f)<1e-6f);
    assert(fabsf(tyre_fx_condition(&state,0,&w,2)-.5f)<1e-6f);
    w.surface=15; assert(tyre_fx_condition(&state,0,&w,.1f)==1);             /* grass: full at 20 */
    w.gripping=1; assert(!tyre_fx_condition(&state,0,&w,1) && state.age[0]==0);
    w.gripping=0; w.contact=0; assert(!tyre_fx_condition(&state,0,&w,1) && state.age[0]==0);
    w.contact=1; w.slip=5; assert(!tyre_fx_condition(&state,0,&w,1));
    w.slip=0; w.lateral=12.5f; assert(fabsf(tyre_fx_condition(&state,0,&w,4)-.5f)<1e-6f);
    w.slip=NAN; assert(!tyre_fx_condition(&state,0,&w,1));
}
static void drive_adapter(void) {
    static Stage1Drive drive;
    TyreFxWheel out[4];
    drive.prepared=drive.contact_ready=1;
    for(int i=0;i<4;i++) {
        drive.contacts.wheel[i].contact=drive.drivetrain.env.wheel[i].contact=1;
        drive.contacts.wheel[i].surface=i+1;
        drive.contacts.wheel[i].point[0]=i*7;
        drive.drivetrain.wheel[i].slip_speed=i*3;
        drive.drivetrain.env.wheel[i].vy=i*2;
        drive.drivetrain.wheel[i].gripping=i&1;
    }
    tyre_fx_drive(&drive,out);
    for(int i=0;i<4;i++) {
        assert(out[i].contact && out[i].gripping==(i&1));
        assert(out[i].surface==i+1 && out[i].point[0]==i*7);
        assert(out[i].slip==i*3 && out[i].lateral==i*2);
    }
    drive.contacts.wheel[0].contact=0; drive.drivetrain.env.wheel[1].contact=0;
    tyre_fx_drive(&drive,out);
    assert(!out[0].contact && !out[1].contact && out[2].contact && out[3].contact);
    drive.prepared=0; tyre_fx_drive(&drive,out);
    for(int i=0;i<4;i++)assert(!out[i].contact);
}
static void emission(void) {
    static TyreFxCar car[2], saved, batched;
    static NosPurge effect[TYRE_FX_SURFACES];
    NosPurge *g=&effect[1];
    g->plain=1; g->nemitter=1; g->part.nozzle[0][0]=1;
    NosPurgeEmitter *e=&g->emitter[0];
    e->def=(ShopFxDef){ .cols=1, .rows=1, .rate=2, .life=3, .reach=100 };
    e->axis[0][0]=e->axis[1][1]=e->axis[2][2]=1;
    TyreFxWheel w[4]={{0}};
    float v[3]={0};
    for(int i=0;i<4;i++) {
        w[i].surface=1; w[i].contact=1; w[i].slip=40; car[0].state.age[i]=car[1].state.age[i]=4;
        w[i].point[0]=10*i; w[i].point[1]=i;
    }
    w[1].gripping=1; w[3].contact=0;
    tyre_fx_update(&car[0],effect,w,v,0,1,.1f);
    assert(car[0].state.mask==5 && car[0].fx[1].n==6); /* three at each of wheels 0 and 2 */
    for(int i=0;i<6;i++) {
        assert(car[0].fx[1].live[i].p.p[0]==(i<3?0:20));
        assert(car[0].fx[1].live[i].p.p[1]==(i<3?0:2));
        assert(fabsf(car[0].fx[1].live[i].p.left-2.9f)<1e-6f);
    }
    memcpy(&saved,&car[0],sizeof saved);
    tyre_fx_update(&car[0],effect,w,v,0,0,.1f);
    assert(!memcmp(&saved,&car[0],sizeof saved)); /* paused or extra views: no simulation tick */
    tyre_fx_update(&car[1],effect,w,v,0,1,.1f);
    assert(!memcmp(&saved,&car[0],sizeof saved)); /* independent car pools */
    memcpy(&batched,&saved,sizeof saved);
    tyre_fx_update(&batched,effect,w,v,0,3,.1f);
    for(int i=0;i<3;i++)tyre_fx_update(&car[0],effect,w,v,0,1,.1f);
    assert(!memcmp(&batched,&car[0],sizeof batched)); /* batched frames advance exactly the owed ticks */
    /* Unrelated emitters between player ticks must not change any player bytes. */
    static TyreFxCar player_alone, player_mixed, others[6];
    for(int tick=0;tick<30;tick++) {
        tyre_fx_update(&player_alone,effect,w,v,0,1,.1f);
        tyre_fx_update(&player_mixed,effect,w,v,0,1,.1f);
        for(int i=0;i<6;i++)tyre_fx_update(&others[i],effect,w,v,0,1,.1f);
    }
    assert(!memcmp(&player_alone,&player_mixed,sizeof player_alone));
    for(int i=0;i<4;i++)w[i].gripping=1;
    int n=car[0].fx[1].n;
    float left=car[0].fx[1].live[0].p.left;
    tyre_fx_update(&car[0],effect,w,v,0,1,.1f);
    assert(!car[0].state.mask && car[0].fx[1].n==n);
    assert(fabsf(car[0].fx[1].live[0].p.left-(left-.1f))<1e-6f);
    for(int i=0;i<4;i++){w[i].gripping=0;w[i].contact=0;}
    tyre_fx_update(&car[0],effect,w,v,0,1,.1f);
    assert(!car[0].state.mask && car[0].fx[1].n==n);
}
static void assets(const char *root) {
    if(!root || !*root)return;
    char path[1024]; long n=0;
    snprintf(path,sizeof path,"%s/GLOBAL/GLOBALB.BUN",root);
    unsigned char *data=n2_read_file(path,&n); assert(data);
    NosPurge road; assert(nos_purge_read_effect(&road,data,n,"XETT_ROAD_SK")==1);
    static NosPurgeFx fx;
    TyreFxWheel wheel={.contact=1,.point={10,20,30}};
    const float v[3]={0};
    tyre_fx_emit(&fx,&road,&wheel,v,0,.5f);
    assert(fx.n==1 && fx.live[0].emitter==0);
    assert(!strcmp(road.emitter[0].texture,"SFX_SMOKE_A_CS"));
    assert(fx.live[0].p.left>0 && isfinite(fx.live[0].p.p[0]));
    free(data);
}
int main(int argc,char **argv) {
    conditions(); drive_adapter(); emission(); assets(argc>1?argv[1]:NULL);
    puts("tyre-fx-test: conditions, per-wheel emission, independent clocks and assets ok");
    return 0;
}

/* Headless simulated-car tyre smoke tests; fixture values are synthetic. */
#include "nfsu2.h"
#include "tyre_fx_ai.h"
#include <assert.h>
#include <time.h>

static TyreAiPool pool, snapshot, empty;
static NosPurge effects[TYRE_FX_SURFACES];
static TyreFxWheel wheel[4];
static const float velocity[3]={0, 20, 0};

static void reset_wheels(void) {
    memset(wheel,0,sizeof wheel);
    for(int i=0;i<4;i++) { wheel[i].contact=1; wheel[i].surface=1; wheel[i].point[0]=(float)i; }
}
static void fixture(const char *root) {
    if(root && *root) {
        char path[1024]; long n=0;
        snprintf(path,sizeof path,"%s/GLOBAL/GLOBALB.BUN",root);
        unsigned char *data=n2_read_file(path,&n); assert(data);
        assert(nos_purge_read_effect(&effects[1],data,n,"XETT_ROAD_SK")>0);
        free(data);
    } else {
        NosPurge *g=&effects[1]; g->plain=1; g->nemitter=1; g->part.nozzle[0][0]=1;
        g->emitter[0].def=(ShopFxDef){.cols=1,.rows=1,.rate=2,.life=3,.reach=100};
        g->emitter[0].axis[0][0]=g->emitter[0].axis[1][1]=g->emitter[0].axis[2][2]=1;
    }
}
static void checks(void) {
    const float eye[3]={0,0,0}, far[3]={400,0,0}, second[3]={400,0,0};
    assert(tyre_ai_near(eye,eye,NULL));
    assert(!tyre_ai_near(far,eye,NULL));
    assert(tyre_ai_near(far,eye,second));
    reset_wheels();
    int id=tyre_ai_slot(&pool,0,1); assert(id>=0);
    TyreFxCar *car=&pool.slot[id].car;
    tyre_ai_motion(wheel,20,0,0);
    for(int i=0;i<40;i++)tyre_fx_update(car,effects,wheel,velocity,0,1,1.0f/60);
    assert(!car->state.mask && !car->fx[1].n);
    tyre_ai_motion(wheel,0,20,0);
    for(int i=0;i<40;i++)tyre_fx_update(car,effects,wheel,velocity,0,1,1.0f/60);
    assert(car->state.mask==15 && car->fx[1].n>0);
    memcpy(&snapshot,&pool,sizeof pool);
    tyre_fx_update(car,effects,wheel,velocity,0,0,1.0f/60);
    assert(!memcmp(&snapshot,&pool,sizeof pool));
    assert(tyre_ai_slot(&pool,0,2)==id);
    assert(!pool.slot[id].car.fx[1].n && !pool.slot[id].car.state.mask);
    for(int i=1;i<TYRE_AI_SLOTS;i++)assert(tyre_ai_slot(&pool,i,1)>=0);
    assert(tyre_ai_slot(&pool,TYRE_AI_SLOTS,1)<0);
    tyre_ai_release(&pool,id);
    assert(tyre_ai_slot(&pool,TYRE_AI_SLOTS,1)==id);
    tyre_ai_reset(&pool);
    assert(!memcmp(&pool,&empty,sizeof pool));
    id=tyre_ai_slot(&pool,0,1); car=&pool.slot[id].car;
    reset_wheels();
    tyre_ai_motion(wheel,0,20,1.57079632679f);
    for(int i=0;i<40;i++)tyre_fx_update(car,effects,wheel,velocity,0,1,1.0f/60);
    assert(!car->state.mask && !car->fx[1].n); /* forward at a rotated heading */
    tyre_ai_motion(wheel,20,0,1.57079632679f);
    for(int i=0;i<4;i++)wheel[i].contact=0;
    for(int i=0;i<40;i++)tyre_fx_update(car,effects,wheel,velocity,0,1,1.0f/60);
    assert(!car->state.mask && !car->fx[1].n); /* airborne */
    for(int i=0;i<4;i++){wheel[i].contact=1;wheel[i].surface=0;}
    for(int i=0;i<40;i++)tyre_fx_update(car,effects,wheel,velocity,0,1,1.0f/60);
    assert(!car->state.mask && !car->fx[0].n); /* no skid resource */
    reset_wheels(); tyre_ai_motion(wheel,20,0,1.57079632679f);
    for(int i=0;i<40;i++)tyre_fx_update(car,effects,wheel,velocity,0,1,1.0f/60);
    assert(car->state.mask==15 && car->fx[1].n>0); /* lateral at rotated heading */
    tyre_ai_reset(&pool);
}
static double seconds(clockid_t clock) {
    struct timespec t; assert(!clock_gettime(clock,&t));
    return (double)t.tv_sec+(double)t.tv_nsec*1e-9;
}
static void benchmark(void) {
    enum { TICKS=2000 };
    reset_wheels();
    for(int i=0;i<TYRE_AI_SLOTS;i++)assert(tyre_ai_slot(&pool,i,1)>=0);
    double start=seconds(CLOCK_MONOTONIC), cpu_start=seconds(CLOCK_PROCESS_CPUTIME_ID);
    for(int t=0;t<TICKS;t++)for(int i=0;i<TYRE_AI_SLOTS;i++) {
        tyre_ai_motion(wheel,velocity[0],velocity[1],0);
        tyre_fx_update(&pool.slot[i].car,effects,wheel,velocity,0,1,1.0f/60);
    }
    double cpu_elapsed=seconds(CLOCK_PROCESS_CPUTIME_ID)-cpu_start;
    double elapsed=seconds(CLOCK_MONOTONIC)-start;
    for(int i=0;i<TYRE_AI_SLOTS;i++) {
        assert(pool.slot[i].car.fx[1].n>0);
        for(int s=0;s<TYRE_FX_SURFACES;s++)
            assert(pool.slot[i].car.fx[s].n<=NOS_PURGE_LIVE);
    }
    printf("six sliding cars: %.3f CPU us/tick, %.3f wall us/tick (motion, emission and aging; excludes ground queries, scheduling and draw)\n",
           cpu_elapsed*1e6/TICKS,elapsed*1e6/TICKS);
}
int main(int argc,char **argv) {
    fixture(argc>1?argv[1]:NULL); checks(); benchmark();
    puts("tyre-fx-ai-test: motion, cull, slot lifetime, bounds and freeze ok");
    return 0;
}

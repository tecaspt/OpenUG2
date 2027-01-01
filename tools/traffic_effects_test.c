#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "traffic_effects.h"

static HornMix mix(void) {
    HornMix m={0};
    m.distance=(OpsMix){.loaded=1,.near_m={1,1,2,1},.far_m={80,80,30,80},.curve={2,2,4,2}};
    m.base_db=-14.25f;m.voice_db=-2.5f;m.master=-10000;
    m.wind=(WindZone){-120,17,17,8,8}; return m;
}

static TrafficLocal listener(float speed) { return (TrafficLocal){.pos={0,0,0},.forward={-1,0,0},.speed=speed}; }

static TrafficEmitter emitter(float x,float y,float z,float vx,unsigned gen,int present,int enabled) {
    return (TrafficEmitter){{{x,y,z},{vx,0}},gen,present,enabled};
}

static TrafficSoundFrame frame(const TrafficEmitter *cars,int n,float speed) {
    TrafficSoundFrame f={0};f.car=cars;f.count=n;f.locals=1;f.local[0]=listener(speed);
    f.eye[0]=f.eye[1]=0;f.look[0]=1;f.master=f.effects=1;f.population=1;return f;
}

static int slot_for(const TrafficEffects *s,int car) {
    for (int i=0;i<TRS_VOICES;i++) if (s->voice[i]==car)return i;
    return -1;
}

static void listener_speed(void) {
    float pos[]={5,4,3},v[]={16,7,0},axis[]={.8f,0,.6f};
    TrafficLocal p=traffic_listener(pos,v,axis);
    assert(p.speed<15 && p.pos[1]==4 && p.forward[2]==.6f);
    assert(p.velocity[0]==16 && p.velocity[1]==7 && p.velocity[2]==0);
    assert(fabsf(traffic_magnitude(&p)-hypotf(16,7))<1e-5f);
    v[2]=6;
    p=traffic_listener(pos,v,axis);
    assert(p.speed>15 && fabsf(p.speed-16.4f)<1e-5f);
    assert(p.velocity[2]==6 && fabsf(traffic_magnitude(&p)-sqrtf(16*16+7*7+6*6))<1e-5f);
    v[0]=-16;
    assert(traffic_listener(pos,v,axis).speed<0);
}

static void activation_and_geometry(void) {
    HornMix m=mix();TrafficEffects s={0};TrafficEmitter c=emitter(-10,0,0,1,1,1,0);
    TrafficSoundFrame f=frame(&c,1,20);
    s.time=5.1;traffic_effects_tick(&s,&f,&m,NULL,.01f);int v=slot_for(&s,0);
    assert(v>=0 && !s.horn[v].patch); /* Present and in range, but disabled. */
    c.enabled=1;traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.horn[v].patch>=5 && s.request[v].patch==s.horn[v].patch);
    assert(s.request[v].level>0 && s.request[v].started==s.horn[v].started);
    assert(s.request[v].pitch>0 && s.request[v].pan==32768);
    f.center=1;
    traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.request[v].pan==0);
    /* A lost start condition never cuts an ongoing event. */
    f.local[0].speed=-30;c.enabled=0;traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.horn[v].patch && s.request[v].level>0);
    s=(TrafficEffects){.time=5.1};
    c.enabled=1;traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(!s.horn[v].patch);
    f.local[0].forward[0]=1;f.local[0].speed=20;
    traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(!s.horn[v].patch);
    f.local[0].speed=20;f.drag=1;traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.horn[v].patch>=5);
    c.present=0;
    traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.voice[v]<0);
}

static void local_split_radius_bridge(void) {
    HornMix m=mix();TrafficEffects s={0};TrafficEmitter c=emitter(-10,0,0,1,3,1,1);
    TrafficSoundFrame f=frame(&c,1,15);f.locals=2;
    f.local[0].pos[0]=100;
    f.local[1]=(TrafficLocal){.pos={-9,0,0},.forward={-1,0,0},.speed=40};s.time=5.1;
    /* The second car is close and moving fast. Only local zero supplies the speed gate. */
    traffic_effects_tick(&s,&f,&m,NULL,.01f);
    int v=slot_for(&s,0);
    assert(v>=0 && !s.horn[v].patch);
    f.local[0].speed=20;
    f.local[1].speed=0;
    c.car.pos[2]=20.1f;
    traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.voice[v]==0 && !s.horn[v].patch);
    c.car.pos[2]=19.9f;
    traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.horn[v].patch && s.motion[v].previous==1);
    c.car.pos[2]=69.9f;
    traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.voice[v]==0 && s.horn[v].patch);
    c.car.pos[2]=70;
    traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.voice[v]<0 && !s.request[v].patch);
}

static void controls_and_doppler(void) {
    HornMix m=mix();TrafficEffects s={0};TrafficEmitter c=emitter(-10,0,0,1,4,1,1);
    TrafficSoundFrame f=frame(&c,1,20);s.time=5.1;traffic_effects_tick(&s,&f,&m,NULL,.01f);
    int v=slot_for(&s,0);
    assert(v>=0 && s.request[v].level>0);
    int first=s.request[v].pitch;int pan=s.request[v].pan;
    c.car.pos[0]=-15;c.car.pos[1]=-5;traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.request[v].pan!=pan && s.request[v].pitch<first && first==4096 && s.motion[v].count==2);
    f.master=0;
    traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.request[v].level==0 && s.wind_db==0);
    f.master=1;
    traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.request[v].pitch>0 && s.motion[v].count==4);
    float saved=s.motion[v].sum;c.car.pos[0]=-16;f.effects=0;traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.request[v].level==0 && s.motion[v].sum!=saved);
    double time=s.time;float sum=s.motion[v].sum;traffic_effects_tick(&s,&f,&m,NULL,0);
    assert(s.time==time && s.motion[v].sum==sum);
    traffic_effects_tick(&s,&f,&m,NULL,NAN);
    assert(s.time==time);
    f.effects=1;traffic_effects_tick(&s,&f,&m,NULL,.3f);
    assert(s.wind_db==-119);
    c.present=0;
    traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.wind_db==-119 && s.wind.slot[v].phase==HORN_RELEASE);
    traffic_effects_tick(&s,&f,&m,NULL,.3f);
    assert(!s.wind_db && s.wind.slot[v].phase==HORN_QUIET);
}

static void detach_history_and_replacement(void) {
    HornMix m=mix();TrafficEffects s={0};TrafficEmitter c=emitter(-10,0,0,1,7,1,1);
    TrafficSoundFrame f=frame(&c,1,20);s.time=5.1;traffic_effects_tick(&s,&f,&m,NULL,.01f);
    int v=slot_for(&s,0);
    assert(v>=0 && s.horn[v].patch);
    uint32_t random=s.sequence.random;TrafficDoppler motion=s.motion[v];
    c.present=0;traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.voice[v]<0 && !s.horn[v].patch && s.horn[v].ended==s.time);
    assert(s.horn[v].refused==0 && s.sequence.random==random);
    double end=s.horn[v].ended;
    traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.horn[v].ended==end && !s.request[v].patch);
    /* A same-index new generation reuses its sound slot and history. */
    c=emitter(-10,0,0,1,8,1,1);traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.voice[v]==0 && s.generation[v]==8 && s.motion[v].count==motion.count+1);
    assert(!s.horn[v].patch && s.sequence.random==random);
    /* An attached silent emitter keeps updating its four-sample ring. */
    for (int i=0;i<5;i++){c.car.pos[0]=-20-i;traffic_effects_tick(&s,&f,&m,NULL,.01f);}
    assert(s.motion[v].count==4 && s.horn[v].patch==0);
    /* A logical replacement while attached stamps the idle carrier once
     * and preserves its last refusal. Then check the three-second gate. */
    c.car.pos[0]=-10;
    s.horn[v].refused=s.time;
    double refused=s.horn[v].refused;
    c.generation++;
    traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.generation[v]==9 && s.horn[v].ended==s.time && s.horn[v].refused==refused);
    end=s.horn[v].ended;
    traffic_effects_tick(&s,&f,&m,NULL,3);
    assert(s.horn[v].ended==end && !s.horn[v].patch && s.sequence.random==random);
    s.sequence.last_start=0;
    traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.horn[v].patch);
    /* Population replacement clears registrations, then assigns in order. */
    f.population++;traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.voice[v]==0 && s.motion[v].count==4 && !s.horn[v].patch && s.horn[v].ended==s.time);
}

static void capacity_and_invalid(void) {
    HornMix m=mix();TrafficEffects s={0};TrafficEmitter c[8];
    for (int i=0;i<8;i++)c[i]=emitter(-10-i,0,0,1,(unsigned)i+1,1,0);
    TrafficSoundFrame f=frame(c,8,20);traffic_effects_tick(&s,&f,&m,NULL,.01f);
    for (int i=0;i<TRS_VOICES;i++) assert(s.voice[i]==i);
    assert(s.voice[0]==0 && s.voice[1]==1 && s.voice[5]==5 && slot_for(&s,6)<0);
    c[0].present=0;
    traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.voice[0]==6 && s.horn[0].ended==s.time);
    c[0].present=1;c[6].present=0;c[7].present=0;
    traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.voice[0]<0);
    traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.voice[0]==0);
    double t=s.time;
    traffic_effects_tick(&s,&f,&m,NULL,-1);
    assert(s.time==t);
    traffic_effects_tick(NULL,&f,&m,NULL,.01f);traffic_effects_tick(&s,NULL,&m,NULL,.01f);
    traffic_effects_tick(&s,&f,NULL,NULL,.01f);f.locals=3;traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.time==t);
    f.locals=1;f.count=-1;
    traffic_effects_tick(&s,&f,&m,NULL,.01f);
    assert(s.time==t);
}

/* Start two passes on the same scan, then follow a replacement and
 * the nearest listener independently of the camera used for mixing. */
static void simultaneous_passes(void) {
    PassMix m={.distance={.loaded=1,.near_m={5,4,1,4},.far_m={70,40,25,40},
                          .curve={6,4,6,4}},.base_db=-5,.master=-10000,.speed=779};
    TrafficEffects s={0};
    TrafficEmitter cars[]={emitter(2,1,0,20,1,1,1),emitter(2,-1,0,-12,1,1,1)};
    TrafficSoundFrame f=frame(cars,2,40);
    f.local[0].velocity[0]=40;
    s.time=2.99;
    traffic_effects_tick(&s,&f,NULL,&m,.02f);
    assert(s.pass[0].event==9 && s.pass[1].event==22 && s.variants.next==2);
    assert(s.pass[1].pan && s.pass[1].pan<32768 && s.pass[0].pan>32768);
    assert(s.pass[0].level>0 && s.pass[1].level>0 && !s.wind_db);
    int solo=s.pass[0].level;
    f.locals=2; f.local[1].pos[0]=50; f.local[1].velocity[0]=44;
    traffic_effects_tick(&s,&f,NULL,&m,.02f);
    assert(s.pass[0].level>solo && s.variants.next==2);
    f.locals=1;
    double started=s.pass[0].started;
    cars[0].generation++;
    f.center=1;
    traffic_effects_tick(&s,&f,NULL,&m,.02f);
    assert(!s.pass[0].event && s.pass[0].started==started && s.pass[1].event==22 && !s.pass[1].pan);
    f.locals=2;
    f.local[1].pos[0]=2; f.local[1].pos[1]=-1;
    f.local[1].velocity[0]=-12;
    traffic_effects_tick(&s,&f,NULL,&m,.02f);
    assert(!s.pass[1].event && s.variants.next==2);
    f.locals=1; cars[0].car.pos[2]=5;
    f.effects=0;
    traffic_effects_tick(&s,&f,NULL,&m,3);
    assert(!s.pass[0].event && s.pass[1].event==23 && !s.pass[1].level);
    f.effects=1; cars[0].car.pos[2]=0;
    traffic_effects_tick(&s,&f,NULL,&m,.02f);
    assert(s.pass[0].event==12 && s.pass[1].event==23 && s.pass[1].level>0);
    cars[1].present=0;
    traffic_effects_tick(&s,&f,NULL,&m,.02f);
    assert(!s.pass[1].event && s.variants.next==4);
}

int main(void) {
    simultaneous_passes();
    listener_speed();activation_and_geometry();local_split_radius_bridge();controls_and_doppler();
    detach_history_and_replacement();capacity_and_invalid();
    puts("traffic effects tests passed");return 0;
}

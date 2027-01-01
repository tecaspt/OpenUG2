#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "rival_reduced.h"
#include "rival_distant.h"

#define EQ(a,b) assert((a)==(b))
#define NEAR(a,b,e) assert(fabsf((a)-(b))<(e))

static DrvCar car(void) {
    DrvCar c={0};
    c.gear_count=3;c.final_front=2;c.final_rear=4;c.rear_share=.5f;
    c.idle_rpm=800;c.max_rpm=8000;
    c.ratio[DRV_GEAR_R]=-3;c.ratio[2]=10;c.ratio[3]=5;c.ratio[4]=2;
    c.up_rpm[2]=4000;c.up_rpm[3]=3000;c.up_rpm[4]=2500;
    c.down_rpm[3]=1200;c.down_rpm[4]=1800;
    return c;
}

static void rpm_cases(void) {
    DrvCar c=car();float w[4]={10,10,10,10};int g=2;
    NEAR(rival_reduced_rpm(&c,w,0,&g),300*DRV_KR,1e-3f);EQ(g,2);
    c.rear_share=0;g=2;
    NEAR(rival_reduced_rpm(&c,w,0,&g),200*DRV_KR,1e-3f);
    c.rear_share=1;g=2;
    NEAR(rival_reduced_rpm(&c,w,0,&g),400*DRV_KR,1e-3f);
    c.rear_share=.2f;
    NEAR(rival_reduced_rpm(&c,w,0,&g),300*DRV_KR,1e-3f);
    c.rear_share=.8f;
    NEAR(rival_reduced_rpm(&c,w,0,&g),300*DRV_KR,1e-3f);
    c.rear_share=.5f;c.final_front=1;c.final_rear=3;g=2;
    NEAR(rival_reduced_rpm(&c,w,0,&g),200*DRV_KR,1e-3f);

    /* Equality does not shift. A value just above may skip several gears. */
    c=car();c.final_front=c.final_rear=2;c.up_rpm[2]=20*10*DRV_KR;g=2;
    (void)rival_reduced_rpm(&c,w,0,&g);EQ(g,2);
    c.up_rpm[2]-=.1f;c.up_rpm[3]=0;c.down_rpm[4]=c.down_rpm[3]=0;g=2;
    (void)rival_reduced_rpm(&c,w,0,&g);EQ(g,4);
    c.down_rpm[4]=20*2*DRV_KR;g=4;
    (void)rival_reduced_rpm(&c,w,0,&g);EQ(g,4);
    c.down_rpm[4]=20*2*DRV_KR+1;c.down_rpm[3]=20*5*DRV_KR+1;g=4;
    (void)rival_reduced_rpm(&c,w,0,&g);EQ(g,2);
    g=-8;(void)rival_reduced_rpm(&c,w,0,&g);assert(g>=2 && g<=4);
    g=99;(void)rival_reduced_rpm(&c,w,0,&g);assert(g>=2 && g<=4);

    /* Reverse selects reverse ratio and clamps to the idle / maximum bounds. */
    c=car();g=4;w[0]=w[1]=w[2]=w[3]=0;
    NEAR(rival_reduced_rpm(&c,w,1,&g),800,1e-3f);EQ(g,DRV_GEAR_R);
    w[0]=w[1]=w[2]=w[3]=-20;
    NEAR(rival_reduced_rpm(&c,w,1,&g),180*DRV_KR,1e-3f);
    w[0]=w[1]=w[2]=w[3]=-100;
    NEAR(rival_reduced_rpm(&c,w,1,&g),8000,1e-3f);
    w[0]=w[1]=w[2]=w[3]=0;g=2;NEAR(rival_reduced_rpm(&c,w,0,&g),800,1e-3f);
}

static void torque_cases(void) {
    DrvCar c=car();
    for(int i=0;i<DRV_TORQUE_SAMPLES;i++)c.torque[i]=100+25*i;
    for(int i=0;i<DRV_BRAKE_SAMPLES;i++)c.engine_brake[i]=20+10*i;
    float mid=.5f*(c.idle_rpm+c.max_rpm);
    float d=200,b=30;
    NEAR(rival_reduced_torque(&c,mid,1),d,1e-4f);
    NEAR(rival_reduced_torque(&c,mid,0),-b,1e-4f);
    NEAR(rival_reduced_torque(&c,mid,.25f),.25f*d-.75f*b,1e-4f);
    EQ(rival_reduced_torque(&c,c.idle_rpm,0),0);
    EQ(rival_reduced_torque(&c,c.idle_rpm,.099f),0);
    NEAR(rival_reduced_torque(&c,c.idle_rpm,.1f),-8,1e-5f);
    assert(rival_reduced_torque(&c,c.idle_rpm,1)>0);
}

static void reaction_cases(void) {
    NEAR(rival_reduced_reaction(0),.05f,1e-6f);
    NEAR(rival_reduced_reaction(1),.186f,1e-6f);
    NEAR(rival_reduced_reaction(2),.322f,1e-6f);
    NEAR(rival_reduced_reaction(11),.411f,1e-6f);
    NEAR(rival_reduced_reaction(20),.5f,1e-6f);
    NEAR(rival_reduced_reaction(40),.5f,1e-6f);
    NEAR(rival_reduced_reaction(-2),rival_reduced_reaction(2),1e-6f);
}

static void force_cases(void) {
    NEAR(rival_reduced_force(2,0,4,.5f,1,0),-5,1e-6f);
    NEAR(rival_reduced_force(2,0,4,.5f,0,1),0,1e-6f);
    NEAR(rival_reduced_force(2,2,4,.5f,0,1),5,1e-6f);
    /* Below the 0.05 m/s threshold the grip factor is not applied. */
    NEAR(rival_reduced_force(.04f,0,4,.25f,1,0),-.2f,1e-6f);
    NEAR(rival_reduced_force(.05f,0,4,.25f,1,0),-.25f,1e-6f);
    NEAR(rival_reduced_force(.06f,0,4,.25f,1,0),-.075f,1e-6f);
    NEAR(rival_reduced_force(10,0,100,.5f,1,0),-50,1e-5f);
    NEAR(rival_reduced_force(-10,0,100,.5f,1,0),50,1e-5f);
    NEAR(rival_reduced_force(3,4,100,.5f,1,0),-30,1e-5f);
}

static void distant_selection(void) {
    RivalDistant s={0};float carpos[3]={0,0,0},p1[3]={120,0,0},p2[3]={200,0,0};
    assert(!rival_distant_select(&s,299,10,1,5,1,0,carpos,p1,NULL));
    assert(rival_distant_select(&s,300,10,1,5,1,0,carpos,p1,NULL));
    assert(rival_distant_select(&s,300,10,1,5,1,0,carpos,NULL,p2));
    assert(!rival_distant_select(&s,300,10,1,5,1,0,carpos,NULL,NULL));
    assert(!rival_distant_select(&s,300,10,1,-20,1,0,carpos,p1,NULL));
    assert(!rival_distant_select(&s,300,10,1,5,16,0,carpos,p1,NULL));
    float lifted[3]={72,0,96};
    assert(rival_distant_select(&s,300,10,1,5,4,0,carpos,lifted,NULL));
    float near2[3]={0,0,119};
    assert(!rival_distant_select(&s,300,10,1,5,1,0,carpos,p1,near2));
    assert(!rival_distant_select(&s,300,10,0,5,1,0,carpos,p1,NULL));
    assert(!rival_distant_select(&s,300,10,1,4.999f,1,0,carpos,p1,NULL));
    assert(!rival_distant_select(&s,300,10,1,5,0,0,carpos,p1,NULL));
    assert(rival_distant_select(&s,300,10,1,5,8,0,carpos,p1,NULL));
    float nanpos[3]={NAN,0,0};
    assert(!rival_distant_select(&s,300,10,1,5,1,0,nanpos,p1,NULL));
    assert(!rival_distant_select(&s,300,10,1,5,1,0,carpos,nanpos,NULL));

    /* A pair hit wakes a distant car through two seconds, with equality open. */
    s=(RivalDistant){.active=1};
    assert(!rival_distant_select(&s,300,10,1,5,1,1,carpos,p1,NULL));
    EQ(s.wake_until,320);
    assert(!rival_distant_select(&s,319,10,1,5,1,0,carpos,p1,NULL));
    assert(rival_distant_select(&s,320,10,1,5,1,0,carpos,p1,NULL));
    /* A proximity change alone does not arm a two-second wake. */
    s=(RivalDistant){.active=1,.wake_until=0};
    assert(!rival_distant_select(&s,400,10,1,5,1,0,carpos,carpos,NULL));
    EQ(s.wake_until,0);
    assert(!rival_distant_select(&s,0,10,1,5,1,1,carpos,p1,NULL));
    EQ(s.wake_until,0);EQ(s.active,0);
}

static void distant_slip(void) {
    RivalSkidInput out={.lateral=.3f,.braking=.4f,.pedal=.7f};
    out.wheel[0]=(RivalWheelSlip){9,8,7};
    float v[3]={3,4,2};
    ResBasis b={.forward={.6f,0,.8f},.lateral={0,1,0},.up={-.8f,0,.6f}};
    assert(rival_distant_slip(&out,7,v,&b));
    for(int i=0;i<4;i++) {
        NEAR(out.wheel[i].spin,3.6f,1e-6f);
        NEAR(out.wheel[i].side,-4,1e-6f);
        EQ(out.wheel[i].use,0);
    }
    NEAR(out.lateral,.3f,1e-6f);NEAR(out.braking,.4f,1e-6f);NEAR(out.pedal,.7f,1e-6f);
    RivalSkidInput before=out;
    assert(!rival_distant_slip(&out,NAN,v,&b));
    assert(!rival_distant_slip(&out,7,v,NULL));
    v[1]=INFINITY;
    assert(!rival_distant_slip(&out,7,v,&b));
    assert(!memcmp(&out,&before,sizeof out));
}

static RivalWheelSpec test_spec(void) {
    RivalWheelSpec p={.ready=1,.wheelbase=4,.track=2,.drive=car()};
    p.drive.mass=2;
    p.reduced=(RivalReducedSpec){.height={-.5f,-.5f},.front=1.5f,.rear=.5f,.factor=.35f};
    for(int i=0;i<4;i++) {
        p.tyres.mount[i][0]=i<2?2:-2;
        p.tyres.mount[i][1]=i==0 || i==3?1:-1;
        p.drive.wheel_radius[i]=.4f;
    }
    return p;
}

static void loads(void) {
    RivalWheelSpec p=test_spec();
    RivalWheelMotion m={.contact_mask=15,.forward=10};
    for(int i=0;i<4;i++)m.support[i]=PHYS_RIDE_G;
    float f[4];
    rival_reduced_load(&p,&m,10,0,0,f);
    NEAR(f[0],11.15f,1e-5f); NEAR(f[1],11.15f,1e-5f);
    NEAR(f[2],8.65f,1e-5f); NEAR(f[3],8.65f,1e-5f);
    rival_reduced_load(&p,&m,10,2,3,f);
    NEAR(f[0],10.525f,1e-5f); NEAR(f[1],11.275f,1e-5f);
    NEAR(f[2],9.275f,1e-5f); NEAR(f[3],8.525f,1e-5f);
    /* Host wheel 2 is left rear, wheel 3 in the solver. */
    m.support[2]+=1; m.contact_mask=7;
    rival_reduced_load(&p,&m,10,2,3,f);
    EQ(f[2],0); NEAR(f[3],9.025f,1e-5f);
    m.contact_mask=0; rival_reduced_load(&p,&m,10,2,3,f);
    for(int i=0;i<4;i++)EQ(f[i],0);
}

static void rotation(void) {
    DrvCar c=car();
    RivalReduced s={.omega={29,-29,30,-30}};
    rival_reduced_rotate(&s,&c,0,.95f,0,.001f);
    EQ(s.locked,0); NEAR(s.omega[0],27.8125f,1e-5f);
    s=(RivalReduced){.omega={29,-29,30,-30}};
    rival_reduced_rotate(&s,&c,0,1,0,.001f);
    EQ(s.locked,3u); EQ(s.omega[0],0); EQ(s.omega[1],0);
    NEAR(s.omega[2],28.75f,1e-5f); NEAR(s.omega[3],-28.75f,1e-5f);
    rival_reduced_rotate(&s,&c,1,.2f,0,.001f); EQ(s.locked,3u);
    rival_reduced_rotate(&s,&c,1,.19f,0,.001f); EQ(s.locked,0);
    NEAR(s.omega[0],.25f,1e-6f);
    c.rear_share=0;
    s=(RivalReduced){.reaction={1,1,1,1}};
    rival_reduced_rotate(&s,&c,1,0,.5f,.008f);
    NEAR(s.omega[0],3.6f,1e-6f); NEAR(s.omega[2],-.5f,1e-6f);
}

static void transitions(void) {
    RivalWheelSpec p=test_spec();
    RivalReduced s={0};
    RivalWheelState full={.ready=1,.forward=10};
    RivalWheelMotion m={.contact_mask=15,.forward=10};
    RivalSkidInput out={.lateral=.5f,.braking=.25f};
    for(int i=0;i<4;i++){
        m.support[i]=PHYS_RIDE_G;
        full.drive.wheel[i].omega=25;
    }
    full.drive.gear=2;
    full.drive.wheel[3].omega=24;
    assert(rival_reduced_step(&s,&p,&full,&m,10,0,.01f,&out));
    NEAR(out.wheel[2].spin,.4f,1e-5f); NEAR(out.wheel[3].spin,0,1e-6f);
    EQ(out.wheel[2].use,0); EQ(out.lateral,.5f); EQ(out.braking,.25f);
    /* The next tick reacts against the force prepared by the first. */
    assert(s.reaction[3]<0);
    assert(rival_reduced_step(&s,&p,&full,&m,10,0,.01f,&out));
    assert(s.omega[3]>24 && s.omega[3]<25);
    m.contact_mask=3; m.handbrake=1;
    assert(rival_reduced_step(&s,&p,NULL,&m,10,0,.02f,&out));
    EQ(out.pedal,1); EQ(out.wheel[2].spin,0); EQ(out.wheel[3].spin,0);
    EQ(s.load[2],0); EQ(s.load[3],0);
    RivalReduced before=s; RivalSkidInput saved=out;
    assert(!rival_reduced_step(&s,&p,NULL,&m,10,0,0,&out));
    assert(!rival_reduced_step(&s,&p,NULL,&m,NAN,0,.02f,&out));
    m.support[1]=NAN;
    assert(!rival_reduced_step(&s,&p,NULL,&m,10,0,.02f,&out));
    m.support[1]=PHYS_RIDE_G; p.reduced.factor=0;
    assert(!rival_reduced_step(&s,&p,NULL,&m,10,0,.02f,&out));
    assert(!memcmp(&s,&before,sizeof s) && !memcmp(&out,&saved,sizeof out));
}

int main(void) {
    rpm_cases();torque_cases();reaction_cases();force_cases();
    distant_selection();distant_slip();
    loads(); rotation(); transitions();
    puts("reduced opponent wheels passed");
    return 0;
}

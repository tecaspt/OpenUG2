/* Sound motor sequencing, exercised without race assets. */
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <string.h>
#include "rival_motor.h"
#define STEP(s,m,f) assert(rival_motor_step(&(s),&(m),.02f,&(f)))
static void gears(void) {
    for (int mode=RIVAL_ROAD;mode<=RIVAL_STREET_X;mode++) {
        assert(rival_rpm_gear(0,100,6,mode)==2);
        assert(rival_rpm_gear(100,100,6,mode)==7);
        assert(rival_rpm_gear(100,100,3,mode)==4);
        assert(rival_rpm_gear(100,100,1,mode)==2);
        int last=2;
        for (int k=0;k<=100;k++) {
            int g=rival_rpm_gear((float)k,100,6,mode);
            assert(g>=last && g>=2 && g<=7); last=g;
        }
    }
    assert(rival_rpm_gear(40,100,6,RIVAL_DRIFT)==5);
    assert(rival_rpm_gear(40,100,6,RIVAL_STREET_X)==4);
    assert(rival_rpm_gear(40,100,6,RIVAL_ROAD)==3);
}
static void launch(void) {
    RivalMotor s={0}; RivalMotorFrame f={0};
    RivalMotion m={.top_mps=90,.gears=5,.staged=1,.mode=RIVAL_ROAD};
    STEP(s,m,f); assert(f.rpm==1000 && f.gear==2 && !f.phase && !f.demand);
    m.staged=0; m.change=2; STEP(s,m,f);
    assert(f.demand==100 && s.input.raw==50 && f.torque==50);
    STEP(s,m,f); assert(s.input.raw==100 && f.torque==100);
    s.rpm=5000; s.gear=4; m.staged=1; STEP(s,m,f);
    assert(f.rpm==1000 && f.gear==2 && !f.phase && !f.demand);
}
static void shifts(void) {
    RivalMotion m={.speed=20,.change=0,.top_mps=100,.gears=5,.mode=RIVAL_ROAD};
    RivalMotorFrame f={0}; RivalMotor s={.rpm=9400,.scale=1,.gear=2};
    s.demand.state=3; s.demand.active=1; s.input.raw=100;
    STEP(s,m,f); assert(f.phase==1 && f.gear>=3);
    s=(RivalMotor){.rpm=4000,.scale=1,.gear=3}; s.demand.state=3;
    STEP(s,m,f); assert(f.phase==4 && f.gear>=2);
    unsigned seen=1u<<f.phase;
    for (int i=0;i<200 && f.phase;i++) {
        STEP(s,m,f); seen|=1u<<f.phase;
        if (f.phase==7) assert(s.shift.down_end>=.01f && s.shift.down_end<=.8f);
        assert(f.torque>=0 && f.torque<=100);
    }
    assert((seen & (1u<<4)) && (seen & (1u<<5)) && (seen & (1u<<6)) && (seen & (1u<<7)));
}
static void resnap(void) {
    RivalMotor s={.rpm=8200,.scale=1,.gear=2}; RivalMotorFrame f;
    RivalMotion m={.speed=80,.top_mps=100,.gears=6,.mode=RIVAL_ROAD};
    s.demand.state=3; s.demand.active=1;
    STEP(s,m,f); assert(f.gear==rival_rpm_gear(m.speed,m.top_mps,m.gears,m.mode) && f.phase==0);
}
static void invalid(void) {
    RivalMotor s={.rpm=5000,.gear=2,.scale=1}, old=s; RivalMotorFrame f={.rpm=123}, previous=f;
    RivalMotion m={.top_mps=0,.gears=5,.mode=RIVAL_ROAD};
    assert(!rival_motor_step(&s,&m,.02f,&f)); assert(!memcmp(&s,&old,sizeof s) && !memcmp(&f,&previous,sizeof f));
    m.top_mps=100; m.speed=NAN; assert(!rival_motor_step(&s,&m,.02f,&f)); assert(!memcmp(&s,&old,sizeof s));
    m.speed=0; m.change=NAN; assert(!rival_motor_step(&s,&m,.02f,&f)); assert(!memcmp(&s,&old,sizeof s));
    m.change=0; assert(!rival_motor_step(&s,&m,NAN,&f)); assert(!memcmp(&s,&old,sizeof s));
}
static void sustained(void) {
    for (int mode=RIVAL_ROAD;mode<=RIVAL_STREET_X;mode++) {
        RivalMotor s={0}; RivalMotorFrame f; RivalMotion m={.top_mps=100,.gears=5,.mode=mode};
        for (int i=0;i<800;i++) {
            m.speed=fminf(60,i*.1f); m.change=i<600?.1f:0;
            STEP(s,m,f); assert(f.gear>=2 && f.gear<=6 && f.rpm>=0 && f.torque>=0 && f.torque<=100);
        }
    }
}
int main(void) { gears(); launch(); shifts(); resnap(); invalid(); sustained(); return 0; }

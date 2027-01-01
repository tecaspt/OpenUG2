/* Invented vectors only: no installed assets. */
#include "physics.h"
#include <assert.h>
#include <stdio.h>
static N2PhysicsAttr motor(void) {
    N2PhysicsAttr a={.mass_tonnes=1.2f,.idle_rpm=800,.redline_rpm=6500,.limiter_rpm=7200};
    for(int k=0;k<9;k++)a.torque[k]=.2f;
    for(int k=0;k<4;k++)a.gearbox[k]=(N2GearboxAttr){.final_drive=4,.gear_count=5,.forward={3.2f,2.1f,1.5f,1.1f,.85f}};
    return a;
}
static float count_torque(const void *context,float rpm,int gear) {
    int *calls=(int *)context;
    (void)rpm;(void)gear;
    ++*calls;
    return 0;
}
/* Fixed wheel speed isolates the adapter's gearbox state from vehicle motion. */
static void gearbox_tick(PhysManual *manual,const PhysDragConfig *config,
                         float wheel_speed,int shift,int *calls) {
    float p[3]={0},v[2]={wheel_speed,0},heading=0,speed=wheel_speed;
    phys_drag_step_nos(manual,config,p,v,&heading,&speed,1,0,0,shift,
                       NULL,NULL,NULL,count_torque,calls);
}
static void gearbox_regression(void) {
    N2PhysicsAttr a=motor();
    a.gearbox[0]=(N2GearboxAttr){.final_drive=4,.gear_count=3,.forward={3,2,1}};
    PhysDragConfig c={&a,.3f,.0005f,0,0};
    float speed=6900*6.283185307f*.3f/(PHYS_TICKRATE*60*3*4);
    PhysManual m={.gear=1,.rpm=7300,.heat=.5f,.shift_point_rpm=6900,.shift_window_rpm=400};
    int calls=0;
    gearbox_tick(&m,&c,speed,1,&calls);
    assert(m.gear==2 && m.shift>0 && calls==0);
    assert(fabsf(m.shift_sample_rpm-6900)<1 && m.shift_quality==RR_SHIFT_PERFECT);
    assert(fabsf(m.rpm-4600)<1 && m.heat<.5f);
    gearbox_tick(&m,&c,speed,1,&calls);
    assert(m.gear==2 && m.shift>0 && calls==0);
    for(int k=0;k<20;k++)gearbox_tick(&m,&c,speed,0,&calls);
    assert(m.gear==2 && m.shift==0 && calls>0);

    m=(PhysManual){.gear=3};calls=0;
    gearbox_tick(&m,&c,speed,1,&calls);
    assert(m.gear==3 && m.shift==0 && calls==1);
    m=(PhysManual){.gear=2};calls=0;
    gearbox_tick(&m,&c,speed,-1,&calls);
    assert(m.gear==1 && m.shift>0 && calls==0 && fabsf(m.rpm-6900)<1);
    m=(PhysManual){.gear=1,.failed=1};calls=0;
    gearbox_tick(&m,&c,speed,1,&calls);
    assert(m.gear==1 && m.failed && calls==0);
}
static float pull(const PhysDragConfig *config,int modern) {
    float p[3]={0},v[2]={0},h=0,speed=0;PhysManual manual={.gear=1};
    PhysVehicle profile=phys_vehicle_from_source(config->source,0,0,1.4f,2.5f,1.5f,.2f);
    for(int k=0;k<7200;k++) {
        int shift=k>=140 && (k-140)%60==0;
        if(modern)phys_drag_step(&manual,config,p,v,&h,&speed,1,0,0,shift,NULL,&profile,NULL);
        else {
            float gain=phys_manual_step(&manual,config->source,0,0,config->wheel_radius,speed,1,shift,1/60.f);
            PhysVehicle driven=profile;driven.accel*=gain;
            phys_car_step(p,v,&h,&speed,gain>0?1:0,0,0,NULL,&driven);
        }
        assert(isfinite(speed) && speed>=0);
    }
    return PHYS_KMH(speed);
}
/* Shifts near the best moment push for half a second; early and late ones do not. */
static float shifted_speed(float rpm,float *strength,int *ticks) {
    N2PhysicsAttr a=motor();PhysDragConfig c={&a,.3f,.0005f,0,0};
    const N2GearboxAttr *box=a.gearbox;
    float speed=rpm*6.283185307f*.3f/(PHYS_TICKRATE*60*box->forward[1]*box->final_drive),p[3]={0},v[2]={speed,0},h=0;
    PhysManual m={.gear=2,.shift_point_rpm=6500,.shift_window_rpm=400};
    *ticks=0;
    for(int k=0;k<60;k++) {
        phys_drag_step(&m,&c,p,v,&h,&speed,1,0,0,k==0,NULL,NULL,NULL);
        if(!k)*strength=m.boost_strength;
        if(m.shift<=0 && phys_shift_boost(&m)>1)++*ticks;
    }
    return PHYS_KMH(speed)-rpm*6.283185307f*.3f*3.6f/(60*box->forward[1]*box->final_drive);
}
static void shift_boost(void) {
    float early,good,perfect,late;int t[4];
    float a=shifted_speed(6050,&early,t),b=shifted_speed(6250,&good,t+1),c=shifted_speed(6450,&perfect,t+2),d=shifted_speed(6600,&late,t+3);
    assert(early==0 && good==.5f && perfect==.85f && late==0 && !t[0] && !t[3]);
    assert(abs(t[1]-30)<=1 && abs(t[2]-30)<=1);
    assert(b>a+.3f && c>b+.3f && d<b);
    fprintf(stderr,"one second from the shift: early +%.1f, good +%.1f, perfect +%.1f, late +%.1f km/h\n",a,b,c,d);
    PhysManual m={.gear=3,.shift_point_rpm=6500,.shift_window_rpm=400};N2PhysicsAttr s=motor();
    phys_manual_step(&m,&s,0,0,.3f,.3f,1,-1,1/PHYS_TICKRATE);assert(m.gear==2 && phys_shift_boost(&m)==1);   /* down: nothing */
}
/* Match wheel speed and controls on every tick so only the boost differs. */
static void paired_shift_pull(void) {
    const float samples[]={6050,6250,6450,6600};
    const int quality[]={RR_SHIFT_EARLY,RR_SHIFT_GOOD,RR_SHIFT_PERFECT,RR_SHIFT_LATE};
    N2PhysicsAttr a=motor();PhysDragConfig c={&a,.3f,.0005f,0,0};
    for(int test=0;test<4;test++) {
        float speed=samples[test]*6.283185307f*.3f/(PHYS_TICKRATE*60*a.gearbox[0].forward[1]*a.gearbox[0].final_drive);
        PhysManual boosted={.gear=2,.shift_point_rpm=6500,.shift_window_rpm=400};
        int calls=0;gearbox_tick(&boosted,&c,speed,1,&calls);
        assert(boosted.gear==3 && boosted.shift_quality==quality[test]);
        PhysManual control=boosted;control.boost_strength=0;
        float delta=0;int usable=0;
        for(int tick=0;tick<60;tick++) {
            float pa[3]={0},pb[3]={0},va[2]={speed,0},vb[2]={speed,0};
            float ha=0,hb=0,sa=speed,sb=speed;
            phys_drag_step(&boosted,&c,pa,va,&ha,&sa,1,0,0,0,NULL,NULL,NULL);
            phys_drag_step(&control,&c,pb,vb,&hb,&sb,1,0,0,0,NULL,NULL,NULL);
            assert(boosted.gear==control.gear && boosted.rpm==control.rpm && boosted.shift==control.shift && boosted.boost_seconds==control.boost_seconds);
            if(boosted.shift<=0 && phys_shift_boost(&boosted)>1)usable++;
            delta+=PHYS_KMH(sa-sb);
        }
        if(test==1 || test==2)assert(usable>0 && delta>0);
        else assert(!usable && delta==0);
        assert(phys_shift_boost(&boosted)==1 && phys_shift_boost(&control)==1);
        fprintf(stderr,"paired shift %d: delta %.3f km/h, %d usable ticks\n",quality[test],delta,usable);
    }
}
static void drag_steering(void) {
    const float p[3]={0},straight[2]={25,0},left[2]={25,3},right[2]={25,-3};
    const PhysVehicle car={1,1,1,1,1,1};
    const PhysSurface *sf=&PHYS_SURF_ROAD;
    float v[2]={0};
    assert(phys_drag_steer(p,v,0,0,left,NULL,sf,&car)==0);
    /* After an impact, the chassis reverses its steering response while
     * rolling backwards. Wait for forward travel before aiming again. */
    v[0]=-.6f;
    assert(phys_drag_steer(p,v,0,0,left,NULL,sf,&car)==0);
    v[0]=0;v[1]=.4f;
    assert(phys_drag_steer(p,v,0,0,left,NULL,sf,&car)==0);
    v[0]=.3f;v[1]=-.4f;
    assert(phys_drag_steer(p,v,1.57f,0,left,NULL,sf,&car)==0);
    v[0]=.6f;v[1]=0;
    assert(phys_drag_steer(p,v,0,0,p,NULL,sf,&car)==0);
    assert(phys_drag_steer(p,v,0,0,straight,NULL,sf,&car)==0);
    float turn=phys_drag_steer(p,v,0,0,left,NULL,sf,&car);
    assert(turn>0 && turn<=1 && fabsf(turn+phys_drag_steer(p,v,0,0,right,NULL,sf,&car))<1e-5f);
    assert(phys_drag_steer(p,v,0,.2f,left,NULL,sf,&car)<turn);
    v[1]=.1f;
    assert(phys_drag_steer(p,v,0,0,straight,NULL,sf,&car)<0);
    /* Hold a small command in the actual chassis for one aim interval.
     * Solving from the resulting bearing should recover that command even
     * when the rates of tyre and steering decay coincide. */
    for(int k=0;k<3;k++) {
        PhysSurface road=*sf;
        road.lat=k==0?.86f:k==1?.946f:.72f;
        float here[3]={0},velocity[2]={.625f,0},heading=0,speed=.625f,current=-.02f;
        for(int i=0;i<40;i++) {
            current=phys_steer_response(current,.08f);
            phys_stage1_chassis_step(here,velocity,&heading,&speed,current,0,&road,&car);
        }
        const float initial[2]={.625f,0};
        float result=phys_drag_steer(p,initial,0,-.02f,here,NULL,&road,&car);
        assert(fabsf(result-.08f)<.001f);
    }
}
int main(void) {
    drag_steering();
    gearbox_regression();shift_boost();paired_shift_pull();
    N2PhysicsAttr a=motor();PhysDragConfig c={&a,.3f,.0005f,0,0};assert(phys_drag_config_valid(&c));
    float before=pull(&c,0),after=pull(&c,1);
    fprintf(stderr,"synthetic speed legacy=%.3f dimensional=%.3f km/h\n",before,after);
    assert(after>150 && after>before*1.5f);
    float p[3]={0},v[2]={0},h=0,speed=0;PhysManual m={.gear=5};
    v[0]=speed=100/(PHYS_TICKRATE*3.6f);
    for(int k=0;k<60;k++)phys_drag_step(&m,&c,p,v,&h,&speed,1,0,0,0,NULL,NULL,NULL);
    assert(PHYS_KMH(speed)>100);
    float old=speed;phys_drag_step(&m,&c,p,v,&h,&speed,0,0,0,0,NULL,NULL,NULL);assert(speed<old);
    old=speed;phys_drag_step(&m,&c,p,v,&h,&speed,-1,0,0,0,NULL,NULL,NULL);assert(speed<old);
    PhysRideState airborne={0};old=speed;
    phys_drag_step(&m,&c,p,v,&h,&speed,1,0,0,0,NULL,NULL,&airborne);assert(speed==old);
    PhysDragConfig invalid=c;invalid.air_drag=NAN;old=p[0];
    assert(!phys_drag_config_valid(&invalid));phys_drag_step(&m,&invalid,p,v,&h,&speed,1,0,0,0,NULL,NULL,NULL);assert(p[0]==old);
    unsigned char bytes[16+0x890]={0};uint32_t tag=0x34600,size=8+0x890;
    memcpy(bytes,&tag,4);memcpy(bytes+4,&size,4);memset(bytes+8,0x11,8);
    strcpy((char *)bytes+16,"SYNTH");strcpy((char *)bytes+16+0x40,"CARS\\SYNTH\\GEOMETRY.BIN");
    float front=.3f,rear=.32f,drag=.0005f;a.rear_drive=1;
    memcpy(bytes+16+0x130,&front,4);memcpy(bytes+16+0x190,&rear,4);memcpy(bytes+16+0x370,&drag,4);
    PhysDragConfig parsed={0};assert(phys_drag_config_read(&parsed,&a,bytes,sizeof bytes,"SYNTH",0,0));assert(parsed.wheel_radius==rear && parsed.air_drag==drag);
    PhysDragConfig saved=parsed;assert(!phys_drag_config_read(&parsed,&a,bytes,10,"SYNTH",0,0));assert(!memcmp(&saved,&parsed,sizeof saved));
    printf("drag_physics_test: PASS (legacy %.2f km/h, dimensional %.2f km/h; high gear/coast/brake/airborne/parser/invalid)\n",before,after);
    return 0;
}

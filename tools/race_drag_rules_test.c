#include "race_rules.h"
#include "physics.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    /* 400 RPM window: cutoff 6620, midpoint 6810, late at 7020. */
    assert(rr_drag_grade(6620,7000,400,1,2)==RR_SHIFT_EARLY);
    assert(rr_drag_grade(6621,7000,400,1,2)==RR_SHIFT_GOOD);
    assert(rr_drag_grade(6810,7000,400,1,2)==RR_SHIFT_GOOD);
    assert(rr_drag_grade(6811,7000,400,1,2)==RR_SHIFT_PERFECT);
    assert(rr_drag_grade(7000,7000,400,1,2)==RR_SHIFT_PERFECT);
    assert(rr_drag_grade(7019,7000,400,1,2)==RR_SHIFT_PERFECT);
    assert(rr_drag_grade(7021,7000,400,1,2)==RR_SHIFT_LATE);
    assert(rr_drag_grade(NAN,7000,400,1,2)==RR_SHIFT_NONE);
    assert(rr_drag_grade(7000,7000,0,1,2)==RR_SHIFT_NONE);
    assert(rr_drag_grade(7000,7000,400,2,1)==RR_SHIFT_NONE);
    assert(rr_drag_grade(7000,7000,400,6,7)==RR_SHIFT_NONE);
    assert(rr_drag_grade_label(RR_SHIFT_PERFECT)==0x0598b065u);
    assert(rr_drag_failure(1,0,0)==RR_FAIL_ENGINE);
    assert(rr_drag_failure(0,9,.01f)==RR_FAIL_NONE);
    assert(rr_drag_failure(0,nextafterf(30,0),nextafterf(30,0))==RR_FAIL_NONE);
    assert(rr_drag_failure(0,30,0)==RR_FAIL_CRASH);
    assert(rr_drag_failure(0,0,30)==RR_FAIL_CRASH);
    assert(rr_drag_failure(1,40,40)==RR_FAIL_ENGINE);
    float heat=0;for(int k=0;k<60;k++)heat=rr_drag_heat(heat,7501,7500,1/60.f);
    assert(fabsf(heat-.45f)<1e-4f);assert(fabsf(rr_drag_heat(heat,7500,7500,1)-.35f)<1e-4f);
    for(int k=0;k<101;k++)heat=rr_drag_heat(heat,7501,7500,1/60.f);
    assert(heat==RR_DRAG_BLOWN_HEAT);
    assert(rr_drag_heat(0,7499,7500,10)==0);
    assert(rr_drag_heat(.4f,7501,7500,0)==.4f);
    assert(rr_drag_heat_power(.6f)==1 && fabsf(rr_drag_heat_power(.8f)-.625f)<1e-6f && fabsf(rr_drag_heat_power(1.1f)-.25f)<1e-6f);
    N2PhysicsAttr motor={.mass_tonnes=1,.idle_rpm=800,.redline_rpm=6500,.limiter_rpm=7200};
    motor.gearbox[0]=(N2GearboxAttr){.final_drive=4,.gear_count=2,.forward={3,2}};
    for(int k=0;k<9;k++)motor.torque[k]=.2f;
    PhysManual manual={.gear=1,.shift_point_rpm=6200,.shift_window_rpm=400};
    float speed=6200*6.283185307f*.3f/(PHYS_TICKRATE*60*3*4);
    phys_manual_step(&manual,&motor,0,0,.3f,speed,1,1,1/60.f);
    assert(manual.gear==2 && manual.shift_quality==RR_SHIFT_PERFECT && manual.feedback_seconds>0);
    for(int k=0;k<61;k++)phys_manual_step(&manual,&motor,0,0,.3f,speed,1,0,1/60.f);
    assert(manual.shift_quality==RR_SHIFT_NONE && manual.feedback_seconds==0);
    manual=(PhysManual){.gear=1};speed=7300*6.283185307f*.3f/(PHYS_TICKRATE*60*3*4);
    for(int k=0;k<150;k++)phys_manual_step(&manual,&motor,0,0,.3f,speed,1,0,1/60.f);
    assert(!manual.failed && manual.heat>1);
    for(int k=0;k<12;k++)phys_manual_step(&manual,&motor,0,0,.3f,speed,1,0,1/60.f);
    assert(manual.failed && manual.heat==RR_DRAG_BLOWN_HEAT);
    PhysManual launch={.gear=1,.boost_strength=1,.boost_seconds=.5f};
    phys_manual_step(&launch,&motor,0,0,.3f,speed,1,0,1/60.f);assert(launch.heat==0);
    assert(phys_manual_step(&manual,&motor,0,0,.3f,0,0,0,1)==0 && manual.failed);
    puts("race_drag_rules_test: PASS (shift windows/labels/over-rev/cooling/invalid)");
    return 0;
}

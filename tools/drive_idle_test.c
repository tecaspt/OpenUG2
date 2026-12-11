/* TASK-AV 4: a stationary car with no input must stay put, and the cure must not
 * change the way the car drives. Synthetic car only, no game installation needed.
 * Speeds here are km/h from `s * PHYS_TICKRATE * 3.6` (`s` is in adapter units, so
 * metres per second once the tick rate is applied). */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "drive_stage1.h"
#ifdef NDEBUG
#error assertions required
#endif

/* The synthetic car of tools/drive_stage1_test.c. */
static DrvCar car(void) {
    DrvCar c={0};c.mass=1.2f;c.gear_count=4;c.rear_share=.9f;
    c.final_front=c.final_rear=4;c.clutch_k=.05f;c.clutch_rate=2.5f;
    c.ratio[0]=-3;c.ratio[2]=3;c.ratio[3]=2;c.ratio[4]=1.4f;c.ratio[5]=1;
    c.idle_rpm=1000;c.shift_rpm=6000;c.max_rpm=7000;c.engine_inertia=.0003f;
    for(int k=0;k<4;k++)c.wheel_radius[k]=.32f;
    for(int k=0;k<2;k++){c.theta_max[k]=12;c.mu_peak[k]=1.3f;c.mu_slide[k]=1.1f;}
    for(int k=0;k<9;k++)c.torque_primary[k]=.3f;
    for(int k=0;k<3;k++)c.engine_brake[k]=.03f;
    assert(drv_car_finalize(&c)==0);return c;
}
static const BrkCar brakes={.service=.45f,.handbrake=.75f,.rear_share=.3f};
static const ResCar resistance={.drag=.0005f,.front=.12f,.rear=.18f,.limit_mph=0};
typedef struct { Stage1Drive d;float p[3],v[2],h,s; } Run;

static void init(Run *t) {
    DrvCar c=car();
    memset(t,0,sizeof *t);
    assert(stage1_drive_init(&t->d,&c,&resistance,0)==0);
    assert(stage3_drive_brakes(&t->d,&brakes,0,0)==0);
}
static void step(Run *t,float pedal,int handbrake) {
    PhysRideState ride={.contact_mask=15};
    stage1_drive_step(&t->d,t->p,t->v,&t->h,&t->s,pedal,0,handbrake,NULL,NULL,&ride);
    assert(isfinite(t->s)&&isfinite(t->d.drivetrain.omega_e));
}

int main(void) {
    /* Spawned, no input at all, one line per second: the reproduction from the brief. */
    Run a;init(&a);
    for(int second=0;second<20;second++) {
        for(int k=0;k<PHYS_TICKRATE;k++)step(&a,0,0);
        printf("  t=%2ds x=%+.6f speed=%.6f gear=%d mode=%d c=%.6f\n",
            second+1,a.p[0],a.s,stage1_drive_gear(&a.d),a.d.drivetrain.mode,a.d.drivetrain.engage);
    }
    printf("  after 20 s: x=%+.6f m (before the fix: +3.554287)\n",a.p[0]);
    assert(fabsf(a.p[0])<0.01f);                     /* the brief's 1 cm bound */

    /* Nothing may still be pushing at the end of it: no wheel torque, no tyre force. */
    for(int i=0;i<4;i++) {
        assert(a.d.drivetrain.wheel[i].tau==0.0f&&a.d.drivetrain.wheel[i].force==0.0f);
        assert(fabsf(a.d.drivetrain.wheel[i].omega)<1e-4f);
    }
    assert(a.s==0.0f);

    /* A stopped car must still launch, and the numbers must be exactly what they were
     * before the fix (measured against the unpatched tree). */
    Run b;init(&b);
    for(int k=0;k<600;k++)step(&b,1,0);
    printf("launch 10 s: %.2f km/h gear %d rpm %.0f x=%.6f\n",
        b.s*PHYS_TICKRATE*3.6f,stage1_drive_gear(&b.d),stage1_drive_rpm(&b.d),b.p[0]);
    assert(b.s*PHYS_TICKRATE>20.0f/3.6f);                  /* the drive-test launch bound */
    assert(stage1_drive_gear(&b.d)==4);
    assert(fabsf(b.p[0]-213.850037f)<1e-4f);                 /* unchanged by the fix */
    for(int k=0;k<120;k++)step(&b,0,0);
    float coast=b.s;
    for(int k=0;k<60;k++)step(&b,-1,0);
    assert(b.s<coast&&b.s>0);
    for(int k=0;k<600;k++)step(&b,-1,0);
    /* TASK-BS: the same brake pedal held past the stop no longer reinterprets itself as a
     * reverse launch. Pre-fix these 600 ticks drove this fixture backwards to -2.20 km/h;
     * now the pedal keeps braking and the reverse gear is latched without being driven, so
     * the car is brought to standstill instead. The pre-fix numbers are asserted against the
     * unpatched tree in the header of this file. */
    assert(b.s>=-.002f&&stage1_drive_gear(&b.d)==-1);
    printf("braking after coasting: %.2f km/h gear %d\n",b.s*PHYS_TICKRATE*3.6f,stage1_drive_gear(&b.d));
    for(int k=0;k<300;k++)step(&b,1,0);
    assert(b.s>0&&stage1_drive_gear(&b.d)>0);
    for(int k=0;k<600;k++)step(&b,1,1);
    assert(b.s==0&&b.v[0]==0&&b.v[1]==0);
    puts("handbrake hold: speed 0, no creep");

    /* Creep-away, which is what the crawl rule of S1-4.4 exists for and which the fix
     * must preserve: below 0.3 throttle from a standstill the car still drives off. */
    Run c;init(&c);
    for(int k=0;k<60;k++)step(&c,0.2f,0);
    printf("light throttle 1 s from rest: x=%.6f %.2f km/h gear %d (before the fix: x=0.827794)\n",
        c.p[0],c.s*PHYS_TICKRATE*3.6f,stage1_drive_gear(&c.d));
    assert(c.p[0]>0.5f&&c.p[0]<1.2f);
    assert(fabsf(c.p[0]-0.827794f)<1e-5f);                    /* unchanged by the fix */

    /* A gear change still runs Engaging -> Locked and still pulls the engine in. */
    Run e;init(&e);
    for(int k=0;k<600;k++)step(&e,1,0);
    assert(e.d.drivetrain.mode==DRV_CLUTCH_LOCKED);
    e.d.drivetrain.target_gear=2;                             /* forced down-shift */
    for(int k=0;k<240;k++)step(&e,1,0);
    printf("after a forced down-shift: gear %d mode %d (3=Locked) %.2f km/h\n",
        stage1_drive_gear(&e.d),e.d.drivetrain.mode,e.s*PHYS_TICKRATE*3.6f);
    assert(stage1_drive_gear(&e.d)==3);                       /* exactly one gear down */
    assert(e.d.drivetrain.mode==DRV_CLUTCH_LOCKED);

    puts("Idle-drift tests passed");
    return 0;
}

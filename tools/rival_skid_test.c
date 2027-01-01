#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stddef.h>
#include "rival_skid.h"

#define EQ(a,b) assert((a)==(b))
#define NEAR(a,b,e) assert(fabsf((a)-(b))<(e))

static RivalTyrePose pose(unsigned mask) {
    RivalTyrePose p={.speed=10,.forward=10,.contact_mask=mask};
    return p;
}

static void pairs_and_contact(void) {
    RivalSkid s={0}; RivalTyrePose p=pose(5); RivalSkidInput in={0};
    RivalSkidLevel out;
    /* FL and RL make side A. One contacting wheel creates one fifth of a
       full Q10 value, then the final two-side average halves it. */
    in.wheel[0].spin=10;
    out=rival_skid_step(&s,&p,&in,0,.02f);
    EQ(out.spin,102);
    p.contact_mask=4; in.wheel[0].spin=0; in.wheel[2].spin=10;
    s=(RivalSkid){0};
    RivalSkidLevel rear=rival_skid_step(&s,&p,&in,0,.02f);
    EQ(rear.spin,out.spin);
    /* Signed slip from the two left wheels cancels before the positive gate. */
    p.contact_mask=5;in.wheel[0].spin=10;in.wheel[2].spin=-10;
    s=(RivalSkid){0};EQ(rival_skid_step(&s,&p,&in,0,.02f).spin,0);
    /* Front right and rear right are side B. Airborne wheel input is ignored. */
    p.contact_mask=8;in=(RivalSkidInput){0};in.wheel[3].spin=10;
    s=(RivalSkid){0};assert(rival_skid_step(&s,&p,&in,0,.02f).spin>100);
    p.contact_mask=0; s=(RivalSkid){0};
    EQ(rival_skid_step(&s,&p,&in,0,.02f).spin,0);
    EQ(s.side[0].time,0);EQ(s.side[1].time,0);
}

static void five_sample_spin(void) {
    RivalSkid s={0}; RivalTyrePose p=pose(1); RivalSkidInput in={0};
    in.wheel[0].spin=20;
    for(int i=1;i<=5;i++)
        EQ(rival_skid_step(&s,&p,&in,0,.02f).spin,1024*i/5/2);
    in.wheel[0].spin=0;
    for(int i=4;i>=0;i--)
        EQ(rival_skid_step(&s,&p,&in,0,.02f).spin,1024*i/5/2);
}

static void body_and_corners(void) {
    RivalSkid s={0}; RivalTyrePose p=pose(15); RivalSkidInput in={0};
    p.angle=.4f;
    int road=rival_skid_step(&s,&p,&in,0,.02f).limit;
    s=(RivalSkid){0};int drift=rival_skid_step(&s,&p,&in,1,.02f).limit;
    EQ(road,230);
    EQ(drift,445);

    /* Positive angle gives B the full body term. Only B has enough grip to
       engage its corner term after four 50 ms updates. */
    s=(RivalSkid){0};p.angle=.5f;in.lateral=1;
    in.wheel[1].use=in.wheel[3].use=1;
    RivalSkidLevel q={0};
    for(int i=0;i<3;i++)q=rival_skid_step(&s,&p,&in,0,.049f);
    EQ(s.side[0].corner,0);EQ(s.side[1].corner,0);
    q=rival_skid_step(&s,&p,&in,0,.049f);
    EQ(s.side[0].corner,0);EQ(s.side[1].corner,20);
    EQ(q.limit,316);
    p.angle=-.5f;s=(RivalSkid){0};in.wheel[1].use=in.wheel[3].use=0;
    in.wheel[0].use=in.wheel[2].use=1;
    for(int i=0;i<4;i++)q=rival_skid_step(&s,&p,&in,0,.049f);
    EQ(s.side[0].corner,20);EQ(s.side[1].corner,0);
    EQ(q.limit,316);

    /* Forward speed below 1 m/s closes only the body-angle source. */
    s=(RivalSkid){0};p=pose(0);p.speed=0;p.forward=.99f;p.angle=.5f;
    EQ(rival_skid_step(&s,&p,&in,0,.02f).limit,0);
}

static void hold_and_reset(void) {
    RivalSkidSide road={0}, drift={0};
    for(int i=0;i<3;i++)EQ(rival_skid_hold(&road,10,.6f,.04f,0),0);
    EQ(road.time,0);
    for(int i=0;i<3;i++)EQ(rival_skid_hold(&road,10,.8f,.049f,0),0);
    assert(rival_skid_hold(&road,10,.8f,.049f,0)>0);
    assert(rival_skid_hold(&road,.5f,.8f,.05f,0)==0);
    EQ(road.time,0);
    for(int i=0;i<4;i++)EQ(rival_skid_hold(&drift,10,.5f,.029f,1),0);
    EQ(drift.time,0);
    for(int i=0;i<4;i++)EQ(rival_skid_hold(&drift,10,1,.029f,1),0);
    assert(rival_skid_hold(&drift,10,1,.029f,1)>0);
    assert(rival_skid_hold(&drift,10,0,.04f,1)==0);
    EQ(drift.time,0);
}

static void braking_and_drag(void) {
    RivalSkid s={0};RivalTyrePose p=pose(1);RivalSkidInput in={0};
    in.wheel[0].use=1;in.lateral=1;in.braking=1;in.pedal=.150f;
    /* Pedal threshold is strict. The signed slip history advances while the
       pedal is closed and becomes audible on the first update above it. */
    in.wheel[0].spin=-1;in.wheel[0].side=10;
    EQ(rival_skid_step(&s,&p,&in,0,.05f).drag,0);
    in.wheel[0].spin=0;in.wheel[0].side=0;in.pedal=.1501f;
    int drag=rival_skid_step(&s,&p,&in,0,.05f).drag;
    EQ(drag,35);

    /* With active grip hold, forward braking slews the brake contribution up.
       Releasing the pedal feeds a zero target and slews the state down. */
    s=(RivalSkid){0};p=pose(1);in=(RivalSkidInput){0};
    in.wheel[0].use=1;in.lateral=1;in.braking=1;in.pedal=.16f;
    for(int i=0;i<4;i++)(void)rival_skid_step(&s,&p,&in,0,.049f);
    EQ(s.side[0].brake,35);
    assert(rival_skid_step(&s,&p,&in,0,.05f).drag>0);
    in.pedal=.15f;
    int before=s.side[0].brake;
    (void)rival_skid_step(&s,&p,&in,0,.05f);
    assert(s.side[0].brake<before);

    /* Drift scales and quantizes drag at its own rate. */
    s=(RivalSkid){0};p=pose(1);in=(RivalSkidInput){0};
    in.wheel[0].spin=-1;in.wheel[0].side=10;in.pedal=.2f;
    int road=rival_skid_step(&s,&p,&in,0,.02f).drag;
    s=(RivalSkid){0};int drift=rival_skid_step(&s,&p,&in,1,.02f).drag;
    assert(road>drift && drift>0);
}

static void inert_updates(void) {
    RivalSkid s={0}; RivalTyrePose p=pose(15);RivalSkidInput in={0};
    s.next=3;s.side[0].spin[1]=7;s.side[0].time=.4f;
    RivalSkid before=s;
    RivalSkidLevel out=rival_skid_step(&s,&p,&in,0,0);
    EQ(out.spin,0);EQ(out.limit,0);EQ(out.drag,0);
    EQ(s.next,before.next);NEAR(s.side[0].time,before.side[0].time,1e-6f);
    assert(s.side[0].spin[1]==before.side[0].spin[1]);
    out=rival_skid_step(&s,&p,&in,0,NAN);
    EQ(out.spin,0);EQ(s.next,before.next);
    EQ(rival_skid_step(NULL,&p,&in,0,.02f).spin,0);
    EQ(rival_skid_step(&s,NULL,&in,0,.02f).limit,0);
    EQ(rival_skid_step(&s,&p,NULL,0,.02f).drag,0);
}

static void heavy_tunes(void) {
    RivalTyrePose p=pose(15); RivalSkidInput in={0}; RivalSkid s={0};
    /* Public step keeps heavy road onset, saturation and peak separate from
       the ordinary road tune. */
    p.angle=.2f;
    int normal=rival_skid_step(&s,&p,&in,TYRE_TUNE_ROAD,.02f).limit;
    s=(RivalSkid){0};
    int heavy=rival_skid_step(&s,&p,&in,TYRE_TUNE_ROAD_HEAVY,.02f).limit;
    assert(heavy>normal);
    p.angle=.7f;s=(RivalSkid){0};
    normal=rival_skid_step(&s,&p,&in,TYRE_TUNE_ROAD,.02f).limit;
    s=(RivalSkid){0};
    heavy=rival_skid_step(&s,&p,&in,TYRE_TUNE_ROAD_HEAVY,.02f).limit;
    assert(heavy>normal);

    /* Heavy and ordinary road differ in wheelspin onset. Drift heavy shares
       Drift's wheelspin calibration while its body term has an earlier ramp. */
    p=pose(1);in.wheel[0].spin=.75f;s=(RivalSkid){0};
    EQ(rival_skid_step(&s,&p,&in,TYRE_TUNE_ROAD_HEAVY,.02f).spin,0);
    s=(RivalSkid){0};
    assert(rival_skid_step(&s,&p,&in,TYRE_TUNE_ROAD,.02f).spin>0);
    in.wheel[0].spin=10;s=(RivalSkid){0};
    normal=rival_skid_step(&s,&p,&in,TYRE_TUNE_ROAD,.02f).spin;
    s=(RivalSkid){0};heavy=rival_skid_step(&s,&p,&in,TYRE_TUNE_ROAD_HEAVY,.02f).spin;
    assert(heavy<normal && heavy>0);
    in.wheel[0].spin=13;
    for(int i=0;i<5;i++)heavy=rival_skid_step(&s,&p,&in,TYRE_TUNE_ROAD_HEAVY,.02f).spin;
    EQ(heavy,512);
    s=(RivalSkid){0};
    heavy=rival_skid_step(&s,&p,&in,TYRE_TUNE_DRIFT_HEAVY,.02f).spin;
    s=(RivalSkid){0};
    normal=rival_skid_step(&s,&p,&in,TYRE_TUNE_DRIFT,.02f).spin;
    assert(normal==heavy && heavy>0);
    p.angle=.26f;in=(RivalSkidInput){0};s=(RivalSkid){0};
    normal=rival_skid_step(&s,&p,&in,TYRE_TUNE_DRIFT,.02f).limit;
    s=(RivalSkid){0};heavy=rival_skid_step(&s,&p,&in,TYRE_TUNE_DRIFT_HEAVY,.02f).limit;
    assert(heavy>normal);

    p=pose(1);in=(RivalSkidInput){0};in.wheel[0].use=1;
    in.lateral=1;in.braking=1;in.pedal=.2f;s=(RivalSkid){0};
    (void)rival_skid_step(&s,&p,&in,TYRE_TUNE_DRIFT_HEAVY,.13f);
    EQ(s.side[0].corner,20);EQ(s.side[0].brake,30);
    s=(RivalSkid){0};
    (void)rival_skid_step(&s,&p,&in,TYRE_TUNE_DRIFT,.13f);
    EQ(s.side[0].corner,23);EQ(s.side[0].brake,30);
    s.side[0].corner=80;s.side[0].brake=100;
    in.wheel[0].use=0;in.pedal=0;
    (void)rival_skid_step(&s,&p,&in,TYRE_TUNE_DRIFT_HEAVY,.02f);
    EQ(s.side[0].corner,20);EQ(s.side[0].brake,61);

    /* The heavy road drag response uses its distinct scale, and still obeys
       the same strict pedal gate. */
    p=pose(1);in=(RivalSkidInput){0};in.wheel[0].spin=-1;
    in.wheel[0].side=5;in.pedal=.15f;s=(RivalSkid){0};
    EQ(rival_skid_step(&s,&p,&in,TYRE_TUNE_ROAD_HEAVY,.02f).drag,0);
    in.pedal=.151f;
    heavy=rival_skid_step(&s,&p,&in,TYRE_TUNE_ROAD_HEAVY,.02f).drag;
    s=(RivalSkid){0};in.pedal=.15f;
    EQ(rival_skid_step(&s,&p,&in,TYRE_TUNE_ROAD,.02f).drag,0);
    in.pedal=.151f;
    normal=rival_skid_step(&s,&p,&in,TYRE_TUNE_ROAD,.02f).drag;
    assert(heavy>normal && normal>0);

    /* Distinct heavy rise/fall limits are visible through side state. */
    p=pose(1);in=(RivalSkidInput){0};in.wheel[0].use=1;
    in.lateral=1;in.braking=1;in.pedal=.2f;s=(RivalSkid){0};
    for(int i=0;i<4;i++)(void)rival_skid_step(&s,&p,&in,TYRE_TUNE_ROAD_HEAVY,.049f);
    EQ(s.side[0].corner,30);EQ(s.side[0].brake,40);
    s.side[0].corner=80;
    in.wheel[0].use=0;in.pedal=.15f;
    (void)rival_skid_step(&s,&p,&in,TYRE_TUNE_ROAD_HEAVY,.02f);
    EQ(s.side[0].corner,30);EQ(s.side[0].brake,1);
}

int main(void) {
    pairs_and_contact();
    five_sample_spin();
    body_and_corners();
    hold_and_reset();
    braking_and_drag();
    inert_updates();
    heavy_tunes();
    return 0;
}

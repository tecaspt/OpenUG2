#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "pass_control.h"

static void starts_and_bands(void) {
    PassSequence sequence={0};
    PassSlot slot={0};
    pass_tick(&sequence,&slot,2.999,1,1,20);
    assert(slot.event==0 && sequence.next==0);
    pass_tick(&sequence,&slot,3.0,1,1,20);
    assert(slot.event==9 && sequence.next==1 && slot.started==3.0);
    /* Active events keep running outside the launch range and while muted. */
    pass_tick(&sequence,&slot,3.02,0,100,20);
    assert(slot.event==9 && sequence.next==1 && slot.started==3.0);
    pass_tick(&sequence,&slot,6.0,1,1,20);
    assert(slot.event==9);
    pass_detach(&slot);
    assert(slot.event==0 && slot.started==3.0);
    pass_tick(&sequence,&slot,6.0,1,1,20);
    assert(slot.event==10 && sequence.next==2);
    pass_detach(&slot);

    /* Adjacent starts share one six-step phase and use measured speed bands. */
    const float speed[]={30.117f,30.119f,45.235f,45.237f};
    const int band[]={0,1,1,2};
    for (unsigned i=0;i<4;i++) {
        PassSlot v={0};
        pass_tick(&sequence,&v,9.0+i*3.0,1,4.0f, speed[i]);
        assert(v.event==9+band[i]*6+(int)((sequence.next+5)%6));
        assert(sequence.next==(unsigned)((3+i)%6));
        pass_detach(&v);
    }
}

static void gates_and_lifecycle(void) {
    PassSequence sequence={0};
    PassSlot a={0},b={0};
    pass_tick(&sequence,&a,3,0,1,16);
    pass_tick(&sequence,&a,3,1,5,16);
    pass_tick(&sequence,&b,3,1,4.999f,16);
    assert(a.event==0 && b.event==9 && sequence.next==1);
    /* A second slot can start on the same update with the next variant. */
    pass_tick(&sequence,&a,3,1,4.999f,16);
    assert(a.event==10 && b.event==9 && sequence.next==2);
    pass_tick(&sequence,&b,3.02,0,NAN,15.001f);
    assert(b.event==9);
    pass_tick(&sequence,&b,3.04,1,2,15);
    assert(b.event==0 && b.started==3.0);
    /* The three-second cooldown is retained through detach and equality is eligible. */
    pass_tick(&sequence,&b,5.999,1,2,16);
    assert(b.event==0);
    pass_tick(&sequence,&b,6.0,1,2,16);
    assert(b.event==11 && sequence.next==3);

    pass_detach(&a);
    pass_detach(&b);
    assert(a.event==0 && b.event==0 && a.started==3 && b.started==6);
}

static void relative_velocity(void) {
    TrafficCar car={.velocity={-12,9}};
    TrafficLocal local={.velocity={3,5,1000}};
    assert(fabsf(pass_relative(&car,&local)-sqrtf(15*15+4*4))<1e-5f);
    assert(pass_relative(NULL,&local)==0);
    assert(pass_relative(&car,NULL)==0);
    car.velocity[0]=NAN;
    assert(!isfinite(pass_relative(&car,&local)));
}

static void malformed_inputs(void) {
    PassSequence sequence={0};
    PassSlot slot={0};
    pass_tick(NULL,&slot,3,1,1,20);
    pass_tick(&sequence,NULL,3,1,1,20);
    assert(slot.event==0 && sequence.next==0);
    pass_tick(&sequence,&slot,NAN,1,1,20);
    pass_tick(&sequence,&slot,3,1,NAN,20);
    pass_tick(&sequence,&slot,3,1,-1,20);
    pass_tick(&sequence,&slot,3,1,1,NAN);
    pass_tick(&sequence,&slot,3,1,1,INFINITY);
    assert(slot.event==0 && sequence.next==0);
    pass_tick(&sequence,&slot,3,1,0,16);
    assert(slot.event==9);
    pass_tick(&sequence,&slot,3.02,1,1,NAN);
    assert(slot.event==0 && slot.started==3);
    pass_detach(NULL);
}

int main(void) {
    starts_and_bands();
    gates_and_lifecycle();
    relative_velocity();
    malformed_inputs();
    puts("pass control tests passed");
    return 0;
}

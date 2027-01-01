#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "hydraulic_driver.h"

typedef struct {
    HydraulicDriver driver;
    HydraulicControl state;
    HydraulicBindings action;
    int status[4],level,blocked;
    float speed,steer,pedal;
    int handbrake,button;
} Fixture;

static void tick(Fixture *t) {
    t->pedal=(float)t->action.throttle-t->action.brake;
    t->steer=(float)t->action.left-t->action.right;
    t->handbrake=t->button;
    hydraulic_driver_tick(&t->driver,&t->state,&t->action,t->level,t->blocked,
        t->speed,1.0f/60,t->status,&t->pedal,&t->steer,&t->handbrake);
}
static void setup(Fixture *t,int level) {
    *t=(Fixture){.level=level,.action={.combined=128,.steering=128}};
    tick(t);
}
static void hold(Fixture *t,int pressure) {
    if (pressure) t->action.pressure=1;
    else t->action.bounce=1;
    for (int i=0;i<14;i++) {
        tick(t);
        assert(!t->state.button.mode);
    }
    tick(t);
}
static void pressure(void) {
    Fixture t;setup(&t,2);
    hold(&t,1);
    assert(t.state.button.mode==1 && t.state.enabled);
    t.action.throttle=1;
    tick(&t);
    float *out=t.state.extension.extension;
    assert(out[0]==1 && out[1]==1 && !out[2] && !out[3]);
    assert(!t.pedal);
    t.status[0]=t.status[1]=1;
    tick(&t);
    assert(out[0]==1 && out[1]==1);
    t.action.throttle=0;tick(&t);
    t.action.throttle=1;tick(&t);
    assert(!out[0] && !out[1]);
    t.action.throttle=0;tick(&t);
    t.action.right=1;tick(&t);
    assert(!t.steer && !out[0] && out[1]==1 && out[2]==1 && !out[3]);
    t.action.pressure=0;tick(&t);
    assert(!t.state.button.mode && t.steer==-1 && out[1]==1 && out[2]==1);
    t.speed=14;tick(&t);
    assert(!t.state.enabled && !out[1] && !out[2]);
    t.speed=0;tick(&t);
    assert(t.state.enabled && !out[1]);
    setup(&t,1);hold(&t,1);
    t.action.left=1;tick(&t);
    assert(!t.steer && !out[0] && !out[3]);
    t.action.brake=1;tick(&t);
    assert(!out[0] && !out[1] && out[2]==1 && out[3]==1 && !t.pedal);
}

static void bounce(void) {
    Fixture t;setup(&t,1);hold(&t,0);
    float *out=t.state.bounce.bounce;
    assert(t.state.button.mode==2);
    t.action.left=1;tick(&t);
    assert(!t.steer && out[0]==1 && out[3]==1 && !out[1] && !out[2]);
    t.action.brake=1;tick(&t);
    assert(!out[0] && !out[1] && out[2]==127/128.f && out[3]==out[2] && !t.pedal);
    t.action.throttle=1;tick(&t);
    assert(out[0]==1 && out[3]==1 && !out[1] && !out[2]);
    t.action.combined=25;tick(&t);
    assert(out[0]==103/128.f && out[1]==out[0] && !out[2] && !out[3]);
    t.action.combined=26;tick(&t);
    assert(out[0]==1 && out[3]==1);
    t.action.left=0;tick(&t);
    assert(!out[0] && !out[1] && !out[2] && !out[3]);
    t.action.throttle=t.action.brake=0;tick(&t);
    t.action.bounce=0;tick(&t);
    assert(!t.state.button.mode);
}

static void gates(void) {
    Fixture t;setup(&t,0);
    hold(&t,0);t.action.left=t.action.throttle=1;tick(&t);
    assert(!t.state.button.mode && t.steer==1 && t.pedal==1);
    setup(&t,1);t.blocked=1;tick(&t);hold(&t,0);
    assert(!t.state.enabled && !t.state.button.mode);
    setup(&t,1);t.speed=5;hold(&t,1);
    assert(t.state.enabled && !t.state.button.mode && !t.state.button.started);
    t.action.pressure=0;tick(&t);
    t.speed=4;hold(&t,1);
    assert(t.state.button.mode==1);
    t.action.throttle=1;tick(&t);
    assert(!t.pedal);
    t.action.pressure=0;tick(&t);
    assert(!t.state.button.mode && !t.pedal);
    t.action.throttle=0;tick(&t);
    t.action.throttle=1;tick(&t);
    assert(t.pedal==1);
    t.level=0;tick(&t);
    assert(!t.state.enabled && !t.state.extension.extension[0]);
}

static void pedal_changes(void) {
    Fixture t;setup(&t,2);
    t.action.throttle=1;
    t.button=1;tick(&t);
    hold(&t,1);
    /* Unchanged controls keep the value from before the mode switch. */
    tick(&t);
    assert(t.pedal==1 && t.handbrake==1);
    t.action.throttle=t.button=0;tick(&t);
    t.action.brake=t.button=1;tick(&t);
    assert(!t.pedal && !t.handbrake);
    t.action.pressure=0;tick(&t);
    tick(&t);
    assert(!t.pedal && !t.handbrake);
    t.action.brake=t.button=0;tick(&t);
    t.action.brake=t.button=1;tick(&t);
    assert(t.pedal==-1 && t.handbrake==1);
}

static void delivery_order(void) {
    /* A new receiver evaluates eligibility after its first input dispatch. */
    Fixture t={.level=1,.action={.bounce=1,.combined=128,.steering=128}};
    for (int i=0;i<16;i++) tick(&t);
    assert(t.state.enabled && !t.state.button.pressed && !t.state.button.mode);
    t.action.bounce=0;tick(&t);hold(&t,0);
    t.action.throttle=1;tick(&t);
    assert(t.state.bounce.bounce[0]==1);
    /* 0x407917 clears the button only. Releasing both inputs on the
     * same tick skips the mode-2 rewrite of the last wheel requests. */
    t.action.bounce=t.action.throttle=0;tick(&t);
    assert(!t.state.button.mode && t.state.bounce.bounce[0]==1);
    t.speed=14;tick(&t);
    assert(!t.state.enabled && !t.state.bounce.bounce[0]);
}

static void retained(void) {
    HydraulicDriver d={0};
    const float h=1.0f/60;
    hydraulic_contact_end(&d,0,h);
    assert(!d.held && hydraulic_clock_step(h)==67);
    for (int i=0;i<2;i++) {
        hydraulic_contact_end(&d,1,h);
        for (int j=0;j<17;j++) hydraulic_contact_end(&d,0,h);
        assert(d.held);
    }
    hydraulic_contact_end(&d,0,h);
    assert(!d.held);
}
int main(void) {
    pressure();bounce();gates();pedal_changes();delivery_order();retained();
    puts("hydraulic driver tests passed");
    return 0;
}

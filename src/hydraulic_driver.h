/* Connect one local driver's bound actions to the hydraulic event receiver.
 * The vehicle owns the clock, held keys and contact history. */
#ifndef OPENUG2_HYDRAULIC_DRIVER_H
#define OPENUG2_HYDRAULIC_DRIVER_H
#include "hydraulic_input.h"
#include "race_rules.h"

typedef struct {
    uint8_t bounce, pressure, throttle, brake, left, right;
    uint8_t combined, steering;
} HydraulicBindings;

typedef struct {
    HydraulicBindings last;
    uint32_t now;
    int level;
    int quiet_ticks, held;
    float pedal;
    int handbrake, block_pedal, block_handbrake;
} HydraulicDriver;

static inline uint8_t hydraulic_digital_axis(int first,int second) {
    return (first!=0)==(second!=0) ? 128 : first ? 0 : 255;
}

static inline void hydraulic_direction(HydraulicControl *state, unsigned id,
                                        uint8_t value,uint8_t old,int level,uint32_t now) {
    if (value==old) return;
    /* The two listeners share a direction but have separate level gates. */
    hydraulic_control_event(state,id,value,level,now);
    hydraulic_control_event(state,id+5,value,level,now);
}

static inline int hydraulic_clock_step(float dt) {
    return (int)(dt*4000.0+.5);
}

/* The solver needs to know whether any collision event is still held.
 * For the normal expiry rule the newest contact determines that predicate.
 * Use actual contacts, including a resting pair with no impact sound. */
static inline void hydraulic_contact_end(HydraulicDriver *d,int contact,float dt) {
    if (contact) {
        d->quiet_ticks=0;
        d->held=1;
    } else if (d->held) {
        d->quiet_ticks+=hydraulic_clock_step(dt);
        d->held=rr_drift_collision_event_active(d->quiet_ticks);
    }
}

/* One call per advancing driving tick, with the previous exported body
 * speed and wheel statuses. Digital axes precede the analog listeners. */
static inline void hydraulic_driver_tick(HydraulicDriver *d,HydraulicControl *c,
        const HydraulicBindings *in,int level,int blocked,float speed,float dt,
        const int status[4],float *pedal,float *steer,int *handbrake) {
    if (level!=d->level) {
        *d=(HydraulicDriver){.now=4000,.level=level,.last={.combined=128,.steering=128}};
        *c=(HydraulicControl){0};
    }
    if (!level) return;
    const HydraulicBindings *old=&d->last;
    /* Pedal and handbrake callbacks read the mode before the end-of-tick
     * button update. A suppressed value stays cleared until another change. */
    if (*pedal!=d->pedal || in->throttle!=old->throttle || in->brake!=old->brake ||
        in->combined!=old->combined) d->block_pedal=c->button.mode!=0;
    if (*handbrake!=d->handbrake) d->block_handbrake=c->button.mode!=0;
    d->pedal=*pedal;
    d->handbrake=*handbrake;
    if (d->block_pedal) *pedal=0;
    if (d->block_handbrake) *handbrake=0;

    if (in->bounce!=old->bounce) hydraulic_control_event(c,0xa5,in->bounce,level,d->now);
    if (in->pressure!=old->pressure) hydraulic_control_event(c,0xaa,in->pressure,level,d->now);
    hydraulic_direction(c,0xa6,hydraulic_digital_axis(in->throttle,in->brake),
                        hydraulic_digital_axis(old->throttle,old->brake),level,d->now);
    hydraulic_direction(c,0xa7,hydraulic_digital_axis(in->left,in->right),
                        hydraulic_digital_axis(old->left,old->right),level,d->now);
    hydraulic_direction(c,0xa8,in->combined,old->combined,level,d->now);
    hydraulic_direction(c,0xa9,in->steering,old->steering,level,d->now);
    if (c->button.mode) *steer=0;
    hydraulic_control_update(c,hydraulic_input_enabled(speed,0,1,blocked),d->now,
        hydraulic_input_enabled(speed,1,1,blocked),status);
    d->last=*in;
    d->now+=(uint32_t)hydraulic_clock_step(dt);
}
#endif

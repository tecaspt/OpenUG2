#ifndef OPENUG2_HYDRAULIC_CONTROLS_H
#define OPENUG2_HYDRAULIC_CONTROLS_H
#include "controls_sdl.h"
#include "hydraulic_pad.h"
#include "hydraulic_driver.h"

static inline HydraulicBindings hydraulic_bindings(const CxInput *c,const Uint8 *keys,uint32_t mask) {
    HydraulicBindings b={0}; HydraulicPad p=hydraulic_pad_init();
    b.bounce=cx_action_down_src(c,keys,CB_ACT_HYD_BOUNCE,mask);
    b.pressure=cx_action_down_src(c,keys,CB_ACT_HYD_PRESSURE,mask);
    b.throttle=cx_action_down_src(c,keys,CB_ACT_THROTTLE,mask);
    b.brake=cx_action_down_src(c,keys,CB_ACT_BRAKE,mask);
    b.left=cx_action_down_src(c,keys,CB_ACT_STEER_LEFT,mask);
    b.right=cx_action_down_src(c,keys,CB_ACT_STEER_RIGHT,mask);
    for (int i=0;i<CB_MAX_PADS;i++) if ((mask & CX_SRC_PAD(i)) && c->b.pad[i].present && c->joy[i]) {
        CbPadSample sample; cx_sample(c,i,&sample);
        hydraulic_pad_add(&p,&c->b.pad[i].dev,&sample);
    }
    b.steering=p.steering; b.combined=p.combined; return b;
}
/* The unbound right-stick fallback opens messages during career driving. */
static inline int hydraulic_r3_bound(const CxInput *c,uint32_t source) {
    if (!c) return 0;
    for (int i=0;i<CB_MAX_PADS;i++) if ((source & CX_SRC_PAD(i)) && c->b.pad[i].present && c->b.pad[i].info.std) {
        int slot=c->b.pad[i].info.std_ctl[CB_STD_R3];
        if (slot>=0 && slot<CB_BIND_BUTTONS+4*CB_BIND_POVS && (c->b.pad[i].dev.binding[slot]==CB_ACT_HYD_PRESSURE ||
                                  c->b.pad[i].dev.binding[slot]==CB_ACT_HYD_BOUNCE)) return 1;
    }
    return 0;
}
#endif

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "hydraulic_pad.h"
#include "hydraulic_driver.h"

static void pad_tests(void) {
    StInputDevice d={0}; CbPadSample s={0};
    HydraulicPad p=hydraulic_pad_init();
    assert(p.steering==128 && p.combined==128);
    d.assigned[CB_ROLE_THROTTLE]=d.assigned[CB_ROLE_BRAKE]=1;
    s.axis[1]=32767; s.axis[2]=-32768;
    hydraulic_pad_add(&p,&d,&s);
    assert(p.steering==128 && p.combined==128);
    d.assigned[CB_ROLE_STEER]=1; d.dir[CB_ROLE_STEER]=1;
    s.axis[0]=32767; hydraulic_pad_add(&p,&d,&s); assert(p.steering==254);
    p=hydraulic_pad_init(); s.axis[0]=-32768;
    hydraulic_pad_add(&p,&d,&s); assert(p.steering==2);
    p=hydraulic_pad_init(); d.dir[CB_ROLE_STEER]=-1;
    hydraulic_pad_add(&p,&d,&s); assert(p.steering==254);
    p=hydraulic_pad_init(); s.axis[0]=32767;
    hydraulic_pad_add(&p,&d,&s); assert(p.steering==2);
    d.assigned[CB_ROLE_COMBINED]=1; d.dir[CB_ROLE_COMBINED]=1;
    d.axis[CB_ROLE_COMBINED]=4; p=hydraulic_pad_init();
    hydraulic_pad_add(&p,&d,&s); assert(p.combined==128);
    d.combined_mode=1; hydraulic_pad_add(&p,&d,&s); assert(p.combined==253);
    p=hydraulic_pad_init(); s.axis[1]=-32768;
    hydraulic_pad_add(&p,&d,&s); assert(p.combined==1);
    p=hydraulic_pad_init(); d.dir[CB_ROLE_COMBINED]=-1;
    hydraulic_pad_add(&p,&d,&s); assert(p.combined==253);
    p=hydraulic_pad_init(); s.axis[1]=0;
    hydraulic_pad_add(&p,&d,&s); assert(p.combined==127);
    p=hydraulic_pad_init(); d.assigned[CB_ROLE_STEER]=0;
    d.axis[CB_ROLE_COMBINED]=1; hydraulic_pad_add(&p,&d,&s); assert(p.combined==128);
    d.axis[CB_ROLE_COMBINED]=4*CB_AXIS_COUNT; hydraulic_pad_add(&p,&d,&s); assert(p.combined==128);
    d.axis[CB_ROLE_COMBINED]=-4; hydraulic_pad_add(&p,&d,&s); assert(p.combined==128);
    d.axis[CB_ROLE_COMBINED]=4; d.dir[CB_ROLE_COMBINED]=0;
    hydraulic_pad_add(&p,&d,&s); assert(p.combined==128);
    d.dir[CB_ROLE_COMBINED]=1; s.axis[1]=32768;
    hydraulic_pad_add(&p,&d,&s); assert(p.combined==128);
    d.assigned[CB_ROLE_COMBINED]=0; d.assigned[CB_ROLE_STEER]=1;
    d.dir[CB_ROLE_STEER]=1; s.axis[0]=32767;
    hydraulic_pad_add(&p,&d,&s); assert(p.steering==254);
    s.axis[0]=-32768; hydraulic_pad_add(&p,&d,&s); assert(p.steering==254);
    p=hydraulic_pad_init(); s.axis[0]=1000; hydraulic_pad_add(&p,&d,&s);
    int previous=p.steering; s.axis[0]=32767; hydraulic_pad_add(&p,&d,&s);
    assert(previous<254 && p.steering==254);
}

static void digital_tests(void) {
    /* The same polarity applies to throttle/brake and left/right listeners. */
    assert(hydraulic_digital_axis(0,0)==128);
    assert(hydraulic_digital_axis(1,0)==0);
    assert(hydraulic_digital_axis(0,1)==255);
    assert(hydraulic_digital_axis(1,1)==128);
}
int main(void) { pad_tests(); digital_tests(); puts("hydraulic pad tests passed"); return 0; }

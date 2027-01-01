/* Raw assigned pad axes for hydraulic controls. */
#ifndef OPENUG2_HYDRAULIC_PAD_H
#define OPENUG2_HYDRAULIC_PAD_H
#include "controls_bind.h"

typedef struct { uint8_t steering, combined; } HydraulicPad;
static inline HydraulicPad hydraulic_pad_init(void) {
    HydraulicPad p={128,128}; return p;
}
static inline void hydraulic_pad_add(HydraulicPad *out,const StInputDevice *d,
                                     const CbPadSample *sample) {
    if (!out || !d || !sample) return;
    for (int k=0;k<2;k++) {
        int role=k?CB_ROLE_COMBINED:CB_ROLE_STEER, offset=d->axis[role], direction=d->dir[role];
        if ((k && !d->combined_mode) || !d->assigned[role] || offset<0 ||
            offset%4 || offset/4>=CB_AXIS_COUNT || (direction!=1 && direction!=-1)) continue;
        int raw=sample->axis[offset/4];
        if (raw< -32768 || raw>32767) continue;
        /* Host conversion from signed SDL endpoints to DirectInput's -10000..10000. */
        int mag=raw<0?-raw:raw, divisor=raw<0?32768:32767;
        int x=(mag*10000+divisor/2)/divisor;
        if (raw<0) x=-x;
        /* Multiply the single-precision scale without rounding back to float
         * before truncation. Full travel gives 126 steps on either side. */
        int value=(k?127:128)+(int)((double)0.0127f*(x*direction));
        uint8_t *current=k?&out->combined:&out->steering;
        int before=(int)*current-128, after=value-128;
        if (before<0) before=-before;
        if (after<0) after=-after;
        if (after>before) *current=(uint8_t)value;
    }
}
#endif

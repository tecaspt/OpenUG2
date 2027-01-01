/* Driver boundary of an advancing local body tick. The sound host samples
 * the resulting wheel statuses after the wall and vehicle corrections. */
#ifndef OPENUG2_HYDRAULIC_DRIVE_H
#define OPENUG2_HYDRAULIC_DRIVE_H
#include "drive_stage1.h"

static inline int hydraulic_drive_begin(Stage1Drive *s,const HydraulicBindings *in,
        int level,int blocked,float *pedal,float *steer,int *handbrake) {
    int changed=s->hydraulic_driver.level!=level;
    if (changed) {
        s->hydraulics=(HydraulicMotion){0};
        s->hydraulic_events=0;
    }
    hydraulic_driver_tick(&s->hydraulic_driver,&s->hydraulic_input,in,level,blocked,
        s->contacts.exported_speed,1.0f/PHYS_TICKRATE,s->hydraulics.status,pedal,steer,handbrake);
    return changed;
}

static inline void hydraulic_drive_end(Stage1Drive *s,int touched) {
    hydraulic_contact_end(&s->hydraulic_driver,touched,1.0f/PHYS_TICKRATE);
    /* Only the sign of the retained count enters the valve update. */
    s->hydraulic_events=(int8_t)s->hydraulic_driver.held;
}
#endif

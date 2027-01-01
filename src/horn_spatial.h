/* Position, level and pitch of a single horn event. */
#ifndef OPENUG2_HORN_SPATIAL_H
#define OPENUG2_HORN_SPATIAL_H
#include "horn_mix.h"
#include "traffic_position.h"

static inline int horn_pitch(float ratio) {
    if (!isfinite(ratio)) return 4096;
    float shift=1+.35f*(ratio-1);
    return (int)(4096*fminf(1.2f,fmaxf(.8f,shift)));
}

static inline int horn_level(const HornMix *m,TrafficPosition p,int volume_db,float envelope) {
    if (!m || volume_db<=-10000 || !(envelope>0)) return 0;
    int spatial=traffic_spatial_db(&m->distance,p);
    int base=(int)lroundf(100*(m->base_db+m->voice_db));
    return (int)(mix_q15(base+volume_db+spatial)*mix_unit(envelope));
}
#endif

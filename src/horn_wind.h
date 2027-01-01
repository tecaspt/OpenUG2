/* Independent traffic horn attenuation on the dry wind bus. */
#ifndef OPENUG2_HORN_WIND_H
#define OPENUG2_HORN_WIND_H
#include "horn_mix.h"
#include "traffic_sound.h"
#include <math.h>

enum { HORN_QUIET, HORN_ON, HORN_RELEASE };
typedef struct { float elapsed, factor, release_from; int phase; } HornWindSlot;
typedef struct { HornWindSlot slot[TRS_VOICES]; } HornWind;

/* One bit per allocated traffic slot. Attack consumes the first step.
 * Release remembers the last level and starts counting on the next step. */
static inline int horn_wind_tick(HornWind *s,const WindZone *zone,unsigned active,int effects,float dt) {
    if (!s || !zone || zone->attack<=0 || zone->release<=0 || zone->attack_kind!=8 || zone->release_kind!=8 ||
        zone->amount>0 || zone->amount< -10000) return 0;
    if (effects<0) effects=0;
    if (effects>32767) effects=32767;
    int advance=isfinite(dt) && dt>0;
    float ticks=advance ? dt*60.f : 0;
    if (!isfinite(ticks)) { advance=0; ticks=0; }
    int total=0;
    for (int i=0;i<TRS_VOICES;i++) {
        HornWindSlot *v=&s->slot[i]; int on=(active>>i)&1;
        if (advance) {
            if (on) {
                if (v->phase!=HORN_ON) { v->phase=HORN_ON; v->elapsed=0; }
                v->elapsed=fminf((float)zone->attack,v->elapsed+ticks);
                v->factor=v->elapsed/zone->attack;
            } else if (v->phase==HORN_ON) {
                v->phase=HORN_RELEASE; v->elapsed=0; v->release_from=v->factor;
            } else if (v->phase==HORN_RELEASE) {
                v->elapsed=fminf((float)zone->release,v->elapsed+ticks);
                v->factor=v->release_from*(1-v->elapsed/zone->release);
                if (v->elapsed>=zone->release) { v->factor=0; v->phase=HORN_QUIET; }
            }
        }
        /* Truncate before and after the per-source volume control. */
        int raw=(int)(zone->amount*v->factor*(32767.f/32768.f));
        total+=raw*effects/32767;
    }
    return total;
}
#endif

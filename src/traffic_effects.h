/* Game-thread state of the six traffic sound slots. */
#ifndef OPENUG2_TRAFFIC_EFFECTS_H
#define OPENUG2_TRAFFIC_EFFECTS_H
#include "horn_control.h"
#include "pass_control.h"
#include "pass_mix.h"
#include "horn_spatial.h"
#include "horn_wind.h"

typedef struct {
    TrafficCar car;
    unsigned generation;
    int present,enabled;
} TrafficEmitter;

typedef struct TrafficSoundFrame {
    const TrafficEmitter *car;
    int count,locals,drag,center;
    TrafficLocal local[2];
    float eye[2],look[2],master,effects;
    unsigned population;
} TrafficSoundFrame;

static inline int traffic_frame_valid(const TrafficSoundFrame *f,float dt) {
    return f && f->locals>0 && f->locals<=2 && f->count>=0 && (!f->count || f->car) &&
           isfinite(dt) && dt>0;
}

typedef struct {
    int initialized,voice[TRS_VOICES];
    unsigned population,generation[TRS_VOICES];
    double time;
    TrafficDoppler motion[TRS_VOICES];
    HornSequence sequence;
    HornSlot horn[TRS_VOICES];
    HornRequest request[TRS_VOICES];
    PassSequence variants;
    PassSlot pass[TRS_VOICES];
    HornWind wind;
    int wind_db;
} TrafficEffects;

/* A respawn can replace a car without an intervening empty frame. Drop
 * that registration at its turn in the scan, then offer the replacement
 * a free slot. Keep history and cooldowns in the physical sound slot. */
static inline void traffic_effects_assign(TrafficEffects *s,const TrafficSoundFrame *f) {
    int old[TRS_VOICES],fresh[TRS_VOICES];
    for (int i=0;i<TRS_VOICES;i++) {
        old[i]=s->initialized ? s->voice[i] : -1;
        if (!s->initialized || s->population!=f->population) s->voice[i]=-1;
    }
    s->population=f->population;
    s->initialized=1;
    trs_assign_begin(s->voice,fresh,f->count);
    for (int k=0;k<f->count;k++) {
        const TrafficEmitter *e=&f->car[k];
        for (int i=0;i<TRS_VOICES;i++) {
            if (s->voice[i]==k && s->generation[i]!=e->generation) {
                trs_assign_visit(s->voice,fresh,k,-1);
                break;
            }
        }
        float metres=-1;
        if (e->present) traffic_nearest(&e->car,f->local,f->locals,&metres);
        int i=trs_assign_visit(s->voice,fresh,k,metres);
        if (i>=0) s->generation[i]=e->generation;
    }
    for (int i=0;i<TRS_VOICES;i++) {
        if (old[i]>=0 && (fresh[i] || s->voice[i]!=old[i])) {
            pass_detach(&s->pass[i]);
            horn_detach(&s->horn[i],s->time);
        }
    }
}

static inline void traffic_effects_tick(TrafficEffects *s,const TrafficSoundFrame *f,
                                        const HornMix *map,const PassMix *passing,float dt) {
    if (!s || (!map && !passing) || !traffic_frame_valid(f,dt)) return;
    s->time+=dt;
    traffic_effects_assign(s,f);
    unsigned active=0;
    int volume=traffic_volume_db(map?map->master:passing->master,f->master,f->effects);
    int pass_db=pass_output_db(passing,volume,traffic_magnitude(&f->local[0]));
    /* Each local player contributes a map 1 control to this output.
     * The nearest player is chosen separately for the trigger. */
    if (passing && volume>-10000 && f->locals==2)
        pass_db+=pass_speed_modifier(passing,traffic_magnitude(&f->local[1]));
    for (int i=0;i<TRS_VOICES;i++) {
        s->request[i]=(HornRequest){0};
        if (s->voice[i]<0) continue;
        const TrafficEmitter *e=&f->car[s->voice[i]];
        const TrafficCar *c=&e->car;
        float range;
        int local=traffic_nearest(c,f->local,f->locals,&range);
        if (local<0) continue;
        const TrafficLocal *p=&f->local[local];
        float metres=hypotf(c->pos[0]-p->pos[0],c->pos[1]-p->pos[1]);
        float ratio=traffic_doppler_tick(&s->motion[i],(int)metres,dt);
        HornSlot *h=&s->horn[i];
        PassSlot *v=&s->pass[i];
        if (passing) pass_tick(&s->variants,v,s->time,e->enabled,range,pass_relative(c,p));
        else pass_detach(v);
        if (map) {
            int eligible=e->enabled && horn_eligible(c,f->local,f->locals,f->drag);
            horn_tick(&s->sequence,h,s->time,dt,eligible);
        } else if (h->patch) horn_detach(h,s->time);
        if (!h->patch && !v->event) continue;
        TrafficPosition at=traffic_position(c->pos[0]-f->eye[0],c->pos[1]-f->eye[1],f->look[0],f->look[1]);
        uint16_t pan=f->center ? 0 : at.pan;
        if (h->patch) {
            active|=1u<<i;
            int level=horn_level(map,at,volume,h->gain);
            s->request[i]=(HornRequest){h->started,h->patch,level,horn_pitch(ratio),pan};
        }
        if (v->event) {
            v->level=pass_level(passing,at,pass_db);
            v->pan=pan;
        }
    }
    int effects=(int)(32767.*mix_unit(f->master)*mix_unit(f->effects));
    s->wind_db=map ? horn_wind_tick(&s->wind,&map->wind,active,effects,dt) : 0;
}
#endif

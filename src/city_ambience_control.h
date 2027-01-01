/* World ambience follows the local car and the global stream mix. */
#ifndef OPENUG2_CITY_AMBIENCE_CONTROL_H
#define OPENUG2_CITY_AMBIENCE_CONTROL_H
#include "city_ambience_mix.h"

typedef struct {
    float master, effects, engine, speech, speed_mps;
    int speaking, special_camera, movie;  /* camera 0 ordinary, 1 or 2 for the event lanes */
} CityAmbienceInput;

typedef struct {
    int active, interrupted;
    float ticks, start, level;
} CityEnvelope;

typedef struct {
    int started, zone, pending, last_controls;
    CityEnvelope fade, speech, lift[2], movie;
} CityAmbienceControl;

typedef struct {
    int zone, changed, pending, slot, volume;
    float gain;
} CityAmbienceLevel;

/* Signed kind 2 falls as cosine squared. Negative amounts reverse the
 * control, so attenuation grows from zero during the attack. */
static inline float city_curve(const WindZone *z,int attack,float x) {
    int kind=attack ? z->attack_kind : z->release_kind;
    float time=attack ? x : 1-x;
    float v;
    if (kind==2) v=mix_curve_sample(2,(int)(32767.*time))/32767.f;
    else v=ops_curve(kind,time);
    return z->amount<0 ? 1-v : v;
}

static inline int city_envelope(CityEnvelope *e,const WindZone *z,int high,float ticks,int scale) {
    if (!high && !e->active && e->level==0) return 0;
    if (high && !e->active) {
        e->ticks=0;
        e->active=1;
        e->interrupted=0;
        e->start=e->level;
    }
    if (high) {
        e->ticks=fminf(z->attack,e->ticks+ticks);
        float x=z->attack ? e->ticks/z->attack : 1;
        e->level=e->start+(1-e->start)*city_curve(z,1,x);
    } else if (e->active) {
        /* An early drop first stops the attack at its current value.
         * Release time starts on the next update in that case. */
        e->interrupted=e->ticks<z->attack;
        e->active=0;
        if (e->interrupted && z->amount) {
            /* The held value has already passed through the integer mixer. */
            int held=(int)(z->amount*e->level*(32767.f/32768.f));
            e->level=(float)held/z->amount;
        }
        e->start=e->level;
        e->ticks=0;
    } else if (e->interrupted) {
        e->interrupted=0;
    } else {
        e->ticks=fminf(z->release,e->ticks+ticks);
        float x=z->release ? e->ticks/z->release : 1;
        e->level=x>=1 ? 0 : e->start*city_curve(z,0,x);
    }
    return (int)(z->amount*e->level*(scale/32768.f));
}

/* The physics and volume controllers are sampled by the next mixer
 * update. The 60 mph control is separate from the wind speed law. */
static inline int city_speed_input(float mps) {
    double speed=isfinite(mps) ? fabs((double)mps) : 0;
    return (int)(32767*fmin(1,speed*2.237/60));
}

static inline int city_mix_controls(const CityAmbienceMix *m, CityAmbienceControl *s,
                                    CityAmbienceInput in, float ticks) {
    float master=mix_unit(in.master);
    int engine=(int)(32767.*master*mix_unit(in.engine));
    int speech=(int)(32767.*master*mix_unit(in.speech));
    int global=mix_modifier(m->master,32767-mix_master_input(master,in.effects),32767);
    int speed=mix_modifier(m->speed,32767-city_speed_input(in.speed_mps),engine);
    int db=global+speed;
    db+=city_envelope(&s->speech,&m->speech,in.speaking,ticks,speech);
    db+=city_envelope(&s->movie,&m->movie,in.movie,ticks,32767);
    for (int i=0;i<2;++i)
        db+=city_envelope(&s->lift[i],&m->lift[i],in.special_camera==i+1,ticks,32767);
    return db;
}

/* A zone request raises the fade after this step's mix. Wait for the
 * destination itself to go quiet, even if its seven-bit volume is
 * already zero. A new request while fading replaces the destination. */
static inline CityAmbienceLevel city_ambience_tick(const CityAmbienceMix *m, CityAmbienceControl *s,
                                                  int zone, float dt, CityAmbienceInput in) {
    CityAmbienceLevel out={.zone=-1};
    if (!m || !s || !(m->engine_gain>0) || !isfinite(m->engine_gain) || zone<0) return out;
    float ticks=dt>0 && isfinite(dt) ? fminf(4096,dt*60.f) : 0;
    int controls=city_mix_controls(m,s,in,ticks);
    if (!s->started) {
        s->zone=zone;
        s->last_controls=controls;
        s->started=1;
        out.changed=1;
    }
    int fade=city_envelope(&s->fade,&m->fade,s->pending,ticks,32767);
    int db=m->output+m->destination[1]+s->last_controls+fade;
    s->last_controls=controls;
    out.slot=mix_q15(db);
    if (zone!=s->zone) s->pending=1;
    if (s->pending && !out.slot) {
        s->zone=zone;
        s->pending=0;
        out.changed=1;
    }
    out.zone=s->zone;
    out.pending=s->pending;
    out.volume=out.slot>>8;
    if (mix_unit(in.master)>0 && mix_unit(in.effects)>0)
        out.gain=out.volume/(127.f*m->engine_gain);
    return out;
}
#endif

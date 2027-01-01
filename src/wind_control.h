/* Player wind control clocks. Each update drives the installed bank for
 * 20 ms, independently of the size of the audio device's buffer. */
#ifndef OPENUG2_WIND_CONTROL_H
#define OPENUG2_WIND_CONTROL_H
#include "wind_bank.h"
#include "wind_mix.h"
#include "wind_weather.h"
#include "wind_voice.h"

enum { WIND_TICK_MS=20 };
typedef struct { float value, step; int target; } WindRamp;
typedef struct { float phase; int high; } WindClock;
typedef struct {
    WindRamp layer[3], pitch, volume[2];
    WindClock short_clock, long_clock, pan_clock;
    int pitch_index, pan_jitter;
    float pan_phase[2];
} WindDriveState;
typedef struct {
    WindClock pulse[2];
    WindRamp pitch[2], volume;
    int pitch_index[2];
    float sine, triangle;
} WindWeatherState;
typedef struct {
    WindDriveState drive;
    WindWeatherState weather;
    WindZoneState zone;
    uint32_t random;
    int camera, started, traffic_db;
} WindControl;

/* Draw from the bank intervals with a local deterministic stream. Replays
 * cannot consume any of the engine, traffic or collision random state. */
static inline int wind_draw(WindControl *s, WindRange range) {
    s->random=s->random*1664525u+1013904223u;
    return range.low+(int)(((uint64_t)s->random*(unsigned)range.count)>>32);
}

/* A new target restarts the ramp from its current value. An unchanged
 * target keeps the old slope until the ramp reaches the target. */
static inline int wind_ramp(WindRamp *r, int target, unsigned ms) {
    if (r->target!=target) {
        r->target=target;
        r->step=(target-r->value)*WIND_TICK_MS/(float)(ms ? ms : WIND_TICK_MS);
    }
    r->value+=r->step;
    if ((r->step>0 && r->value>=target) || (r->step<0 && r->value<=target)) {
        r->value=(float)target;
        r->step=0;
    }
    return (int)lroundf(r->value);
}

static inline float wind_phase(float *next, int period_ms) {
    float x=*next;
    if (x>=1) x-=floorf(x);
    *next=x+(float)WIND_TICK_MS/period_ms;
    return x;
}

static inline int wind_sine(float phase, int amplitude) {
    float bin=roundf(phase*1024);
    return (int)lroundf(amplitude*sinf(bin*(6.28318530718f/1024)));
}

static inline int wind_triangle(float phase, int amplitude) {
    return (int)lroundf(amplitude*(1-fabsf(phase*2-1)));
}

static inline int wind_pulse(WindClock *clock, int ms, int sine) {
    float phase=wind_phase(&clock->phase,ms);
    int high=sine ? wind_sine(phase,1)>0 : phase>=.5f;
    int rise=high && !clock->high;
    clock->high=high;
    return rise;
}

static inline int wind_next(int index, int step, int count) {
    return (index+step+count)%count;
}

static inline WindVoice wind_voice(int gain, int pitch, int pan, int threshold, float sample_gain) {
    if (pan<0) pan=0;
    if (pan>65535) pan=65535;
    return (WindVoice){gain>=threshold ? (int)lroundf(gain*sample_gain) : 0,pitch,pan};
}

static inline int wind_speed_gain(int output, int speed_gain) {
    return (((output*speed_gain)>>15)*32767)>>15;
}

static inline void wind_drive_tick(WindControl *s, const WindBank *bank, WindSpeed speed,
                                   WindOutputs output, WindVoice voice[6]) {
    WindDriveState *d=&s->drive;
    int fast=wind_pulse(&d->short_clock,(int)bank->pitch_period_ms,0);
    int slow=wind_pulse(&d->long_clock,(int)bank->long_period_ms,0);
    if (fast) d->pitch_index=wind_next(d->pitch_index,bank->pitch_step,bank->wander.count);
    if (wind_pulse(&d->pan_clock,(int)bank->pan_period_ms,1)) d->pan_jitter=wind_draw(s,bank->pan);

    int pitch=(int)lroundf(trs_curve(&bank->pitch,(float)speed.speed));
    pitch+=wind_ramp(&d->pitch,(int)bank->wander.value[d->pitch_index],bank->pitch_ramp_ms);
    int layer[3];
    for (int i=0;i<3;i++) {
        int target=(int)lroundf(trs_curve(&bank->gain[i],(float)speed.speed));
        int value=wind_ramp(&d->layer[i],target,bank->ramp_ms);
        layer[i]=(int)lroundf(value*bank->trim[i]);
    }

    /* The first triplet takes destination 1, the second destination 0.
     * Each has a separate random volume and a different pan waveform. */
    int base_period=(int)lroundf(trs_curve(&bank->pan_time,(float)speed.speed));
    int angle=(int)lroundf(atan2f(.8f,1.5f)*(65536.f/6.28318530718f));
    for (int side=0;side<2;side++) {
        WindRamp *volume=&d->volume[side];
        int target=volume->target;
        unsigned ms=0;
        if (side ? fast : slow) {
            target=wind_draw(s,bank->volume[side]);
            ms=(unsigned)wind_draw(s,bank->duration[side]);
        }
        int envelope=wind_ramp(volume,target,ms);
        int level=mix_scale(wind_speed_gain(output.dry[1-side],speed.gain_q15),envelope);
        int period=base_period+bank->pan_offset[side]+d->pan_jitter;
        float phase=wind_phase(&d->pan_phase[side],period);
        int width=bank->pan_width*speed.speed;
        int pan=side ? 65535-angle+wind_triangle(phase,width) : angle+wind_sine(phase,width);
        for (int i=0;i<3;i++) {
            int band=bank->band[side][i];
            int value=mix_scale(level,layer[band]);
            int rate=pitch+(side ? bank->pitch_trim[i] : 0);
            voice[3*side+i]=wind_voice(value,rate,pan,bank->gate,bank->sample_gain[band]);
        }
    }
}

static inline void wind_weather_tick(WindControl *s, const WindWeather *bank, int input,
                                     WindVoice voice[4]) {
    WindWeatherState *w=&s->weather;
    int base=(int)lroundf(trs_curve(&bank->pitch,0));
    int pitch[2], target=w->volume.target;
    unsigned ms=0;
    for (int i=0;i<2;i++) {
        if (wind_pulse(&w->pulse[i],bank->pulse_ms[i],0)) {
            w->pitch_index[i]=wind_next(w->pitch_index[i],bank->pitch_step[i],bank->pitch_steps[i]);
            if (i==0) {
                int level=wind_draw(s,bank->volume);
                target=(int)lroundf(trs_curve(&bank->primary,(float)level));
                ms=(unsigned)wind_draw(s,bank->duration);
            }
        }
        int note=(int)bank->wander[i].value[w->pitch_index[i]];
        pitch[i]=base+wind_ramp(&w->pitch[i],note,(unsigned)bank->pitch_ramp_ms[i]);
    }
    pitch[0]+=bank->pitch_add+wind_sine(wind_phase(&w->sine,bank->sine_ms),bank->sine_width);
    int main_level=wind_ramp(&w->volume,target,ms);
    int noise=(int)lroundf(trs_curve(&bank->secondary,(float)main_level));
    int wave=wind_triangle(wind_phase(&w->triangle,bank->triangle_ms),bank->triangle_width);
    int second_level=mix_scale(noise,wave);
    /* Host input 3 is held at 4000 even on a dry road. */
    int pan=bank->pan_base+4000;
    if (pan>bank->pan_limit) pan=bank->pan_limit;
    for (int i=0;i<4;i++) {
        int level=mix_scale(input,i<2 ? main_level : second_level);
        int pos=(i==0 || i==3) ? pan : bank->pan_turn-pan;
        voice[i]=wind_voice(level,pitch[i%2],pos,bank->gate,bank->sample_gain[i]);
    }
}

static inline void wind_tick(WindControl *s, const WindBank *drive, const WindWeather *weather,
                             const WindMix *map, float speed_mps, int view, int boosted, int zone,
                             WindVoice voice[10]) {
    int first=!s->started;
    if (first) {
        s->started=1;
        s->random=0x5f3759dfu;
        if (drive) s->drive.pitch_index=drive->pitch_start;
        if (weather) for (int i=0;i<2;i++) s->weather.pitch_index[i]=weather->pitch_start[i];
        s->camera=wind_camera_target(view);
        s->zone.active=WIND_OPEN;
    }
    s->camera=wind_camera_update(s->camera,view);
    WindZoneLevel z=wind_zone_tick(map,&s->zone,zone,WIND_TICK_MS*.001f);
    WindOutputs output=wind_outputs(map,speed_mps,boosted,s->camera,z.dry+s->traffic_db,z.weather);
    WindSpeed speed=wind_speed(speed_mps);
    /* The first dry control step runs before the first host speed write. */
    if (drive) wind_drive_tick(s,drive,first ? (WindSpeed){0} : speed,output,voice);
    else memset(voice,0,6*sizeof *voice);
    if (weather) wind_weather_tick(s,weather,(int)(speed.weather*output.weather),voice+6);
    else memset(voice+6,0,4*sizeof *voice);
}
#endif

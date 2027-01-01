/* Game-time lifetime of the first view's rain component. Its handle
 * outlives the audible envelope. The audio thread owns graph time. */
#ifndef OPENUG2_RAIN_HOST_H
#define OPENUG2_RAIN_HOST_H
#include "camera.h"
#include "rain_audio.h"
#include "rain_mix.h"

typedef struct {
    RainMixState mix;
    float remaining;
    int held,stopping;
} RainHost;

static inline void rain_host_reset(RainHost *s,RainAudio *a) {
    if (s) *s=(RainHost){0};
    if (a && a->running) rain_audio_reset(a);
}

/* During pause, game time stands still. Both mixer slots go silent
 * while the sound graph continues to update at its normal rate. */
static inline void rain_host_pause(RainAudio *a) {
    if (a) rain_audio_controls(a,a->mounted,0);
}
static inline void rain_host_tick(RainHost *s,RainAudio *a,const RainMix *map,RainMixInput in,
                                  int view,float intensity,float dt) {
    if (!s || !a || !a->rate) return;
    if (!map || !map->loaded) {
        rain_host_reset(s,a);
        return;
    }
    if (!isfinite(dt) || dt<0) dt=0;
    RainLevels levels=rain_mix_tick(map,&s->mix,in,dt);
    int wet=isfinite(intensity) && intensity>.001f;
    int mounted=view==CAM_BUMPER || view==CAM_HOOD;
    int level=mounted ? levels.mounted : levels.chase;
    if (!s->stopping && wet) {
        rain_audio_play(a,mounted,level);
        s->held=1;
    } else if (s->held && !s->stopping) {
        s->stopping=1;
        s->remaining=10;
        rain_audio_stop(a);
    }
    if (s->stopping) {
        rain_audio_controls(a,mounted,level);
        s->remaining-=dt;
        if (s->remaining<0) {
            s->held=s->stopping=0;
            s->remaining=0;
            if (a->running) rain_audio_reset(a);
        }
    }
}
#endif

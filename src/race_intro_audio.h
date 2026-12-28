#ifndef RACE_INTRO_AUDIO_H
#define RACE_INTRO_AUDIO_H

#include <math.h>
#include "audio.h"
#include "nis_anim.h"

/* The installed scene IDs 9 and 13-15 have no recovered curve. Use the first
 * race-intro rev response for those IDs [inferred], preserving their timing. */
static inline unsigned race_scene_engine_pattern(unsigned pattern) {
    if (pattern == 9 || pattern == 13 || pattern == 14 || pattern == 15) pattern = 5;
    return pattern;
}
static inline int race_scene_engine_sample(unsigned pattern, unsigned update, float *rpm, float *load) {
    return audio_nis_engine_sample(race_scene_engine_pattern(pattern), update, rpm, load);
}

/* A released scene voice must not retain its last published gain on pause,
 * skip, or scene exit. Normal race controls may subsequently reuse it. */
static inline void race_scene_voice_update(int voice, int *live, int active) {
    if (active) *live = 1;
    else {
        if (*live) audio_opponent_set(voice, 0, 0, 0, 1, OPS_CUTOFF_OPEN);
        *live = 0;
    }
}

/* A voice active at skip stays quiet through the remaining intro. */
static inline int race_scene_voice_present(int present, int skipped_live, int intro_active) {
    return present && !(skipped_live && intro_active);
}

/* Scene cars are indexed by their zero-based path slot. A stopped or paused
 * scene has no target; unknown patterns leave the existing voice alone. */
static inline int race_scene_audio_target(const NisSceneCues *cues, int car, int tick,
                                          int active, int paused, float *revs, float *load) {
    if (!active || paused || !cues || !revs || !load || car < 0 || car >= NIS_SCENE_CARS) return 0;
    const NisSceneCarCues *c = &cues->car[car];
    float rpm, sampled_load;
    if (!c->pattern || tick < c->pattern_tick ||
        !race_scene_engine_sample(c->pattern, (unsigned)(tick - c->pattern_tick), &rpm, &sampled_load)) return 0;
    *revs = fminf(1, fmaxf(0, (rpm - 1000.0f) / 9000.0f));
    *load = sampled_load;
    return 1;
}
#endif

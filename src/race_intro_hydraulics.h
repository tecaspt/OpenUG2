#ifndef RACE_INTRO_HYDRAULICS_H
#define RACE_INTRO_HYDRAULICS_H
#include "nis_anim.h"
#include "fe_showroom_car.h"

/* Scene rows control individual corners instead of a showroom level. [inferred]
 * Use the showroom travel, wave and approach rates; the event track gives no
 * separate amplitude, frequency or duration. Values persist until replaced. */
static float nis_hydraulics_step(FeShowroomHydraulics *state, const NisSceneCarCues *cue,
                                 float dt, float wheel_lift[4])
{
    if (!isfinite(dt) || dt < 0) dt = 0;
    float lift = 0;
    for (int i = 0; i < 4; i++) {
        float bounce = fminf(1, fmaxf(0, cue->bounce[i]));
        float extension = fminf(1, fmaxf(0, cue->extend[i]));
        float wave = fmaxf(0, showroom_hydraulic_wave(state->phase));
        float target = .1f * bounce * wave + .5f * extension;
        float rate = extension > 0 ? 2.f : .4f;
        float delta = target - state->corner[i];
        state->corner[i] += fminf(rate * dt, fmaxf(-rate * dt, delta));
        /* The showroom extension keeps tyres planted through .15 travel. */
        wheel_lift[i] = fmaxf(0, state->corner[i] - .15f);
        lift += state->corner[i];
    }
    state->phase += dt * 4.;
    return lift * .25f;
}

#endif

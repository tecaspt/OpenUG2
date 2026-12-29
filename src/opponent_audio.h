/* Game side of the opponent and traffic engine voices: once per rendered frame, turns car poses and the camera
 * into the targets of the voices. Rules and addresses:
 * opponent_sound.h and traffic_sound.h. */
#ifndef OPENUG2_OPPONENT_AUDIO_H
#define OPENUG2_OPPONENT_AUDIO_H
#include "ai.h"
#include "audio.h"

/* transmitted: real remote drivetrain targets, with the usual opponent spatial mix. */
typedef struct { const char *name; const AiCar *car; int present, transmitted; float revs, load; } OpponentCar;
/* Split screen: cars[index] is player two's own car. It is heard as a player's engine: at the player's level, without
 * distance, and with the revs and load of its real drivetrain. NULL or index -1 = no second player. */
typedef struct { int index; float revs, load, skid; const TyreNoise *tyres; float mps; } OpponentLocal;

static inline float opponent_revs(OpsDrive *d, const AiCar *c, float dt) {
    float top[6], idle = 1 / 8.0f; int gears = 6;
    for (int g = 0; g < 6; g++) top[g] = (float)(g + 1) * 12;
    const N2GearboxAttr *box = &c->powertrain.gearbox[0];
    if (c->has_powertrain && c->tyre_radius > 0 && c->powertrain.redline_rpm > c->powertrain.idle_rpm) {
        gears = box->gear_count < 6 ? box->gear_count : 6;
        for (int g = 0; g < gears; g++)
            top[g] = c->powertrain.redline_rpm / 60 * 6.2831853f * c->tyre_radius / (box->forward[g] * box->final_drive);
        idle = c->powertrain.idle_rpm / c->powertrain.redline_rpm;
    }
    float f = ops_drive_step(d, top, gears, c->spd * PHYS_TICKRATE, c->braking, dt);
    return fmaxf(0, (f - idle) / (1 - idle));
}
/* look: the camera's view direction. player: the player's car position. */
static inline void opponent_audio_frame(SDL_AudioDeviceID adev, const char *dataroot, const OpponentCar *cars, int n,
                                        const float cam[3], const float look[3], const float player[3], float dt,
                                        const OpponentLocal *local) {
    static OpsDrive drive[OPS_VOICES];
    g_skid2 = local && local->index >= 0 && dt > 0 ? local->skid : 0;
    g_tyre_sides = local && local->index >= 0 ? 1 : 2;
    audio_tyres(1, g_skid2 > 0 ? local->tyres : NULL, local ? local->mps : 0);
    const char *name[OPS_VOICES];
    if (n > OPS_VOICES) n = OPS_VOICES;
    for (int k = 0; k < n; k++) name[k] = cars[k].name;
    n = audio_opponents_select(adev, dataroot, name, n);
    const OpsMix *mix = audio_opponent_mix(dataroot);
    float level = powf(10, mix->level_db / 20);
    for (int k = 0; k < n; k++) {
        const AiCar *c = cars[k].car;
        if (!cars[k].present || !(dt > 0)) {
            if (!cars[k].present) { drive[k] = (OpsDrive){0}; audio_opponent_pan(k, 0); audio_opponent_set(k, 0, 0, 0, 1, OPS_CUTOFF_OPEN); }
            continue;
        }
        if (local && local->index == k) {
            drive[k] = (OpsDrive){0};
            audio_opponent_pan(k, 0);
            audio_opponent_set(k, fminf(1, fmaxf(0, local->revs)), local->load, 1, 1, OPS_CUTOFF_OPEN);
            continue;
        }
        float dx = c->pos[0] - cam[0], dy = c->pos[1] - cam[1], camera_m = hypotf(dx, dy);
        float from = mix->from_player ? hypotf(c->pos[0] - player[0], c->pos[1] - player[1]) : camera_m;
        float bearing = atan2f(look[0] * dy - look[1] * dx, look[0] * dx + look[1] * dy);
        /* View right is cross(forward, world up), so positive cross is left. */
        audio_opponent_pan(k, g_audio_spatial_enabled ? -bearing : 0);
        /* Poses move in whole ticks, so one frame's change is noisy; retail filters it as well. */
        if (drive[k].started) drive[k].opening += ((camera_m - drive[k].last_m) / dt - drive[k].opening) * (1 - expf(-dt / .15f));
        float revs = cars[k].transmitted ? cars[k].revs : opponent_revs(&drive[k], c, dt);
        float load = cars[k].transmitted ? cars[k].load : drive[k].load;
        if (cars[k].transmitted) drive[k].started = 1;
        drive[k].last_m = camera_m;
        audio_opponent_set(k, revs, load, level * ops_distance_gain(mix, from, fabsf(bearing)),
                           ops_doppler(drive[k].opening), ops_cutoff(camera_m));
    }
}
/* cars: every traffic slot, always in the same order; look and player as above. */
static inline void traffic_audio_frame(SDL_AudioDeviceID adev, const char *dataroot, const OpponentCar *cars, int n,
                                       const float cam[3], const float look[3], const float player[3], float dt) {
    static int voice[TRS_VOICES] = {-1, -1, -1, -1, -1, -1}; static unsigned serial[TRS_VOICES], engines;
    static float last_m[TRS_VOICES], opening[TRS_VOICES];
    float metres[N_WORLD_AI]; int fresh[TRS_VOICES];
    if (!(dt > 0)) return;      /* paused: the voices fade out */
    const TrsBank *bank = audio_traffic_open(adev, dataroot);
    const OpsMix *mix = audio_traffic_mix(dataroot);
    if (!bank->loaded || !mix->loaded) return;
    if (n > N_WORLD_AI) n = N_WORLD_AI;
    for (int k = 0; k < n; k++) {
        const float *p = cars[k].car->pos;
        float x = p[0] - player[0], y = p[1] - player[1], z = p[2] - player[2];
        metres[k] = cars[k].present ? sqrtf(x * x + y * y + z * z) : -1;
    }
    trs_assign(voice, fresh, metres, n);
    float level = powf(10, mix->level_db / 20);
    for (int v = 0; v < TRS_VOICES; v++) {
        if (voice[v] < 0) { audio_traffic_pan(v, 0); audio_traffic_set(v, serial[v], 1, 0, 0); continue; }
        const AiCar *c = cars[voice[v]].car;
        float dx = c->pos[0] - cam[0], dy = c->pos[1] - cam[1], camera_m = hypotf(dx, dy);
        float from = mix->from_player ? metres[voice[v]] : camera_m, mps = c->spd * PHYS_TICKRATE;
        float bearing = atan2f(look[0] * dy - look[1] * dx, look[0] * dx + look[1] * dy);
        audio_traffic_pan(v, g_audio_spatial_enabled ? -bearing : 0);
        if (fresh[v]) { serial[v] = ++engines; opening[v] = 0; }
        else opening[v] += ((camera_m - last_m[v]) / dt - opening[v]) * (1 - expf(-dt / .15f));
        last_m[v] = camera_m;
        audio_traffic_set(v, serial[v], trs_rate(bank, (int)(serial[v] % TRS_LOOPS), mps, opening[v]), trs_volume(bank, mps),
                          level * ops_distance_gain(mix, from, fabsf(bearing)));
    }
}
#endif

/* sfx_game.h -- in-game sound effects from the retail .abk banks (OpenUG2 M8, game wiring).
 *
 * Owns the banks, the decoded clips and the player and rival mixers. The audio thread renders them:
 * the host's audio callback fills an SfgInput from the values the game thread already publishes
 * (collision latch, skid, road level, gear) and calls sfg_render once per callback. No locks, no SDL,
 * no allocation during playback. Continuous surface and nitrous players use authored bank links;
 * legacy skid, road fallback and shift up/down sample roles remain inferred.
 * Pure C99. */
#ifndef OPENUG2_SFX_GAME_H
#define OPENUG2_SFX_GAME_H
#include <stdint.h>
#include "shift_sound.h"
#include "turbo_sound.h"
#include "tyre_sound.h"

typedef struct SfxGame SfxGame;
#define SFG_RIVALS 8   /* OPS_VOICES */

/* Publish one complete set of listener controls under the device lock.
 * Inactive frames freeze the players. A new drive clears them. */
struct WindMix;
void sfg_wind_update(SfxGame *g, int active, float mps, int view, int zone, int reset);
void sfg_wind_render(SfxGame *g, const struct WindMix *map, int boosted, float *out, int frames, int channels, float gain);

struct RainMix;
void sfg_rain_update(SfxGame *g,const struct RainMix *map,int boosted,float master,float effects,
                     float engine,float intensity,float dt);
void sfg_rain_pause(SfxGame *g);
void sfg_rain_render(SfxGame *g,float *out,int frames,int channels,float gain);

/* A null status parks playback; reset clears all current voices. */
void sfg_hydraulic_update(SfxGame *g,const int status[4],unsigned force,int level,int reset);
void sfg_hydraulic_render(SfxGame *g,float *out,int frames,int channels,float gain);

struct HornMix;
struct PassMix;
struct TrafficSoundFrame;
/* The game thread publishes controls under the device lock. The frame's
 * car array is borrowed for this call only. A null frame parks playback. */
void sfg_traffic_update(SfxGame *g,const struct TrafficSoundFrame *frame,const struct HornMix *horn,
                        const struct PassMix *passing,float dt,int reset);
void sfg_traffic_render(SfxGame *g,float *out,int frames,int channels,float gain);

/* Update once per game sound frame under the device lock. Torque and demand are
 * sound inputs in 0..100. Each destination gain already includes distance. */
typedef struct SfgRivalInput {
    int enabled, bank, rpm, shifting;
    float torque, demand, dt, gain[3];
} SfgRivalInput;
void sfg_rival_update(SfxGame *g, int k, const SfgRivalInput *in);
typedef struct SfgRivalTyreInput {
    int bank, loose;
    float spin, limit, side, speed, gain[3];
} SfgRivalTyreInput;
void sfg_rival_tyre_update(SfxGame *g, int k, const SfgRivalTyreInput *in);
void sfg_rivals_reset(SfxGame *g);
/* Adds continuous sounds and centered releases to separate mono buffers.
 * Returns zero when neither buffer was touched. */
int sfg_rival_render(SfxGame *g, int k, int16_t *pan, int16_t *center, int n);

typedef struct SfgInput {
    float hit;      /* new collision this callback, game units 0..~0.45 (0 = none) */
    float skid2;    /* second local car tyre slide */
    float skid;     /* tyre slide level 0..0.35 (0 = gripping) */
    float road;     /* road noise level 0..0.35 */
    float scrape, scrape_gain; /* graph level and parent gain, normalized 0..1 */
    TyreControls tyre[2][2];      /* local car, side: what its tyres do */
    float tyre_mps[2]; int tyre_bank[2], tyre_sides; /* car speeds; tys_select(); sounds per car, 2 alone, 1 in split screen */
    int tyre_ground[2][2];        /* surface id under each side, below 0 = not known */
    float tyre_level[3];          /* levels of the three groups against skid_gain */
    float speed;    /* road speed, m/s: the pitch of the road noise */
    float skid_gain, road_gain;   /* bus levels, including the Tire volume option */
    float master;   /* overall effects gain 0..1 */
    int road_surface_valid, road_surface[2]; /* left/right contact surface */
    int nitrous_active, nitrous_variant;
    struct { int active, variant; float gain; } rival_nos[SFG_RIVALS];   /* gain: distance alone */
    int turbo_present, turbo_bank;
    float turbo_pressure, turbo_rpm, turbo_load, turbo_gain;
    int   gear;     /* current gear (>0 forward); a change between two forward gears plays a shift */
    int shift_bank; /* shift_sound_select(car, transmission); zero keeps MED_Base */
} SfgInput;

/* Installed collision and passing events share this layer format. */
#define SFG_EVENT_LAYERS 15
typedef struct SfgLayer {
    uint8_t sample, bank;
    uint16_t gain, pitch, delay, angle, gain_variance;
    int16_t pitch_variance;
    uint8_t flags[2];
} SfgLayer;
typedef struct SfgEvent {
    uint32_t name_hash; /* authored event name hash; never interpreted as a label */
    uint16_t volume;
    uint8_t count, valid;
    SfgLayer layer[SFG_EVENT_LAYERS];
} SfgEvent;
/* class 4/5: wall front/side; class 0/1: vehicle contacts. */
int sfg_wall_class(float forward_normal_dot);
int sfg_vehicle_class(const SfxGame *g, float heading_dot, float radial_dot_a, float radial_dot_b);
int sfg_world_class(const SfxGame *g, float normal_dot_up, float normal_dot_forward, float car_up_world_z);
/* A portable build uses only the bundle rules and reports no external routing. */
int sfg_routing_loaded(const SfxGame *g);
/* Reports built-in or unavailable for this build. */
const char *sfg_rules_name(const SfxGame *g);
int sfg_material_count(const SfxGame *g);
int sfg_collision_select(const SfxGame *g, int contact_class, int material, float momentum, unsigned variant);
int sfg_material_index(const SfxGame *g, uint32_t material_hash);
const char *sfg_material_name(const SfxGame *g, int index);
float sfg_contact_lifetime(const SfxGame *g);
float sfg_scrape_level(const SfxGame *g, float tangent_mps);
/* Advance once per simulation tick; then submit every observed pair, even quiet pairs. */
void sfg_contacts_begin(SfxGame *g, float dt);
/* -1: routing unavailable; 0: retained/quiet; 1: impact scheduled. */
int sfg_contact(SfxGame *g, uint64_t key, int contact_class, int material, float momentum);
int sfg_collision_event(const SfxGame *g, int id, SfgEvent *out);
/* Call only on the audio thread or while its device is locked. */
int sfg_collision(SfxGame *g, int contact_class, float momentum);

/* Loads the banks under dataroot. NULL when none of them opens (the host keeps its synthesized effects).
 * out_rate is the device rate (44100). */
SfxGame *sfg_create(const char *dataroot, uint32_t out_rate);
/* Diagnostic alias for the standard bundle-derived sound rules. */
SfxGame *sfg_create_builtin(const char *dataroot, uint32_t out_rate);
void sfg_destroy(SfxGame *g);
/* Which groups loaded (bit per SFG_HAS_*), for the host's log and fallbacks. */
enum { SFG_HAS_IMPACT = 1, SFG_HAS_SKID = 2, SFG_HAS_ROAD = 4, SFG_HAS_SHIFT = 8,
       SFG_HAS_SCRAPE = 16, SFG_HAS_WIND = 32, SFG_HAS_HORN = 64, SFG_HAS_PASS = 128,
       SFG_HAS_HYDRAULIC = 256, SFG_HAS_RAIN = 512 };
unsigned sfg_groups(const SfxGame *g);
/* Whether this bank is fully loaded and usable, for procedural fallback. */
int sfg_turbo_available(const SfxGame *g, int bank);
/* Starts/stops/retunes voices from the input, then ADDS the mix into out[0..n) (mono s16, saturating). */
void sfg_render(SfxGame *g, const SfgInput *in, int16_t *out, int n);
/* Stop nitrous voices without disturbing other effects. Requires the audio lock. */
void sfg_nitrous_reset(SfxGame *g);
/* Voices currently playing (tests). */
/* mode 1 enters private replay voices, 2 clears them, 0 restores the live voices. */
int sfg_replay(SfxGame *g, int mode);
int sfg_tyre_voices(const SfxGame *g);   /* tyre loops playing now */
int sfg_voices(const SfxGame *g);
#endif

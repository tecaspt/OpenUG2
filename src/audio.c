#include "data_path.h"
/* audio.c — OpenUG2 Audio module implementation. */
#include "audio.h"
#include "engine_program.h"
#include "echo.h"
#include "audio_pan.h"
#include "pe_image.h"
#include "sfx_game.h"
#include "rival_mix.h"
#include "rival_motor.h"
#include "rival_skid.h"
#include "rival_tyre.h"
#include "wind_mix.h"
#include "rain_mix.h"
#include "scene_effect_mix.h"
#include "horn_mix.h"
#include "pass_mix.h"
#include "traffic_effects.h"
#include "hydraulic_mix.h"
#include "city_ambience_mix.h"
#include "sfx_fe.h"
#include <assert.h>
#include <math.h>
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef AUDIO_LOAD_PROBE
#define AUDIO_LOAD_PROBE() ((void)0)
#endif

/* band center RPMs (idle / powerband / scream) */
static const float ENG_CENTER[3] = { 1500.0f, 4000.0f, 7000.0f };
/* 4-cyl 4-stroke: 2 firing events per rev -> fundamental = rpm/60*2 */
#define ENG_FIRE_HZ(rpm) ((rpm) / 60.0f * 2.0f)

EngineSynthState g_engine = {
    .current_rpm = ENG_IDLE_RPM, .target_rpm = ENG_IDLE_RPM,
    .load = 0.0f, .current_load = 0.0f, .master_volume = 0.0f,
    .rpm_idle = ENG_IDLE_RPM, .rpm_redline = ENG_REDLINE_RPM,
    .bands = { { ENG_FIRE_HZ(1500.0f), 0, 0 },
               { ENG_FIRE_HZ(4000.0f), 0, 0 },
               { ENG_FIRE_HZ(7000.0f), 0, 0 } },
};
volatile float g_road_vol = 0.0f, g_road_mps = 0.0f, g_tire_gain = 1.0f;
volatile int g_road_surface_valid, g_road_surface[2];
volatile int g_turbo_present, g_nitrous_active, g_nitrous_variant;
volatile int g_sfx_turbo_bank = -1;
volatile float g_hit = 0.0f;
volatile float g_skid = 0.0f;
volatile float g_skid2 = 0.0f;
volatile float g_tyre[2][2][3], g_tyre_mps[2];
volatile int g_tyre_ground[2][2] = {{-1, -1}, {-1, -1}}, g_tyre_bank[2], g_tyre_sides = 2;
void audio_tyres(int car, const TyreNoise *noise, float mps) {
    for (int i = 0; i < 6; i++) g_tyre[car][i / 3][i % 3] = noise ? noise->control[i / 3][i % 3] : 0;
    g_tyre_mps[car] = noise ? mps : 0;
}
volatile float g_scrape = 0.0f;
SfxGame *volatile g_sfx_game = NULL;   /* M8: retail effects; NULL = synthesized effects only */
volatile int g_sfx_gear = 0, g_sfx_gearbox = 0;
volatile int g_sfx_shift_bank = 0;
volatile int g_audio_spatial_enabled = 0;
static int output_channels = 1;
int audio_output_channels(void) { return output_channels; }
volatile float g_sfx_master = 1.0f;
SfxFe *volatile g_sfx_fe = NULL;       /* AQ: menu sounds; NULL = silent menus */
Speech *g_speech[SPEECH_CUE_COUNT];
volatile float g_speech_volume = 1.0f;
static unsigned speech_pending;
static Speech *speech_clip_pending, *speech_clip_active, *speech_clip_owned;
static Speech *speech_intro;   /* shared scene stream, held while a menu owns the mix */
enum { SCENE_INTRO, SCENE_DRAG, SCENE_THUNDER, SCENE_THUNDER_PENDING, SCENE_CRASH };
static int scene_effect;
static float scene_effect_gain;

void audio_intro_speech(SDL_AudioDeviceID device, Speech *s)
{
    Speech *old;
    if (device) SDL_LockAudioDevice(device);
    old = speech_intro;
    speech_stop(old);
    speech_intro = s;
    scene_effect = SCENE_INTRO;
    speech_play(s, g_speech_volume);
    if (device) SDL_UnlockAudioDevice(device);
    speech_destroy(old);
}

void audio_end_intro(SDL_AudioDeviceID device)
{
    Speech *old = NULL;
    if (device) SDL_LockAudioDevice(device);
    if (scene_effect == SCENE_INTRO) {
        old = speech_intro;
        speech_intro = NULL;
        speech_stop(old);
    }
    if (device) SDL_UnlockAudioDevice(device);
    speech_destroy(old);
}

/* This file is small. Load it with the cue, never in the callback. */
static unsigned char *read_small(const char *path, long *size);
static float drag_failure_gain(const char *root)
{
    char path[1200];
    float gain = 1;
    int n = snprintf(path, sizeof path, "%s/SOUND/MIXMAPS/MAPOUTPUTDRG.mxb", root);
    if (n > 0 && n < (int)sizeof path) {
        long size = 0;
        unsigned char *map = read_small(path, &size);
        if (map) mix_blown_engine_gain(map, (size_t)size, &gain);
        free(map);
    }
    return gain;
}

static void release_drag_takes(AudioSceneEffects *cue)
{
    for (unsigned i = 0; i < 4; i++) {
        speech_destroy(cue->drag[i]);
        cue->drag[i] = NULL;
    }
    cue->drag_ready = 0;
}

void audio_drag_prepare(AudioSceneEffects *cue, const char *root)
{
    if (!cue) return;
    release_drag_takes(cue);
    if (!root) return;

    for (unsigned i = 0; i < 4; i++) {
        cue->drag[i] = speech_load_blown_engine(root, i);
        if (cue->drag[i]) cue->drag_ready = 1;
    }
    if (cue->drag_ready) cue->gain = drag_failure_gain(root);
}

int audio_drag_failure(SDL_AudioDeviceID device, AudioSceneEffects *cue)
{
    if (!device || !cue || !cue->drag_ready) return 0;
    SceneDraw next = cue->draw;
    unsigned take = scene_draw(&next, 4);
    SDL_LockAudioDevice(device);
    Speech *old = speech_intro;
    if (speech_voice(old)) {
        SDL_UnlockAudioDevice(device);
        return 0;
    }
    if (take >= 4 || !speech_play(cue->drag[take], 1)) {
        SDL_UnlockAudioDevice(device);
        /* A corrupt take cannot be repaired by retrying every physics tick. */
        release_drag_takes(cue);
        return 0;
    }
    speech_intro = cue->drag[take];
    scene_effect = SCENE_DRAG;
    scene_effect_gain = cue->gain;
    cue->drag[take] = NULL;
    cue->take = take;
    cue->draw = next;
    SDL_UnlockAudioDevice(device);

    speech_destroy(old);
    release_drag_takes(cue);
    return 1;
}

void audio_speech_request(SDL_AudioDeviceID device, unsigned cues)
{
    if (!device) return;
    SDL_LockAudioDevice(device);
    speech_pending |= cues;
    SDL_UnlockAudioDevice(device);
}

void audio_speech_clip(SDL_AudioDeviceID device, Speech *clip)
{
    if (!device || !clip) return;
    SDL_LockAudioDevice(device);
    speech_clip_pending = clip;
    SDL_UnlockAudioDevice(device);
}

/* Transfer ownership and detach the old clip while the callback is excluded. */
void audio_speech_owned(SDL_AudioDeviceID device, Speech *clip)
{
    if (device) SDL_LockAudioDevice(device);
    Speech *old = speech_clip_owned;
    if (speech_clip_active == old) { speech_stop(old); speech_clip_active = NULL; }
    if (speech_clip_pending == old) speech_clip_pending = NULL;
    speech_clip_owned = device ? clip : NULL;
    if (device && clip) speech_clip_pending = clip;
    if (device) SDL_UnlockAudioDevice(device);
    speech_destroy(old);
    if (!device) speech_destroy(clip);
}

void audio_speech_stop(SDL_AudioDeviceID device, unsigned cues)
{
    if (!device) return;
    SDL_LockAudioDevice(device);
    speech_pending &= ~cues;
    for (int cue = 0; cue < SPEECH_CUE_COUNT; ++cue)
        if (cues & (1u << cue)) speech_stop(g_speech[cue]);
    SDL_UnlockAudioDevice(device);
}

/* Requires the device lock. Scene effects do not duck themselves. */
static int speech_playing_locked(void)
{
    int active = speech_voice(speech_clip_active) != 0;
    for (int cue = 0; !active && cue < SPEECH_CUE_COUNT; cue++)
        active = speech_voice(g_speech[cue]) != 0;
    return active;
}

int audio_speech_playing(SDL_AudioDeviceID device)
{
    if (!device) return 0;
    SDL_LockAudioDevice(device);
    int active = speech_playing_locked();
    SDL_UnlockAudioDevice(device);
    return active;
}

AudioStreamRender volatile g_music_render = NULL;
void *volatile g_music_user = NULL;
AudioStreamRender volatile g_music_render_stereo = NULL;
volatile float g_music_gain_menu = 1.0f, g_music_gain_game = 1.0f;

static void audio_speech_mix(int16_t *out, int frames)
{
    for (int cue = 0; cue < SPEECH_CUE_COUNT; ++cue)
        speech_render(g_speech[cue], out, frames);
    speech_render(speech_clip_active, out, frames);
}

/* While a menu is open (front end, pause, SMS) the device keeps running but only the menu sounds
 * play; pausing the device here would also silence them. */
static volatile int g_audio_menu_only = 0;
static void reset_rival_effects(void);
void audio_nitrous_input(SDL_AudioDeviceID device, int active, int variant, int blocked) {
    if (!device) return;
    SDL_LockAudioDevice(device);
    g_nitrous_active=blocked?0:!!active;
    g_nitrous_variant=!!variant;
    if (blocked) sfg_nitrous_reset(g_sfx_game);
    SDL_UnlockAudioDevice(device);
}
void audio_menu_only(SDL_AudioDeviceID adev, int on) {
    if (!adev) return;
    SDL_LockAudioDevice(adev);
    if (on && !g_audio_menu_only) {
        g_nitrous_active=0;
        sfg_nitrous_reset(g_sfx_game);
        sfg_rain_pause(g_sfx_game);
        reset_rival_effects();
    }
    g_audio_menu_only = on != 0;
    SDL_UnlockAudioDevice(adev);
}

/* A movie (task BL) owns the callback output while it is attached: the engine/road/menu mix
 * is skipped entirely and the sink's own source fills the buffer.  The publish order matters:
 * g_audio_sink.fill is the only pointer the callback tests, and it is written while the audio
 * lock is held, so the callback sees either the old sink or the new one -- never a new fill
 * with a stale user pointer (which is why the two fields are not assigned as one struct). */
static AudioSink g_audio_sink;
void audio_attach_sink(SDL_AudioDeviceID adev, const AudioSink *sink) {
    if (!adev) return;
    SDL_LockAudioDevice(adev);
    if (sink) {
        g_nitrous_active=0; sfg_nitrous_reset(g_sfx_game);
        reset_rival_effects();
        g_audio_sink.user = sink->user; g_audio_sink.fill = sink->fill;
    }
    else g_audio_sink.fill = NULL;
    SDL_UnlockAudioDevice(adev);
}

/* The one place the movie host asks whether the device is running, so the answer is one place a
 * test can pin. audio_test_pause_for(n) withholds it for the next n reads — that is the state an
 * AVAudioSession interruption leaves on iOS, where SDL keeps a queue it never restarts (see
 * docs/parity/M3-VP6.md "iOS note"). No game code arms it. */
static volatile int g_test_status_block;
static volatile unsigned g_test_status_reads;
int audio_device_playing(SDL_AudioDeviceID adev) {
    if (!adev) return 0;
    if (g_test_status_reads != 0xFFFFFFFFu) g_test_status_reads++;
    if (g_test_status_block > 0) { g_test_status_block--; return 0; }
    return SDL_GetAudioDeviceStatus(adev) == SDL_AUDIO_PLAYING;
}
void audio_test_pause_for(int frames) { g_test_status_block = frames > 0 ? frames : 0; }
unsigned audio_test_status_reads(void) { return g_test_status_reads; }

/* Set by a test to have the callback weigh the buffer a sink just filled (see
 * audio_test_sink_probe below). Zero for every game run, so the mix costs nothing for it. */
volatile int g_audio_sink_probe;
volatile long g_audio_sink_frames;
volatile double g_audio_sink_energy;
volatile long g_audio_sink_peak;

/* Frames the callback has produced since the device opened. The movie host paces its last
 * pictures against the device position, so it is the one number the callback has to publish
 * for somebody else; a plain volatile counter is enough (a 64-bit load/store is single on the
 * targets here, and the reader tolerates being a few hundred frames stale). */
static volatile Sint64 g_audio_produced;
Sint64 audio_produced_frames(void) { return g_audio_produced; }

static float tick_impact;
void audio_impact(float strength) {
    if (strength > g_hit) g_hit = strength;
    if (strength > tick_impact) tick_impact = strength;
}
float audio_tick_impact(void) { float v = tick_impact; tick_impact = 0; return v; }

int audio_collision(SDL_AudioDeviceID device, int contact_class, float momentum_tonne_mps) {
    if (!device) return 0;
    SDL_LockAudioDevice(device);
    int ok = sfg_collision(g_sfx_game, contact_class, momentum_tonne_mps);
    SDL_UnlockAudioDevice(device);
    return ok;
}

/* Both policies follow contact episodes. The active rules supply the hold;
   the .1 s release follows the measured sound object's lifetime. The legacy
   tangent-to-noise level remains a port approximation. */
typedef struct { uint64_t key; float quiet, scrape, speed; int fired, seen; } AudioContactLife;
static AudioContactLife contact_life[64];
static float contact_scrape_level,contact_scrape_gain;
static int replay_active;

void audio_contacts_reset(SDL_AudioDeviceID device) {
    if (device) SDL_LockAudioDevice(device);
    memset(contact_life,0,sizeof contact_life);g_scrape=0;
    contact_scrape_level=contact_scrape_gain=0;
    if (g_sfx_game) sfg_contacts_begin(g_sfx_game,10.0f);
    if (device) SDL_UnlockAudioDevice(device);
}

void audio_contacts(SDL_AudioDeviceID device, const AudioContact *contacts, int count, float dt) {
    if (!(dt>0) || !isfinite(dt) || count<0 || (count && !contacts)) return;
    if (device) SDL_LockAudioDevice(device);
    SfxGame *g=g_sfx_game;
    float hold=sfg_contact_lifetime(g);
    if (!(hold>0)) hold=.3f;
    if (g) sfg_contacts_begin(g,dt);
    for (int i=0;i<64;i++) {
        contact_life[i].seen=0;
        if (contact_life[i].key) contact_life[i].quiet+=dt;
    }
    for (int i=0;i<count;i++) {
        const AudioContact *c=contacts+i;
        if (!c->key || !isfinite(c->momentum) || c->momentum<0) continue;
        int k=-1,empty=-1;
        for (int j=0;j<64;j++) {
            if (contact_life[j].key==c->key) { k=j;break; }
            if (!contact_life[j].key && empty<0) empty=j;
        }
        if (k<0) {
            if (empty<0) continue; /* do not evict an active pair and retrigger it */
            k=empty;contact_life[k]=(AudioContactLife){.key=c->key};
        }
        AudioContactLife *life=contact_life+k;
        /* A quiet gap beyond retention starts a fresh contact episode. */
        if (!life->seen && life->quiet>hold) life->fired=0;
        float level=isfinite(c->tangent_mps)? .06f*fminf(1,fmaxf(0,c->tangent_mps)/12):0;
        life->scrape=life->seen?fmaxf(life->scrape,level):level;
        float speed=isfinite(c->tangent_mps)?fmaxf(0,c->tangent_mps):0;
        life->speed=life->seen?fmaxf(life->speed,speed):speed;
        life->quiet=0;life->seen=1;
        int routed=g?sfg_contact(g,c->key,c->contact_class,c->material,c->momentum):-1;
        if (c->momentum>0 && !life->fired) {
            if (routed<0) audio_impact(c->fallback_hit);
            else if (routed>0 && c->fallback_hit>tick_impact) tick_impact=c->fallback_hit;
            life->fired=1;
        }
    }
    float scrape=0,best=0;contact_scrape_level=contact_scrape_gain=0;
    for (int i=0;i<64;i++) {
        AudioContactLife *life=contact_life+i;
        if (!life->key) continue;
        if (life->quiet>hold+.1f) { *life=(AudioContactLife){0};continue; }
        float fade=life->quiet<=hold?1:fmaxf(0,1-(life->quiet-hold)/.1f);
        scrape=fmaxf(scrape,life->scrape*fade);
        float level=sfg_scrape_level(g,life->speed);
        if (fade>0 && (contact_scrape_gain==0 || level*fade>best)) {
            best=level*fade;contact_scrape_level=level;contact_scrape_gain=fade;
        }
    }
    g_scrape=scrape;
    if (device) SDL_UnlockAudioDevice(device);
}

static void wall_contact(SDL_AudioDeviceID device, float inward_mps, float tangent_mps, float dt,
                         float mass_tonnes, float forward_normal_dot, int structured) {
    static float cooldown=0, separated=.12f;
    static int armed=1;
    cooldown=fmaxf(0,cooldown-fmaxf(0,dt));
    /* The host currently observes a velocity change, not the original contact lifetime. */
    if(inward_mps<=.001f) {
        separated+=fmaxf(0,dt);
        if(separated>=.12f) armed=1;
    } else separated=0;
    g_scrape=inward_mps>0.001f ? .06f*fminf(1,fmaxf(0,tangent_mps)/12) : 0;
    if(inward_mps>2.5f && cooldown<=0 && armed) {
        float hit = fminf(.45f,(inward_mps-2.5f)*.025f);
        if (!structured || !audio_collision(device, sfg_wall_class(forward_normal_dot),
                                              inward_mps * mass_tonnes)) audio_impact(hit);
        else if (hit > tick_impact) tick_impact = hit; /* replay's existing scalar recording */
        cooldown=.18f; armed=0;
    }
}

void audio_wall_contact(float inward_mps,float tangent_mps,float dt) {
    wall_contact(0,inward_mps,tangent_mps,dt,0,0,0);
}
void audio_wall_contact_event(SDL_AudioDeviceID device, float inward_mps, float tangent_mps,
                              float dt, float mass_tonnes, float forward_normal_dot) {
    wall_contact(device,inward_mps,tangent_mps,dt,mass_tonnes,forward_normal_dot,1);
}

/* piecewise-linear crossfade: full L at/below C_L, full H at/above C_H */
void eng_band_weights(float rpm, float w[3]) {
    w[0] = w[1] = w[2] = 0.0f;
    if (rpm <= ENG_CENTER[0])      w[0] = 1.0f;
    else if (rpm < ENG_CENTER[1]) {
        float t = (rpm - ENG_CENTER[0]) / (ENG_CENTER[1] - ENG_CENTER[0]);
        w[0] = 1.0f - t; w[1] = t;
    } else if (rpm < ENG_CENTER[2]) {
        float t = (rpm - ENG_CENTER[1]) / (ENG_CENTER[2] - ENG_CENTER[1]);
        w[1] = 1.0f - t; w[2] = t;
    } else                         w[2] = 1.0f;
}

/* 6-speed gearbox: rpm-per-speed ratios (index 1..6; [0] unused). Scaled so
 * 6th at full speed_frac sits just under redline (1000 + 25*272 = 7800). */
static const float ENG_GEAR_RATIO[7] = { 0, 130, 82, 56, 41, 32, 25 };
#define ENG_RATIO_SCALE (6800.0f / 25.0f)

void eng_gearbox_step(float speed_frac, float throttle, float dt,
                      int *gear, float *shift_t) {
    /* A revving start can leave the automatic gearbox in neutral at GO. */
    if (*gear < 1) *gear = 1;
    if (*gear > ENG_GEARS) *gear = ENG_GEARS;
    if (*shift_t > 0.0f) {           /* clutch window: cut load, revs sag */
        *shift_t -= dt;
        g_engine.load = 0.0f;
        g_engine.target_rpm += (ENG_IDLE_RPM - g_engine.target_rpm) * 0.18f;
        return;
    }
    float rpm = ENG_IDLE_RPM + speed_frac * ENG_GEAR_RATIO[*gear] * ENG_RATIO_SCALE;
    if (rpm > ENG_UPSHIFT_RPM && *gear < ENG_GEARS) {
        (*gear)++; *shift_t = ENG_SHIFT_S; return;
    }
    if (rpm < ENG_DOWNSHIFT_RPM && *gear > 1) {
        (*gear)--; *shift_t = ENG_SHIFT_S; return;
    }
    if (rpm > ENG_REDLINE_RPM) rpm = ENG_REDLINE_RPM;
    g_engine.target_rpm = rpm;
    g_engine.load = throttle > 0.0f ? 1.0f : 0.0f;
}

typedef struct {
    uint16_t rpm;
    uint8_t throttle_pct;
} NisEngineKnot;

/* Retail 0x7f0238, including the endpoint used by the final span. */
static const NisEngineKnot nis_engine_enter[] = {
    {1043, 30}, {2001, 100}, {3655, 100}, {4835, 100}, {4770, 100},
    {4414, 100}, {4190, 100}, {4109, 100}, {4168, 100}, {4376, 100},
    {4737, 100}, {5253, 100}, {5823, 100}, {6056, 40}, {5799, 0},
    {5503, 0}, {5208, 0}, {4915, 0}, {4628, 0}, {4347, 0},
    {4069, 0}, {3795, 0}, {3527, 0}, {3262, 0}, {3002, 0},
    {2746, 0}, {2494, 0},
};

/* Retail 0x7f02a8, including the endpoint used by the final span. */
static const NisEngineKnot nis_engine_exit[] = {
    {3682, 48}, {3711, 48}, {3746, 49}, {3782, 49}, {3819, 49},
    {3845, 45}, {3833, 40}, {3805, 39}, {3776, 39}, {3711, 26},
    {3557, 16}, {3364, 5}, {3107, 0}, {2850, 0}, {2600, 0},
    {2357, 0}, {2117, 0}, {1989, 27}, {2019, 42}, {2059, 42},
    {2099, 42}, {2140, 42}, {2179, 23}, {2217, 23}, {2114, 0},
    {1874, 0}, {1634, 0}, {1394, 0}, {1154, 0}, {1001, 0},
    {1000, 0},
};

/* Retail 0x7f0328, 27 intervals plus lookahead. */
static const NisEngineKnot nis_engine_5[] = {
    {1000, 0}, {1631, 83}, {2833, 100}, {4250, 100}, {5856, 100}, {6746, 70},
    {6098, 0}, {5970, 30}, {7556, 100}, {9337, 100}, {9939, 100}, {9946, 100},
    {9964, 100}, {9906, 100}, {9348, 16}, {8678, 0}, {7979, 0}, {7267, 0},
    {6551, 0}, {5830, 0}, {5111, 0}, {4395, 0}, {3676, 0}, {2959, 0},
    {2377, 0}, {2137, 0}, {1897, 0}, {1657, 0},
};

/* Retail 0x7f0398, 22 intervals plus lookahead. */
static const NisEngineKnot nis_engine_6[] = {
    {1000, 0}, {1052, 10}, {2010, 96}, {3285, 100}, {4770, 100}, {6427, 100},
    {7965, 90}, {7571, 3}, {6864, 0}, {6219, 10}, {7544, 96}, {9154, 90},
    {8831, 3}, {8154, 0}, {7443, 0}, {6727, 0}, {6008, 0}, {5291, 0},
    {4572, 0}, {3853, 0}, {3137, 0}, {2433, 0}, {2193, 0},
};

/* Retail 0x7f03f8, 19 intervals plus lookahead. */
static const NisEngineKnot nis_engine_7[] = {
    {1037, 47}, {1192, 54}, {1674, 72}, {2496, 85}, {3506, 87}, {4960, 100},
    {6634, 100}, {8375, 97}, {8146, 12}, {7455, 0}, {6741, 0}, {6022, 0},
    {5304, 0}, {4591, 0}, {3872, 0}, {3272, 20}, {2823, 6}, {2302, 0},
    {2062, 0}, {1822, 0},
};

/* Retail 0x7f0448, 67 intervals plus lookahead. */
static const NisEngineKnot nis_engine_8[] = {
    {2476, 100}, {2714, 100}, {2763, 100}, {2747, 100}, {2944, 100}, {3093, 100},
    {3240, 100}, {3393, 100}, {3550, 100}, {3707, 100}, {3868, 100}, {4031, 100},
    {4197, 100}, {4365, 100}, {4535, 100}, {4707, 100}, {4882, 100}, {5058, 100},
    {5230, 100}, {5409, 100}, {5591, 100}, {5773, 100}, {5958, 100}, {6144, 100},
    {6330, 100}, {6518, 100}, {6542, 16}, {6430, 0}, {6328, 14}, {6359, 76},
    {6538, 100}, {6727, 100}, {6916, 100}, {7105, 100}, {7295, 100}, {7485, 100},
    {7675, 100}, {7866, 100}, {8058, 100}, {8234, 90}, {8048, 3}, {7614, 0},
    {7136, 0}, {6689, 0}, {6246, 0}, {5909, 0}, {5722, 0}, {5582, 0},
    {8915, 62}, {9083, 68}, {8884, 6}, {8618, 0}, {8182, 0}, {7646, 0},
    {7014, 0}, {6275, 0}, {5443, 0}, {4696, 0}, {4412, 0}, {4134, 0},
    {3862, 0}, {3595, 0}, {3335, 0}, {3079, 0}, {2829, 0}, {2582, 0},
    {2342, 0}, {2106, 0},
};

/* Retail 0x7f0640, 34 intervals plus lookahead. */
static const NisEngineKnot nis_engine_10[] = {
    {1864, 96}, {3111, 100}, {4570, 100}, {6211, 100}, {7707, 81}, {8127, 47},
    {8455, 49}, {8571, 38}, {8611, 38}, {8650, 38}, {8689, 38}, {8731, 38},
    {8629, 24}, {8023, 0}, {7315, 0}, {6590, 0}, {5879, 0}, {5290, 21},
    {6618, 100}, {6547, 16}, {5839, 0}, {7064, 83}, {7489, 37}, {6814, 0},
    {6098, 0}, {5376, 0}, {4663, 0}, {3947, 0}, {3227, 0}, {2525, 0},
    {2187, 0}, {1947, 0}, {1707, 0}, {1467, 0}, {1227, 0},
};

/* Retail 0x7f06d0, 30 intervals plus lookahead. */
static const NisEngineKnot nis_engine_11[] = {
    {1148, 30}, {2207, 100}, {3517, 100}, {5035, 100}, {6716, 100}, {8489, 100},
    {9788, 100}, {9508, 16}, {8852, 0}, {8161, 0}, {7450, 0}, {6733, 0},
    {6013, 0}, {6603, 60}, {8317, 100}, {8107, 16}, {7414, 0}, {7371, 30},
    {9029, 100}, {9892, 100}, {9783, 70}, {9170, 0}, {8492, 0}, {7793, 0},
    {7077, 0}, {6360, 0}, {5646, 0}, {4927, 0}, {4209, 0}, {3496, 0},
    {2776, 0},
};

/* Retail 0x7f0750, 29 intervals plus lookahead. */
static const NisEngineKnot nis_engine_12[] = {
    {1220, 30}, {2300, 100}, {3634, 100}, {5163, 100}, {6849, 100}, {7537, 42},
    {7288, 21}, {6711, 0}, {5991, 0}, {6775, 83}, {8390, 90}, {8085, 3},
    {8402, 60}, {9433, 70}, {9375, 30}, {9824, 70}, {9844, 30}, {9837, 70},
    {9919, 70}, {9644, 40}, {9840, 60}, {9784, 70}, {9172, 0}, {8492, 0},
    {7795, 0}, {7079, 0}, {6360, 0}, {5649, 0}, {4927, 0}, {4210, 0},
};

/* Curves loaded once from a readable installed executable. */
static NisEngineKnot nis_engine_9[57], nis_engine_13[48];
static NisEngineKnot nis_engine_14[28], nis_engine_15[25];
static int nis_engine_extra_loaded;

static int nis_knots_match(const unsigned char *data, const NisEngineKnot *knots, size_t count) {
    for (size_t i = 0; i < count; i++, data += 4) {
        unsigned rpm = (unsigned)data[0] | (unsigned)data[1] << 8;
        if (rpm != knots[i].rpm || data[2] != knots[i].throttle_pct || data[3]) return 0;
    }
    return 1;
}

static int nis_knots_read(const unsigned char *data, NisEngineKnot *knots, size_t count) {
    for (size_t i = 0; i < count; i++, data += 4) {
        unsigned rpm = (unsigned)data[0] | (unsigned)data[1] << 8;
        if (!rpm || data[2] > 100 || data[3]) return 0;
        knots[i].rpm = (uint16_t)rpm;
        knots[i].throttle_pct = data[2];
    }
    return 1;
}

static int audio_image_header_ok(const unsigned char *data, size_t size) {
    if (!data || size < 64 || data[0] != 'M' || data[1] != 'Z') return 0;
    size_t pe = pe_u32(data + 60);
    return pe <= size - 4 && !memcmp(data + pe, "PE\0\0", 4);
}

int audio_nis_engine_load_image(const unsigned char *data, size_t size) {
    const size_t count8 = sizeof nis_engine_8 / sizeof *nis_engine_8;
    const size_t count10 = sizeof nis_engine_10 / sizeof *nis_engine_10;
    const size_t count12 = sizeof nis_engine_12 / sizeof *nis_engine_12;
    const size_t count9 = sizeof nis_engine_9 / sizeof *nis_engine_9;
    const size_t count13 = sizeof nis_engine_13 / sizeof *nis_engine_13;
    const size_t count14 = sizeof nis_engine_14 / sizeof *nis_engine_14;
    const size_t count15 = sizeof nis_engine_15 / sizeof *nis_engine_15;
    size_t anchor8 = 0, anchor12 = 0;
    unsigned matches8 = 0, matches12 = 0;

    nis_engine_extra_loaded = 0;
    if (!audio_image_header_ok(data, size)) return 0;
    for (size_t i = 0; i + count8 * 4 <= size; i += 4) {
        if (nis_knots_match(data + i, nis_engine_8, count8)) { anchor8 = i; matches8++; }
    }
    for (size_t i = 0; i + count12 * 4 <= size; i += 4) {
        if (nis_knots_match(data + i, nis_engine_12, count12)) { anchor12 = i; matches12++; }
    }
    if (matches8 != 1 || matches12 != 1) return 0;

    size_t offset9 = anchor8 + count8 * 4;
    size_t offset10 = offset9 + ((count9 * 4 + 7) & ~(size_t)7);
    size_t offset13 = anchor12 + count12 * 4;
    size_t offset14 = offset13 + count13 * 4;
    size_t offset15 = offset14 + count14 * 4;
    if (offset10 > size || count10 * 4 > size - offset10 ||
        offset15 > size || count15 * 4 > size - offset15 ||
        !nis_knots_match(data + offset10, nis_engine_10, count10)) return 0;
    if (!nis_knots_read(data + offset9, nis_engine_9, count9) ||
        !nis_knots_read(data + offset13, nis_engine_13, count13) ||
        !nis_knots_read(data + offset14, nis_engine_14, count14) ||
        !nis_knots_read(data + offset15, nis_engine_15, count15)) return 0;
    nis_engine_extra_loaded = 1;
    return 1;
}

int audio_nis_engine_available(unsigned pattern) {
    return nis_engine_extra_loaded && (pattern == 9 || (pattern >= 13 && pattern <= 15));
}

int audio_nis_engine_sample(unsigned pattern, unsigned update, float *out_rpm, float *out_load) {
    const NisEngineKnot *knots;
    unsigned spans;
    switch (pattern) {
    case 3:
        knots = nis_engine_enter;
        spans = sizeof nis_engine_enter / sizeof *nis_engine_enter - 1;
        break;
    case 4:
        knots = nis_engine_exit;
        spans = sizeof nis_engine_exit / sizeof *nis_engine_exit - 1;
        break;
    case 5:
        knots = nis_engine_5;
        spans = sizeof nis_engine_5 / sizeof *nis_engine_5 - 1;
        break;
    case 6:
        knots = nis_engine_6;
        spans = sizeof nis_engine_6 / sizeof *nis_engine_6 - 1;
        break;
    case 7:
        knots = nis_engine_7;
        spans = sizeof nis_engine_7 / sizeof *nis_engine_7 - 1;
        break;
    case 8:
        knots = nis_engine_8;
        spans = sizeof nis_engine_8 / sizeof *nis_engine_8 - 1;
        break;
    case 9:
        if (!nis_engine_extra_loaded) return 0;
        knots = nis_engine_9;
        spans = sizeof nis_engine_9 / sizeof *nis_engine_9 - 1;
        break;
    case 10:
        knots = nis_engine_10;
        spans = sizeof nis_engine_10 / sizeof *nis_engine_10 - 1;
        break;
    case 11:
        knots = nis_engine_11;
        spans = sizeof nis_engine_11 / sizeof *nis_engine_11 - 1;
        break;
    case 12:
        knots = nis_engine_12;
        spans = sizeof nis_engine_12 / sizeof *nis_engine_12 - 1;
        break;
    case 13:
        if (!nis_engine_extra_loaded) return 0;
        knots = nis_engine_13;
        spans = sizeof nis_engine_13 / sizeof *nis_engine_13 - 1;
        break;
    case 14:
        if (!nis_engine_extra_loaded) return 0;
        knots = nis_engine_14;
        spans = sizeof nis_engine_14 / sizeof *nis_engine_14 - 1;
        break;
    case 15:
        if (!nis_engine_extra_loaded) return 0;
        knots = nis_engine_15;
        spans = sizeof nis_engine_15 / sizeof *nis_engine_15 - 1;
        break;
    default:
        return 0;
    }

    /* Retail evaluates phase 1 on the cue update and exits before evaluating
       phase 4 of the final span. That update republishes phase 3. */
    unsigned last = spans * 4 - 2;
    unsigned phase = (update < last ? update : last) + 1;
    const NisEngineKnot *a = &knots[phase / 4], *b = a + 1;
    float t = (phase % 4) * 0.25f;
    float rpm = a->rpm + t * (b->rpm - a->rpm);
    float throttle = a->throttle_pct + t * (b->throttle_pct - a->throttle_pct);
    if (update > last + 1) {
        float decay = (float)(update - (last + 1));
        rpm -= 500.0f * decay;
        throttle -= 15.0f * decay;
    }
    if (!out_rpm || !out_load) return 0;
    *out_rpm = fmaxf(ENG_IDLE_RPM, rpm);
    *out_load = fminf(100.0f, fmaxf(0.0f, throttle)) * 0.01f;
    return 1;
}

int audio_nis_engine_step(unsigned pattern, unsigned update) {
    float rpm, load;
    if (!audio_nis_engine_sample(pattern, update, &rpm, &load)) return 0;
    g_engine.rpm_idle = 1000.0f; g_engine.rpm_redline = 10000.0f;
    g_engine.target_rpm = rpm; g_engine.load = load;
    return 1;
}

/* per-band harmonic recipe: {multiple of the fundamental, amplitude} pairs.
 * low = lumpy idle (sub + fundamental), mid = growl, high = scream. */
typedef struct { float mult, amp; } Harm;
static const Harm ENG_HARM[3][4] = {
    { {0.5f,0.35f}, {1,0.80f}, {2,0.25f}, {3,0.10f} },
    { {1,0.45f},    {2,0.65f}, {3,0.40f}, {4,0.20f} },
    { {2,0.35f},    {3,0.55f}, {4,0.45f}, {6,0.30f} },
};

static unsigned g_rng = 22222;
static float frand(void) { g_rng = g_rng*1664525u + 1013904223u; return (int)(g_rng>>9)/4194304.0f - 1.0f; }

/* auxiliary acoustics (audio-thread state): turbo whine, blow-off valve,
 * overrun exhaust pops */
typedef struct {
    float turbo_phase;
    float hiload;            /* recent-max load, ~150ms decay */
    float bov_env, bov_hp;   /* blow-off hiss envelope + highpass state */
    float pop_env, pop_lp;   /* backfire envelope + lowpass (thump) state */
    float pop_timer;
} AuxAudio;
static AuxAudio g_aux;

void audio_backfire(SDL_AudioDeviceID device, float intensity)
{
    if (!device || intensity <= 0.0f) return;
    if (intensity > 1.0f) intensity = 1.0f;
    SDL_LockAudioDevice(device);
    if (g_aux.pop_env < intensity) g_aux.pop_env = intensity;
    SDL_UnlockAudioDevice(device);
}

/* ---- Ginsu sample bank (.abk) loading ----
 * ABKC header: bank offset u32 @+0x18, bank size u32 @+0x24. The bank ("BNKl")
 * holds PT ("platform") headers: TLV of (tag u8, len u8, value big-endian) —
 * 0x84 sample rate, 0x85 sample count, 0x88 data offset (bank-relative).
 * Stream data = EA-XA mono ADPCM: 15-byte frames (header: coef index high
 * nibble, shift low nibble; 28 nibbles) mixed with 0xEE-marked frames =
 * predictor reseed (2x s16be @+1) + 28 uncompressed s16be samples @+5.
 * All of this was derived from the data and cross-validated: decode is
 * exact at every resync frame and loops come out ~perfectly periodic. */

static const int EAXA_C1[4] = { 0, 240, 460, 392 };
static const int EAXA_C2[4] = { 0, 0, -208, -220 };
static int s16be(const unsigned char *p) { int v = (p[0] << 8) | p[1]; return v > 32767 ? v - 65536 : v; }

static void eaxa_decode(const unsigned char *d, int16_t *out, uint32_t nsamp) {
    int prev = 0, prev2 = 0; uint32_t n = 0;
    while (n < nsamp) {
        if (d[0] == 0xEE) {                       /* uncompressed + reseed */
            uint32_t take = nsamp - n < 28 ? nsamp - n : 28;
            for (uint32_t k = 0; k < take; k++) out[n+k] = (int16_t)s16be(d + 5 + 2*k);
            n += take;
            prev = s16be(d + 1); prev2 = s16be(d + 3);
            d += 61;
        } else {
            int ci = d[0] >> 4, shift = 20 - (d[0] & 15);
            for (int b = 1; b < 15 && n < nsamp; b++) {
                for (int hi = 1; hi >= 0 && n < nsamp; hi--) {
                    int nib = hi ? d[b] >> 4 : d[b] & 15;
                    if (nib > 7) nib -= 16;
                    /* same signed-nibble shift UB as xas_decode: multiply by
                       2^shift instead. shift is 5..20 here, so 1<<shift and
                       the product (|nib| <= 8) both stay well inside int. */
                    int s = ((nib * (1 << shift)) + prev*EAXA_C1[ci] + prev2*EAXA_C2[ci] + 0x80) >> 8;
                    if (s > 32767) { s = 32767; } if (s < -32768) s = -32768;
                    prev2 = prev; prev = s;
                    out[n++] = (int16_t)s;
                }
            }
            d += 15;
        }
    }
}

/* fundamental of a loop by normalized autocorrelation (halving refinement
 * avoids locking onto a multiple of the true period) */
static float loop_base_freq(const int16_t *s, uint32_t n, float rate) {
    double mean = 0; for (uint32_t i = 0; i < n; i++) mean += s[i]; mean /= n;
    int best_lag = 0; double best_r = 0;
    for (int lag = 40; lag < 1500 && (uint32_t)lag < n/2; lag += 2) {
        double num = 0, den = 0;
        for (uint32_t k = 0; k + lag < n; k += 8) {
            double a = s[k] - mean, b = s[k+lag] - mean;
            num += a * b; den += a * a;
        }
        double r = den > 0 ? num / den : 0;
        if (r > best_r) { best_r = r; best_lag = lag; }
    }
    if (!best_lag) return 0;
    for (;;) {   /* prefer the fundamental over its multiples */
        int half = best_lag / 2;
        if (half < 40) break;
        double num = 0, den = 0;
        for (uint32_t k = 0; k + half < n; k += 8) {
            double a = s[k] - mean, b = s[k+half] - mean;
            num += a * b; den += a * a;
        }
        if (den <= 0 || num/den < 0.9 * best_r) break;
        best_lag = half;
    }
    return rate / (float)best_lag;
}

static uint32_t rd32(const unsigned char *p) { return (uint32_t)p[0] | p[1]<<8 | p[2]<<16 | (uint32_t)p[3]<<24; }

/* ---- Gnsu20 native sweep loading (SOUND/ENGINE/GIN_*.gin) ----
 * Header: "Gnsu20", f32 rpm_min/rpm_max @+0x08, u32 n1/n2/total/rate @+0x10.
 * Then (n1+1) u32 sample positions at evenly spaced RPMs (the rpm->position
 * curve; descending for decel recordings), (n2+1) u32 cycle-aligned grain
 * points, then EA-XAS v0 audio: 0x13-byte frames of 32 samples. Frame
 * header u32 LE packs coef index (bits 0-3), hist2 (bits 4-15, as
 * s16 & 0xFFF0), shift (16-19), hist1 (20-31, as s16 & 0xFFF0); both
 * history samples are OUTPUT, so every frame decodes independently.
 * Validated: local fundamental at each rpm marker == rpm/60 Hz.
 * (Frame layout confirmed against vgmstream's ea_xas_decoder.c, used as a
 * format reference like Nikki/OpenNFSTools — no code copied.) */

static void xas_decode(const unsigned char *d, int16_t *out, uint32_t nsamp) {
    uint32_t n = 0;
    while (n < nsamp) {
        uint32_t h = rd32(d);
        int ci = h & 15, shift = (h >> 16) & 15;
        float p2 = (int16_t)(h & 0xFFF0), p1 = (int16_t)((h >> 16) & 0xFFF0);
        out[n++] = (int16_t)p2;
        if (n < nsamp) out[n++] = (int16_t)p1;
        static const float XC1[4] = { 0.0f, 0.9375f, 1.796875f, 1.53125f };
        static const float XC2[4] = { 0.0f, 0.0f, -0.8125f, -0.859375f };
        for (int b = 4; b < 19 && n < nsamp; b++) {
            for (int hi = 1; hi >= 0 && n < nsamp; hi--) {
                int nib = hi ? d[b] >> 4 : d[b] & 15;
                if (nib > 7) nib -= 16;
                /* nib is signed (-8..7): left-shifting it is UB in C even
                   though every real target just sign-extends. Multiplying
                   by 2^12 first gives the identical bit pattern without the
                   UB; the right shift that follows stays on an already-
                   nonnegative-shifted value's implementation-defined (not
                   undefined) arithmetic shift, same as before. */
                float s = (float)((nib * 4096) >> shift) + p1*XC1[ci] + p2*XC2[ci];
                if (s > 32767.0f) { s = 32767.0f; } if (s < -32768.0f) s = -32768.0f;
                p2 = p1; p1 = s;
                out[n++] = (int16_t)s;
            }
        }
        d += 0x13;
    }
}

static void free_sweep(GinsuSweep *s) {
    free(s->samples); free(s->rpm_pos); free(s->grain);
    memset(s, 0, sizeof *s);
}

static int gin_load(const char *path, GinsuSweep *s) {
    AUDIO_LOAD_PROBE();
    FILE *f = n2_data_fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *d = (unsigned char *)malloc((size_t)len);
    if (!d || fread(d, 1, (size_t)len, f) != (size_t)len) { fclose(f); free(d); return 0; }
    fclose(f);
    if (len < 0x20 || memcmp(d, "Gnsu20", 6) != 0) { free(d); return 0; }
    memcpy(&s->rpm_min, d + 8, 4); memcpy(&s->rpm_max, d + 12, 4);
    s->n_rpm = (int)rd32(d + 0x10); s->n_grain = (int)rd32(d + 0x14);
    s->total_samples = rd32(d + 0x18); s->sample_rate = rd32(d + 0x1c);
    long data0 = 0x20 + 4L*(s->n_rpm + 1) + 4L*(s->n_grain + 1);
    long nfr = (long)((s->total_samples + 31) / 32);
    if (s->n_rpm < 2 || s->n_grain < 2 || s->total_samples < 4096 ||
        data0 + nfr*0x13 > len) { free(d); return 0; }
    s->rpm_pos = (uint32_t *)malloc(4u*(s->n_rpm + 1));
    s->grain   = (uint32_t *)malloc(4u*(s->n_grain + 1));
    s->samples = (int16_t *)malloc((size_t)s->total_samples * 2);
    if (!s->rpm_pos || !s->grain || !s->samples) { free_sweep(s); free(d); return 0; }
    for (int i = 0; i <= s->n_rpm; i++)   s->rpm_pos[i] = rd32(d + 0x20 + 4*i);
    for (int i = 0; i <= s->n_grain; i++) s->grain[i]   = rd32(d + 0x20 + 4*(s->n_rpm+1) + 4*i);
    xas_decode(d + data0, s->samples, s->total_samples);
    free(d);
    return 1;
}

/* Native engine recordings, one row per playable car model.
 *
 * The retail data ships 84 Gnsu20 recordings and no car -> recording table:
 * a whole-tree string search finds the GIN_ filenames in nothing but the
 * installer's file list and the executable, and FORMATS.md records the same
 * conclusion. Car identity therefore lives only in these filenames, so every
 * row below is [inferred from filename], cross-checked against two things
 * that are data: the recording's own rpm_min/rpm_max header and the car's
 * GLOBALB powertrain row (idle / redline / rev-limiter RPM). Where a model
 * has no recording whose RPM envelope plausibly covers its engine, it is
 * absent from this table and keeps the CAR_nn bank fallback. See
 * docs/parity/AUDIO.md for the per-car reasoning and the exclusions.
 *
 * Names are compared case-insensitively and the recordings are opened in the
 * same order the previous directory scan produced (acceleration first), so a
 * car that already matched keeps byte-identical PCM. */
typedef struct EngineRecordings { const char *accel, *decel; } EngineRecordings;
static const struct { const char *car; EngineRecordings rec; } ENG_RECORDINGS[] = {
    { "240SX",    { "GIN_Nissan_240SX.gin",     "GIN_240SX_Decel.gin"  } },
    { "350Z",     { "GIN_350Z_01d_shrt2.gin",   ""                     } },
    { "ECLIPSE",  { "GIN_MitsEclipse_2000.gin", "GIN_Eclipse_2000_DCL.gin" } },
    { "FOCUS",    { "GIN_FordFocus_Road.gin",   "GIN_Ford_Focus2_DCL.gin" } },
    { "G35",      { "GIN_G35_350ZX_Comp_v2_AB.gin", "GIN_Infinit_G35_DCL.gin" } },
    { "GOLF",     { "GIN_GTi_Pull_01b_shrt.gin", "GIN_GTi_01b_DCL.gin" } },
    { "HUMMER",   { "GIN_Hummer.gin",           ""                     } },
    { "MIATA",    { "GIN_Mazda_Miata.gin",      "GIN_Mazda_Miata_DCL.gin" } },
    { "RX7",      { "GIN_Mazda_RX7.gin",        "GIN_Mazda_RX7_DCL.gin" } },
    { "RX8",      { "GIN_RX8_Ramp_v1_CD.gin",   "GIN_Mazda_RX8_DCL.gin" } },
    { "SKYLINE",  { "GIN_Nissan_Skyline.gin",   ""                     } },
    { "TT",       { "GIN_VR6_Jetta_M3.gin",     "GIN_VW_Jetta_M3_DCL.gin" } },
};

/* The model's recordings, or NULL when the table has no row for it. */
const EngineRecordings *audio_engine_recordings(const char *carname) {
    for (unsigned i = 0; i < sizeof ENG_RECORDINGS / sizeof ENG_RECORDINGS[0]; i++) {
        size_t k = 0;
        for (; carname[k] && ENG_RECORDINGS[i].car[k]; k++) {
            if (toupper((unsigned char)carname[k]) != ENG_RECORDINGS[i].car[k]) break;
        }
        if (!carname[k] && !ENG_RECORDINGS[i].car[k]) return &ENG_RECORDINGS[i].rec;
    }
    return 0;
}

static int load_ginsu_sweeps(Ginsu20State *g, const char *dataroot, const char *carname) {
    if (g->has_gin_data) {
        free_sweep(&g->accel_sweep);
        if (!g->decel_is_alias) free_sweep(&g->decel_sweep);
        memset(g, 0, sizeof *g);
    }
    const EngineRecordings *rec = audio_engine_recordings(carname);
    if (!rec) return 0;                   /* no authored recording: keep the fallback */
    char dirp[512], path[768];
    snprintf(dirp, sizeof dirp, "%s/SOUND/ENGINE", dataroot);
    snprintf(path, sizeof path, "%s/%s", dirp, rec->accel);
    if (!gin_load(path, &g->accel_sweep)) return 0;
    int n = 1;
    if (rec->decel[0]) {
        snprintf(path, sizeof path, "%s/%s", dirp, rec->decel);
        if (gin_load(path, &g->decel_sweep)) n = 2;
    }
    if (n == 1) { g->decel_sweep = g->accel_sweep; g->decel_is_alias = 1; }
    memset(g->voice, 0, sizeof g->voice);
    g->has_gin_data = 1;
    return n;
}

int audio_load_ginsu_sweeps(const char *dataroot, const char *carname) {
    return load_ginsu_sweeps(&g_engine.gin, dataroot, carname);
}

#define ENG_NBANKS 41   /* SOUND/ENGINE/CAR_00..CAR_40 in the retail data */

int audio_bank_for_car(const char *carname) {
    unsigned h = 5381;   /* djb2 of the car folder name -> stable per-car voice */
    for (const char *c = carname; *c; c++) h = h*33u + (unsigned char)*c;
    return (int)(h % ENG_NBANKS);
}

static void free_band(AudioSampleBand *sb) {
    free(sb->samples); memset(sb, 0, sizeof *sb);
}

/* The mixing rules of a loaded bank and where one engine is in them. */
struct EngineRules {
    const EngineProgram *program;
    EngineProgramState state;
    int wait;                       /* samples until the next step */
    int on[7]; float pitch[7], volume[7], heard[7];
};

static struct EngineRules *rules_new(const EngineProgram *p) {
    struct EngineRules *r = p ? (struct EngineRules *)calloc(1, sizeof *r) : NULL;
    if (r) { r->program = p; ep_reset(&r->state, p); }
    return r;
}
/* `owner`: also drops the program, which opponents share. */
static void rules_free(struct EngineRules **r, int owner) {
    if (*r && owner) ep_free((EngineProgram *)(*r)->program);
    free(*r); *r = NULL;
}

/* `other`: the second file of the pair, which the game gives to the opponents; the recordings are the
 * same, the mixing rules differ. */
static int load_bank(const char *dataroot, int carbank, int other, AudioSampleBand *idle,
                     AudioSampleBand accel[3], AudioSampleBand decel[3], AudioSampleBand *redline, EngineProgram **rules) {
    AUDIO_LOAD_PROBE();
    char path[512];
    snprintf(path, sizeof path, "%s/SOUND/ENGINE/CAR_%02d_ENG_MB_%s.abk", dataroot, carbank, other ? "SPU" : "EE");
    FILE *f = n2_data_fopen(path, "rb");
    if (!f) {
        snprintf(path, sizeof path, "%s/SOUND/ENGINE/CAR_%02d_ENG_MB_%s.abk", dataroot, carbank, other ? "EE" : "SPU");
        f = n2_data_fopen(path, "rb");
    }
    if (!f) return 0;
    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *d = (unsigned char *)malloc((size_t)len);
    if (!d || fread(d, 1, (size_t)len, f) != (size_t)len) { fclose(f); free(d); return 0; }
    fclose(f);
    if (len < 0x40 || memcmp(d, "ABKC", 4) != 0) { free(d); return 0; }
    long boff = rd32(d + 0x18), bsize = rd32(d + 0x24);
    if (boff + bsize > len || memcmp(d + boff, "BNKl", 4) != 0) { free(d); return 0; }
    /* collect the PT headers from the bank TOC */
    struct { uint32_t off, count, rate; } st[16]; int nst = 0;
    for (long p = boff; p < boff + 0x800 - 4 && nst < 16; p++) {
        if (memcmp(d + p, "PT\0\0", 4) != 0) continue;
        uint32_t off = 0, count = 0, rate = 22050;
        long q = p + 4;
        while (q < p + 0x30) {
            int tag = d[q++];
            if (tag == 0xFF || tag == 0xFE) break;
            if (tag == 0xFD) continue;
            int nlen = d[q++]; uint32_t v = 0;
            for (int k = 0; k < nlen; k++) v = v << 8 | d[q++];
            if (tag == 0x84) rate = v;
            else if (tag == 0x85) count = v;
            else if (tag == 0x88) off = v;
        }
        if (count && off) { st[nst].off = off; st[nst].count = count; st[nst].rate = rate; nst++; }
        p += 0x20;
    }
    /* Recordings in every installed bank: idle, three on a closed throttle, three on an open one (low,
       middle, high revs), then the limiter. CAR_02 has no idle and starts with the closed three. */
    if (nst < 7) { free(d); return 0; }
    int first = nst == 7 ? -1 : 0, loaded = 0;
    for (int b = 0; b < (redline ? 8 : 7); b++) {
        AudioSampleBand *sb = b == 0 ? idle : b < 4 ? &decel[b-1] : b < 7 ? &accel[b-4] : redline;
        int si = b == 7 ? nst - 1 : b + first;
        if (si < 0) { loaded++; continue; }
        if (boff + (long)st[si].off >= len) continue;
        sb->samples = (int16_t *)malloc(st[si].count * sizeof(int16_t));
        if (!sb->samples) continue;
        eaxa_decode(d + boff + st[si].off, sb->samples, st[si].count);
        sb->sample_count = st[si].count;
        sb->srate = (float)st[si].rate;
        sb->base_freq = loop_base_freq(sb->samples, sb->sample_count, sb->srate);
        sb->playback_index = 0; sb->volume = 0;
        loaded += b < 7;
    }
    if (rules && loaded == 7) *rules = ep_load(d, len);
    free(d);
    return loaded == 7 ? loaded : 0;
}

static int load_player_bank(const char *dataroot, int carbank, EngineSynthState *e) {
    EngineProgram *program = NULL;
    int n = load_bank(dataroot, carbank, 0, &e->idle_band, e->accel_bands, e->decel_bands, &e->redline_band, &program);
    e->rules = rules_new(program);
    if (!e->rules) ep_free(program);
    return n;
}

int audio_load_engine_bank(const char *dataroot, int carbank) {
    for (int b = 0; b < 3; b++) { free_band(&g_engine.accel_bands[b]); free_band(&g_engine.decel_bands[b]); }
    free_band(&g_engine.idle_band); free_band(&g_engine.redline_band);
    rules_free(&g_engine.rules, 1);
    int n = load_player_bank(dataroot, carbank, &g_engine);
    g_engine.sample_mode = n != 0;
    return n;
}

/* ---- retail player engine: records and layers (SFXCTL_HybridMotor) ----
 * Car group 0x459240 and engine level (0x4594b2) index table 0x7f2230; these are its record
 * numbers for levels 0..3. The class (0x458f00) picks the list of records opponents may use. The same table gives
 * the gear change row (engine_revs.h) for transmission levels 0..3, 0x45c376. */
static const struct { const char *cars; signed char rec[4], sound_class, shift[4]; } ENG_CARS[] = {
    { "PEUGOT PEUGOT106 MIATA",{23, 36, 37, 37}, 0, {0, 1, 2, 3} },
    { "FOCUS CORSA",           {31, 32, 36, 37}, 0, {0, 1, 2, 3} },
    { "COROLLA",               {18,  2, 19, 19}, 0, {0, 1, 2, 3} },
    { "240SX",                 {18,  2, 20, 20}, 0, {0, 1, 2, 3} },
    { "CIVIC",                 {22,  4,  5,  0}, 0, {0, 1, 2, 3} },
    { "HUMMER",                {38, 13, 41, 42}, 2, {12, 13, 14, 15} },
    { "NAVIGATOR ESCALADE",    {39, 13, 41, 41}, 2, {12, 13, 14, 15} },
    { "TIBURON",               {28, 30,  7,  0}, 1, {4, 5, 6, 7} },
    { "TT",                    {28, 30,  7,  0}, 1, {5, 5, 6, 7} },
    { "SENTRA",                {33, 34, 37, 37}, 0, {0, 1, 2, 3} },
    { "CELICA",                {22,  2, 19, 19}, 0, {0, 1, 2, 3} },
    { "IS300",                 {26,  9, 27,  1}, 1, {4, 5, 6, 7} },
    { "SUPRA",                 {26,  9, 27,  1}, 1, {5, 6, 7, 11} },
    { "GOLF A3",               {29, 21, 24, 24}, 0, {0, 1, 2, 3} },
    { "RSX",                   { 4, 40, 20, 20}, 0, {0, 1, 2, 3} },
    { "ECLIPSE 3000GT",        { 6,  7,  8,  8}, 1, {4, 5, 6, 7} },
    { "RX7 RX8",               {10, 11, 11,  1}, 0, {1, 1, 2, 3} },
    { "350Z",                  {25, 26, 27, 27}, 1, {5, 5, 6, 7} },
    { "G35",                   {25, 26, 27, 27}, 1, {4, 5, 6, 7} },
    { "GTO MUSTANGGT",         {14, 12, 12, 35}, 2, {8, 9, 10, 11} },
    { "SKYLINE",               { 9, 27,  1,  1}, 1, {5, 6, 6, 7} },
    { "LANCEREVO8",            {22, 40,  5,  0}, 0, {0, 1, 2, 3} },
    { "IMPREZAWRX",            {15, 16, 17, 17}, 1, {1, 2, 3, 3} },
};

static int engine_car_row(const char *carname) {
    size_t n = strlen(carname);
    for (unsigned i = 0; i < sizeof ENG_CARS / sizeof ENG_CARS[0]; i++)
        for (const char *p = ENG_CARS[i].cars; *p; ) {
            size_t len = strcspn(p, " "), k = 0;
            while (k < len && k < n && toupper((unsigned char)carname[k]) == p[k]) k++;
            if (len == n && k == n) return (int)i;
            p += len; while (*p == ' ') p++;
        }
    return -1;
}
int audio_car_sound_class(const char *carname) {
    int row = engine_car_row(carname);
    return row < 0 ? 0 : ENG_CARS[row].sound_class;
}
int audio_engine_record_index(const char *carname, int level) {
    int row = engine_car_row(carname);
    if (level < 0) { level = 0; } if (level > 3) level = 3;
    return row < 0 ? -1 : ENG_CARS[row].rec[level];
}

static int engine_shift_row(const char *carname, int level) {
    int row = engine_car_row(carname);
    return row < 0 ? level : ENG_CARS[row].shift[level];
}

#define ENG_RECORDS 43
#define ENG_DECELS  37
typedef struct {
    int has_decel, decel, pedal; float rpm_max, rpm_min; int aems_vol, gin_vol; float span, hi[2], lo[2], steady[2]; int cutoff;
} EngNum;
typedef struct {
    struct { int aems, gin, lo, hi; float top, bottom, span, mix_hi[2], mix_lo[2]; } n;
} DecRef;

/* Retail 1.2 tables: engine records at 0x7f0de0 (stride 0x4c), decel records at 0x7f1aa8 (stride 0x34).
 * Original discs keep them protected on disk; then audio_engine_record_builtin supplies the record, or the
 * optional file engine_records.bin in the data folder (tools/engine_records_extract.py) for the exact levels. */
#define ENG_VA      0x7f0de0u
#define ENG_STRIDE  0x4c
#define DEC_VA      0x7f1aa8u
#define DEC_STRIDE  0x34
#define ENG_SIDE_SIZE (ENG_RECORDS*ENG_STRIDE + ENG_DECELS*DEC_STRIDE)

/* A file name at `va` with the given prefix and suffix, or 0. */
static int pe_name(const unsigned char *p, size_t n, uint32_t va, const char *pre,
                   const char *suf, char *out, size_t cap) {
    size_t o = pe_offset(p, n, va), len = 0, pl = strlen(pre), sl = strlen(suf);
    if (!o) return 0;
    while (o + len < n && p[o+len] && len < cap - 1) len++;
    if (o + len >= n || p[o+len] || len < pl + sl ||
        memcmp(p + o, pre, pl) || memcmp(p + o + len - sl, suf, sl)) return 0;
    memcpy(out, p + o, len); out[len] = 0;
    return 1;
}

static float rdf(const unsigned char *p) { uint32_t v = rd32(p); float f; memcpy(&f, &v, 4); return f; }

static int engine_record_parse(const unsigned char *p, size_t n, const unsigned char *side, int index, EngineRecord *out) {
    if (index < 0 || index >= ENG_RECORDS) return 0;
    EngineRecord r; memset(&r, 0, sizeof r);
    char spu[48]; EngNum num; uint32_t gin_va, dgin_va; DecRef dec;
    const unsigned char *eng = pe_at(p, n, ENG_VA, ENG_RECORDS*ENG_STRIDE), *dcl = pe_at(p, n, DEC_VA, ENG_DECELS*DEC_STRIDE);
    if (!eng || !dcl || !pe_name(p, n, rd32(eng + 4), "CAR_00_", ".abk", spu, sizeof spu)) {
        if (!side) return 0;
        eng = side; dcl = side + ENG_RECORDS*ENG_STRIDE;
        if (!pe_name(p, n, rd32(eng + 4), "CAR_00_", ".abk", spu, sizeof spu)) return 0;
    }
    const unsigned char *e = eng + ENG_STRIDE*index;
    if (!pe_name(p, n, rd32(e + 4), "CAR_", ".abk", spu, sizeof spu)) return 0;
    r.bank = atoi(spu + 4); gin_va = rd32(e + 0xc);
    num.has_decel = (int)rd32(e + 0x10); num.decel = (int)rd32(e + 0x14); num.pedal = (int)rd32(e + 0x18);
    num.rpm_max = rdf(e + 0x1c); num.rpm_min = rdf(e + 0x20);
    num.aems_vol = (int)rd32(e + 0x24); num.gin_vol = (int)rd32(e + 0x28);
    num.span = rdf(e + 0x2c);
    for (int k = 0; k < 2; k++) {
        num.hi[k] = rdf(e + 0x30 + 4*k); num.lo[k] = rdf(e + 0x38 + 4*k);
        num.steady[k] = rdf(e + 0x40 + 4*k);
    }
    num.cutoff = (int)rd32(e + 0x48);
    if (num.decel < 0 || num.decel >= ENG_DECELS) return 0;
    const unsigned char *d = dcl + DEC_STRIDE*num.decel;
    dgin_va = rd32(d);
    dec.n.aems = (int)rd32(d + 4); dec.n.gin = (int)rd32(d + 8);
    dec.n.lo = (int)rd32(d + 0xc); dec.n.hi = (int)rd32(d + 0x10);
    dec.n.top = rdf(d + 0x14); dec.n.bottom = rdf(d + 0x18); dec.n.span = rdf(d + 0x1c);
    for (int k = 0; k < 2; k++) {
        dec.n.mix_hi[k] = rdf(d + 0x24 + 4*k); dec.n.mix_lo[k] = rdf(d + 0x2c + 4*k);
    }
    if (!pe_name(p, n, gin_va, "GIN_", ".gin", r.gin, sizeof r.gin) ||
        !pe_name(p, n, dgin_va, "GIN_", ".gin", r.dgin, sizeof r.dgin)) return 0;
    r.has_decel = num.has_decel != 0; r.pedal = num.pedal; r.rpm_max = num.rpm_max; r.rpm_min = num.rpm_min;
    r.aems_vol = num.aems_vol; r.gin_vol = num.gin_vol; r.span = num.span; r.cutoff = num.cutoff;
    r.dec_aems = dec.n.aems; r.dec_gin = dec.n.gin; r.fade_lo = dec.n.lo; r.fade_hi = dec.n.hi;
    r.fade_top = dec.n.top; r.fade_bottom = dec.n.bottom; r.dec_span = dec.n.span;
    for (int k = 0; k < 2; k++) {
        r.hi[k] = num.hi[k]; r.lo[k] = num.lo[k]; r.steady[k] = num.steady[k];
        r.dec_hi[k] = dec.n.mix_hi[k]; r.dec_lo[k] = dec.n.mix_lo[k];
    }
    if (!(r.rpm_max > r.rpm_min) || !(r.span > 0) || !(r.dec_span > 0)) return 0;
    *out = r;
    return 1;
}

/* The recordings of each engine record, SOUND/ENGINE/GIN_<name>.gin: on and off throttle ("" = none).
 * Record n plays with bank CAR_nn; the last two reuse banks 14 and 12. */
static const struct { const char *on, *off; } ENG_FILES[ENG_RECORDS] = {
    { "HondaS2000_Church", "S2000_Church_DCL" },
    { "Ferrari_360", "Ferrari_360_DCL" },
    { "Trueno_AE86", "Trueno_DCL" },
    { "Honda_S2000_5zigen", "Honda_S2000_5zigen_DCL" },
    { "Honda_S2000_Spugen", "Honda_S2000_Spugen_DCL" },
    { "Honda_S2000_spliced", "Honda_S2000_2f2f_DCL" },
    { "MitsEclipse_2000", "Eclipse_2000_DCL" },
    { "Nissan_300ZX_Street", "300ZX_DCL" },
    { "Eclipse_5zigen", "Mits_5zigen_DCL" },
    { "Nissan_Skyline", "" },
    { "Mazda_RX7", "Mazda_RX7_DCL" },
    { "RX8_Ramp_v1_CD", "Mazda_RX8_DCL" },
    { "Mustang_Drag", "Mustang_Drag_DCL" },
    { "Bronco_Comp", "Bronco_DCL" },
    { "MustSal_Ramp_V2_CD", "Mustang_Saleen_DCL" },
    { "WRXSTi_Pull_09", "WRX_STi_DCL" },
    { "WRX_Street", "WRX_Street_DCL" },
    { "WRX_2F2F", "WRX2F2F_DCL" },
    { "Nissan_240SX", "240SX_Decel" },
    { "Toyota_GTS", "Toyota_GTS_DCL" },
    { "Honda_Prelude", "Honda_Prelude_DCL" },
    { "VW_Scirocco", "VW_Scirocco_DCL" },
    { "Honda_S2000_APEX", "HONDA_S2000_Apex_DCL" },
    { "Mazda_Miata", "Mazda_Miata_DCL" },
    { "VW_Drag_GTi", "VW_Drag_GTi_DCL" },
    { "G35_350ZX_Comp_v2_AB", "Infinit_G35_DCL" },
    { "350Z_01d_shrt2", "Infinit_G35_DCL" },
    { "350Z_Jason_shrt2", "Nissan_350ZX_Jason_DCL" },
    { "VR6_Jetta_M3", "VW_Jetta_M3_DCL" },
    { "VW_Cabriolet", "VW_Cab_DCL" },
    { "VR6_Jetta_M4", "VW_Jetta_M4_DCL" },
    { "FordFocus_Road", "Ford_Focus2_DCL" },
    { "FordFocus_comp2", "Ford_Focus2_DCL" },
    { "Protege_Ramp_V2_CD", "Protege_Lev2_DCL" },
    { "Protege_Ramp_Lev2_CD", "Protege_Lev2_DCL" },
    { "Mustang_Nscr_COMP", "Nascar_DCL" },
    { "Cavel_v1_Base", "Cavel_DCL" },
    { "Cavel_v1_Lev1", "Cavel_DCL" },
    { "Hummer", "" },
    { "Porsche_Cayenne", "Porsche_Cayenne_DCL" },
    { "Acura_ITR", "Acura_ITR_DCL" },
    { "MustSal_Ramp_V2_CD", "Mustang_Saleen_DCL" },
    { "Mustang_Drag", "Mustang_Drag_DCL" },
};

static int gin_range(const char *dataroot, const char *name, float *lo, float *hi) {
    char path[1024]; unsigned char h[16];
    if (snprintf(path, sizeof path, "%s/SOUND/ENGINE/%s", dataroot, name) >= (int)sizeof path) return 0;
    FILE *f = n2_data_fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(h, 1, sizeof h, f); fclose(f);
    if (n != sizeof h || memcmp(h, "Gnsu20", 6)) return 0;
    float a = rdf(h + 8), b = rdf(h + 12);
    *lo = fminf(a, b); *hi = fmaxf(a, b);
    return *hi > *lo;
}

/* The record when the executable keeps its table protected, as original discs do: rpm ranges come from the
 * user's recordings, the levels are one common mix for all cars (this project's own round values). */
int audio_engine_record_builtin(const char *dataroot, int index, EngineRecord *out) {
    if (index < 0 || index >= ENG_RECORDS) return 0;
    EngineRecord r = { .bank = index < 41 ? index : index == 41 ? 14 : 12, .pedal = -1, .aems_vol = 18000, .gin_vol = 28000,
        .span = 150, .hi = {.15f, .9f}, .lo = {.85f, .2f}, .steady = {.75f, .15f}, .cutoff = 300,
        .dec_aems = 12000, .dec_gin = 18000, .dec_span = 150, .dec_hi = {.3f, .75f}, .dec_lo = {.8f, .15f},
        .fade_top = .05f, .fade_bottom = .3f };
    float lo, hi;
    snprintf(r.gin, sizeof r.gin, "GIN_%s.gin", ENG_FILES[index].on);
    if (!gin_range(dataroot, r.gin, &lo, &hi)) return 0;
    r.rpm_min = fminf(lo, 1200.0f); r.rpm_max = hi;   /* idle lies below the start of most recordings */
    if (ENG_FILES[index].off[0]) {
        snprintf(r.dgin, sizeof r.dgin, "GIN_%s.gin", ENG_FILES[index].off);
        if (!gin_range(dataroot, r.dgin, &lo, &hi)) return 0;
        r.has_decel = 1; r.fade_lo = (int)lo; r.fade_hi = (int)hi;
    }
    *out = r;
    return 1;
}

static unsigned char *read_exe_path(const char *path, size_t *size) {
    FILE *f = n2_data_fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *d = len > 1024 && len < 64*1024*1024 ? malloc((size_t)len) : NULL;
    if (d && fread(d, 1, (size_t)len, f) != (size_t)len) { free(d); d = NULL; }
    fclose(f);
    *size = d ? (size_t)len : 0;
    return d;
}

/* The user's own speed2.exe, or NULL. The caller frees it. */
static unsigned char *read_exe(const char *dataroot, size_t *size) {
    char path[1024];
    if (snprintf(path, sizeof path, "%s/speed2.exe", dataroot) >= (int)sizeof path) return NULL;
    return read_exe_path(path, size);
}

/* A readable companion can coexist with the installed program. Only
 * the two startup readers use this choice. Neither file is executed. */
static unsigned char *read_audio_reference(const char *dataroot, const char *override, size_t *size) {
    *size = 0;
    if (override && *override) return read_exe_path(override, size);
    char path[1024];
    int n = snprintf(path, sizeof path, "%s/speed2.nocd12.exe", dataroot);
    if (n > 0 && (size_t)n < sizeof path) {
        unsigned char *data = read_exe_path(path, size);
        if (audio_image_header_ok(data, *size)) return data;
        free(data);
        *size = 0;
    }
    return read_exe(dataroot, size);
}

unsigned char *audio_read_reference_image(const char *dataroot, size_t *size) {
    return read_audio_reference(dataroot, getenv("OPENUG2_NIS_EXE"), size);
}

/* ---- echo of the surroundings (echo.h) ----
 * The main thread owns map and fade and publishes place and strength; the callback owns the running graph. */
static EchoGraph echo_graph[ECHO_PLACES];
static EchoMemory echo_memory;
static EchoMap echo_map;
static int echo_disabled;
static EchoFade echo_fade = {.places = ECHO_PLACES_BUILTIN};
static volatile int echo_place = -1;
static volatile float echo_level;
static int echo_running = -1;
static float echo_send;

static unsigned char *read_small(const char *path, long *size) {
    FILE *f = n2_data_fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *d = len > 0 && len < 16*1024*1024 ? malloc((size_t)len) : NULL;
    if (d && fread(d, 1, (size_t)len, f) != (size_t)len) { free(d); d = NULL; }
    fclose(f);
    *size = d ? len : 0;
    return d;
}
void audio_echo_track(SDL_AudioDeviceID adev, const char *dataroot, const char *stem, const unsigned char *track, long size) {
    static int tried;
    char path[1200]; long len = 0;
    /* Wind uses the same path polygons even with the engine echo disabled. */
    echo_disabled=getenv("OPENUG2_NO_ECHO")!=NULL;
    if (!tried && !echo_disabled) {
        EchoGraph graph[ECHO_PLACES]; int found = 0;
        tried = 1;
        for (int i = 0; i < ECHO_PLACES; i++) {
            snprintf(path, sizeof path, "%.1000s/SOUND/FXEDIT/%s.fx", dataroot, ECHO_FILE[i]);
            unsigned char *d = read_small(path, &len);
            if (!d || !echo_graph_read(d, (size_t)len, ECHO_RATE, &graph[i])) { memset(&graph[i], 0, sizeof graph[i]); } else found++;
            free(d);
        }
        size_t n = 0; unsigned char *exe = read_exe(dataroot, &n);
        int own = exe && echo_places_read(pe_at(exe, n, 0x7f3778, 24 * ECHO_PLACES), echo_fade.places);
        free(exe);
        if (adev) SDL_LockAudioDevice(adev);
        memcpy(echo_graph, graph, sizeof echo_graph);
        if (adev) SDL_UnlockAudioDevice(adev);
        printf("echo: %d of %d places, levels %s\n", found, ECHO_PLACES, own ? "from the player's game" : "built in");
    }
    snprintf(path, sizeof path, "%.1000s/TRACKS/ROUTES%.40s/PathsFreeRoam.bin", dataroot, stem);
    unsigned char *paths = read_small(path, &len);
    echo_map_free(&echo_map);
    echo_map_load(&echo_map, track, size, paths, len);
    free(paths);
    echo_fade.started = 0; echo_level = 0;
    if (echo_disabled) echo_place=-1;
    printf("echo: %s has %d zones, %d map cells\n", stem, echo_map.zones, echo_map.rows);
}
void audio_echo(float x, float y, float z, float dt) {
    if (echo_disabled || (!echo_map.rows && !echo_map.zones)) return;
    echo_fade_tick(&echo_fade, &echo_map, x, y, z, dt);
    echo_place = echo_fade.place; echo_level = echo_fade.level;
}

void audio_wind_frame(SDL_AudioDeviceID device, const float position[3], float mps, int view, int reset) {
    if (!device) return;
    int zone=WIND_OPEN;
    /* The track belongs to the game thread. Publish only the resolved zone. */
    if (position) switch (echo_zone_at(&echo_map,position[0],position[1],position[2])) {
        case ECHO_TUNNEL: zone=WIND_TUNNEL; break;
        case ECHO_TUNNEL_SMALL: zone=WIND_OVERPASS; break;
        case ECHO_GARAGE: zone=WIND_GARAGE; break;
    }
    SDL_LockAudioDevice(device);
    sfg_wind_update(g_sfx_game,position!=NULL,mps,view,zone,reset);
    SDL_UnlockAudioDevice(device);
}

static int engine_record_exact(const char *dataroot, int index, EngineRecord *out) {
    AUDIO_LOAD_PROBE();
    char path[1024]; FILE *f; size_t len;
    unsigned char *d = read_exe(dataroot, &len);
    int ok = d != NULL;
    if (ok) {
        unsigned char side[ENG_SIDE_SIZE + 1]; size_t got = 0;
        if (snprintf(path, sizeof path, "%s/engine_records.bin", dataroot) < (int)sizeof path && (f = n2_data_fopen(path, "rb"))) {
            got = fread(side, 1, sizeof side, f); fclose(f);
        }
        ok = engine_record_parse(d, len, got == ENG_SIDE_SIZE ? side : NULL, index, out);
    }
    free(d);
    return ok;
}

int audio_engine_record(const char *dataroot, int index, EngineRecord *out) {
    return engine_record_exact(dataroot, index, out) || audio_engine_record_builtin(dataroot, index, out);
}

/* Trapezoid over the record rpm (curve built at 0x45cf90): 0 up to the decel range, ramps up over
 * `bottom` of it, ramps down over its last `top` fraction. */
static float eng_fade(const EngineRecord *r, float rpm) {
    float lo = (float)r->fade_lo, hi = (float)r->fade_hi, range = hi - lo;
    if (rpm <= lo || rpm >= hi) return 0.0f;
    float up = lo + range * r->fade_bottom, down = hi - range * r->fade_top;
    if (rpm < up) return (rpm - lo) / (up - lo);
    if (rpm > down) return (hi - rpm) / (hi - down);
    return 1.0f;
}

static float eng_slew(float v, float target) {
    return target > v + 0.2f ? v + 0.2f : target < v - 0.2f ? v - 0.2f : target;
}

void audio_engine_mix(const EngineRecord *r, float throttle, float delta, float rpm,
                      float state[2], float out[3]) {
    float T = fminf(1.0f, fmaxf(0.0f, throttle));
    /* retail: accel mix above 30% throttle, decel record's mix below; without a decel record the
     * steady pair below 5% */
    int on = !r->has_decel || T > 0.30f;
    const float *lo = on ? r->lo : r->dec_lo, *hi = on ? r->hi : r->dec_hi;
    float t = fminf(1.0f, fabsf(delta) / (on ? r->span : r->dec_span));
    int steady = !r->has_decel && T <= 0.05f;
    for (int k = 0; k < 2; k++)
        state[k] = eng_slew(state[k], steady ? r->steady[k] : lo[k] + (hi[k] - lo[k]) * t);
    if (!r->has_decel) {
        out[0] = (float)r->aems_vol / 32767.0f * state[0];
        out[1] = (float)r->gin_vol / 32767.0f * state[1];
        out[2] = 0.0f;
        return;
    }
    float g = T + (1.0f - T) * eng_fade(r, rpm);
    state[0] = state[0] * g + 1.0f - g;
    state[1] *= g;
    out[0] = ((float)r->dec_aems + ((float)r->aems_vol - (float)r->dec_aems) * T) / 32767.0f * state[0];
    out[1] = (float)r->gin_vol / 32767.0f * T * state[1];
    out[2] = (float)r->dec_gin / 32767.0f * (1.0f - T) * state[1];
}

/* audio-thread state of the layered engine */
typedef struct {
    EngineRecord rec;
    int tick, started;
    EngineRevs revs; ShiftFeel shift[4]; PedalFeel pedal;
    float hist[4], mix[2], gain[3], want[3], lp_a, lp;
    int limited, rising;            /* sound rpm over 9800; direction of the burble */
    float burble, normal, redline, redline_gain;   /* rpm taken off, layer envelopes, smoothed gain */
} EngHybrid;
static EngHybrid g_hyb;

/* Not limited: the redline is 10000 and a limiter above it goes beyond. */
static float eng_raw_sound_rpm(const EngineSynthState *e) {
    float idle = e->rpm_idle, red = e->rpm_redline;
    if (!(red > idle)) { idle = ENG_IDLE_RPM; red = ENG_REDLINE_RPM; }
    return 1000.0f + 9000.0f * (e->target_rpm - idle) / (red - idle);   /* the drivetrain's, without delay */
}
static float eng_sound_rpm(const EngHybrid *h) {
    return fminf(10000.0f, fmaxf(1000.0f, h->revs.revs - h->burble));
}

static float eng_toward(float v, float to, float step) { return v < to ? fminf(to, v + step) : fmaxf(to, v - step); }

/* The engine on its limiter (0x46f610, 0x46f7d0; applied at 0x45d190), once per 60 Hz update. Above
 * 9800 the ordinary layers fade to 0.15 in 450 ms while the bank's redline loop comes up to 0.85 in
 * 120 ms, both faster in higher gears and at once from the fourth (curve 0x7f0050); leaving takes at
 * most 50 ms. The rpm heard swings 0..200 below the real one in steps of 50. */
static void eng_limiter_update(const EngineSynthState *e, EngHybrid *h, int gear) {
    int have = e->redline_band.sample_count > 0;
    float s = eng_raw_sound_rpm(e), scale = fminf(1.0f, fmaxf(0.0f, (4 - gear) / 4.0f));
    if (!h->started) { h->normal = 1.0f; h->redline = h->burble = 0.0f; h->limited = 0; }
    if (!h->limited && have && !e->shifting && s > 9800.0f) { h->limited = h->rising = 1; h->burble = 0.0f; }
    else if (h->limited && (e->shifting || s < 9800.0f)) { h->limited = 0; h->burble = 0.0f; }
    if (h->limited) {
        h->burble = eng_toward(h->burble, h->rising ? 200.0f : 0.0f, 50.0f);
        if (h->burble >= 200.0f) h->rising = 0; else if (h->burble <= 0.0f) h->rising = 1;
        float ms = scale > 0.0f ? 1000.0f / 60.0f / scale : 1e9f;
        h->normal = eng_toward(h->normal, 0.15f, 0.85f * ms / 450.0f);
        h->redline = eng_toward(h->redline, 0.85f, 0.85f * ms / 120.0f);
    } else {
        h->normal = eng_toward(h->normal, 1.0f, 1.0f / 3.0f);
        h->redline = eng_toward(h->redline, 0.0f, 1.0f / 3.0f);
    }
}

/* Once per 735 samples (60 Hz). */
static void eng_hybrid_update(const EngineSynthState *e, EngHybrid *h) {
    int box = g_sfx_gearbox; box = box < 0 ? 0 : box > 3 ? 3 : box;
    eng_limiter_update(e, h, g_sfx_gear);
    h->started = 1;
    engine_revs_step(&h->revs, &h->shift[box], &h->pedal, eng_raw_sound_rpm(e), e->load, g_sfx_gear, g_road_mps, 1000.0f / 60.0f);
    float s = eng_sound_rpm(h), load = h->revs.load;
    h->hist[3] = h->hist[2]; h->hist[2] = h->hist[1]; h->hist[1] = h->hist[0]; h->hist[0] = h->revs.change;
    if (h->revs.change_now) h->hist[1] = h->hist[2] = h->hist[3] = h->revs.change;
    float mean = 0.25f * (h->hist[0] + h->hist[1] + h->hist[2] + h->hist[3]);
    float rpm = h->rec.rpm_min + (s - 1000.0f) / 9000.0f * (h->rec.rpm_max - h->rec.rpm_min);
    audio_engine_mix(&h->rec, load, mean, rpm, h->mix, h->want);
    for (int k = 0; k < 3; k++) h->want[k] *= h->normal;
    float T = load;
    float fc = h->rec.has_decel ? 24000.0f : T * (24000.0f - (float)h->rec.cutoff) + (float)h->rec.cutoff;
    h->lp_a = fc >= 20000.0f ? 1.0f : 1.0f - expf(-6.2831853f * fc / 44100.0f);
}

static void free_engine_sound(EngineSynthState *e) {
    AUDIO_LOAD_PROBE();
    Ginsu20State *g = &e->gin;
    if (g->has_gin_data) {
        free_sweep(&g->accel_sweep);
        if (!g->decel_is_alias) free_sweep(&g->decel_sweep);
    }
    memset(g, 0, sizeof *g);
    for (int b = 0; b < 3; b++) { free_band(&e->accel_bands[b]); free_band(&e->decel_bands[b]); }
    free_band(&e->idle_band); free_band(&e->redline_band);
    rules_free(&e->rules, 1);
    e->sample_mode = 0; e->hybrid = 0;
}

static void gin_start(Ginsu20State *g) {
    memset(g->voice, 0, sizeof g->voice);
    g->has_gin_data = 1;
}

/* How the revs move around a gear change, for each transmission level, and when pulling away (engine_revs.h). */
static void engine_feel_load(EngHybrid *h, const char *dataroot, const char *carname) {
    size_t n = 0; unsigned char *exe = read_exe(dataroot, &n);
    for (int k = 0; k < 4; k++) {
        h->shift[k] = shift_feel_builtin(k);
        if (exe) shift_feel_read(pe_at(exe, n, 0x7f2860u + 96u * (unsigned)engine_shift_row(carname, k), 96), &h->shift[k]);
    }
    int row = h->rec.pedal;
    h->pedal = pedal_feel_builtin(row < 0 ? 0 : row);
    if (exe && row >= 0 && row < 12) pedal_feel_read(pe_at(exe, n, 0x7f3248u + 20u * (unsigned)row, 20), &h->pedal);
    free(exe);
}

static int load_hybrid(EngineSynthState *e, EngHybrid *h, const char *dataroot, const char *carname, int level) {
    EngineRecord r;
    if (!audio_engine_record(dataroot, audio_engine_record_index(carname, level), &r)) return 0;
    Ginsu20State *g = &e->gin;
    char path[768];
    snprintf(path, sizeof path, "%s/SOUND/ENGINE/%s", dataroot, r.gin);
    if (!gin_load(path, &g->accel_sweep)) return 0;
    snprintf(path, sizeof path, "%s/SOUND/ENGINE/%s", dataroot, r.dgin);
    if (!r.has_decel) { g->decel_sweep = g->accel_sweep; g->decel_is_alias = 1; }
    else if (!gin_load(path, &g->decel_sweep)) { free_sweep(&g->accel_sweep); return 0; }
    gin_start(g);
    if (!load_player_bank(dataroot, r.bank, e)) {
        free_engine_sound(e); return 0;
    }
    e->sample_mode = 1; e->hybrid = 1;
    memset(h, 0, sizeof *h); h->rec = r; h->lp_a = 1.0f;
    engine_feel_load(h, dataroot, carname);
    return 1;
}

/* The callback owns these values; selection resets them under the device lock. */
static float engine_fade = 1.0f, engine_last, engine_tail;
int audio_engine_select(SDL_AudioDeviceID adev, const char *dataroot, const char *carname, int level) {
    static char car[64]; static int lvl = -1, result;
    if (lvl == level && !strcmp(car, carname)) return result;
    EngineSynthState staged = {0}, old = {0};
    EngHybrid hybrid = {0};
    AUDIO_LOAD_PROBE();
    int next = load_hybrid(&staged, &hybrid, dataroot, carname, level) ? 2 : 0;
    if (!next) {
        free_engine_sound(&staged);
        next = load_ginsu_sweeps(&staged.gin, dataroot, carname) != 0;
        if (!next) {
            int bank = audio_bank_for_car(carname);
            next = load_player_bank(dataroot, bank, &staged) != 0;
            if (!next) {
                free_engine_sound(&staged);
                next = load_player_bank(dataroot, 0, &staged) != 0;
            }
            staged.sample_mode = next;
        }
    }
    if (!next) {
        free_engine_sound(&staged);
        snprintf(car, sizeof car, "%s", carname); lvl = level; result = 0;
        return 0;
    }
    if (adev) SDL_LockAudioDevice(adev);
    old.gin = g_engine.gin; old.rules = g_engine.rules; g_engine.rules = staged.rules;
    old.idle_band = g_engine.idle_band; old.redline_band = g_engine.redline_band;
    memcpy(old.accel_bands, g_engine.accel_bands, sizeof old.accel_bands);
    memcpy(old.decel_bands, g_engine.decel_bands, sizeof old.decel_bands);
    g_engine.gin = staged.gin;
    g_engine.idle_band = staged.idle_band; g_engine.redline_band = staged.redline_band;
    memcpy(g_engine.accel_bands, staged.accel_bands, sizeof staged.accel_bands);
    memcpy(g_engine.decel_bands, staged.decel_bands, sizeof staged.decel_bands);
    g_engine.sample_mode = staged.sample_mode;
    g_engine.hybrid = staged.hybrid;
    g_hyb = hybrid;
    engine_tail = engine_last; engine_fade = 0.0f;
    if (adev) SDL_UnlockAudioDevice(adev);
    free_engine_sound(&old);
    snprintf(car, sizeof car, "%s", carname); lvl = level; result = next;
    return result;
}

/* One sample of a native sweep (a: 1=accel, 0=decel) at `rpm`. */
static float gin_voice(Ginsu20State *g, int a, float rpm) {
    return esw_sample(&g->voice[a], a ? &g->accel_sweep : &g->decel_sweep, rpm, 44100);
}

/* One sample of a loop at `ratio` times its recorded pitch. */
static float loop_voice(AudioSampleBand *b, float ratio) {
    if (!b->sample_count) return 0.0f;
    b->playback_index += ratio * (b->srate / 44100.0f);
    while (b->playback_index >= (float)b->sample_count) b->playback_index -= (float)b->sample_count;
    uint32_t i0 = (uint32_t)b->playback_index, i1 = i0 + 1 < b->sample_count ? i0 + 1 : 0;
    float fr = b->playback_index - (float)i0;
    return (b->samples[i0]*(1.0f-fr) + b->samples[i1]*fr) / 32768.0f;
}

/* The recordings mixed by the bank's own rules, which take a step 50 times a second. */
static float rules_voice(EngineSynthState *e, float rpm, float load) {
    struct EngineRules *r = e->rules;
    AudioSampleBand *band[7] = { &e->idle_band, &e->decel_bands[0], &e->decel_bands[1], &e->decel_bands[2],
                                 &e->accel_bands[0], &e->accel_bands[1], &e->accel_bands[2] };
    if (r->wait-- <= 0) {
        r->wait = 44100 / 50 - 1;
        ep_input(&r->state, r->program, EP_IN_REVS, (int32_t)lrintf(fminf(20000.0f, fmaxf(0.0f, rpm))));
        ep_input(&r->state, r->program, EP_IN_LOAD, (int32_t)lrintf(1024.0f * fminf(1.0f, fmaxf(0.0f, load))));
        ep_tick(&r->state, r->program);
        for (int k = 0; k < r->program->voices; k++) {
            EpVoice v = ep_voice(&r->state, r->program, k);
            if (v.recording < 0 || v.recording > 6) continue;     /* 8, the limiter, has its own rule */
            if (v.on && !r->on[v.recording]) band[v.recording]->playback_index = 0;
            r->on[v.recording] = v.on; r->pitch[v.recording] = v.pitch;
            r->volume[v.recording] = v.on ? v.volume : 0;
        }
    }
    float eng = 0.0f;
    for (int k = 0; k < 7; k++) {
        r->heard[k] += (r->volume[k] - r->heard[k]) * 0.005f;    /* no steps */
        band[k]->volume = r->heard[k];
        if (r->heard[k] > 1e-4f) eng += loop_voice(band[k], r->pitch[k]) * r->heard[k];
    }
    return eng;
}

/* One sample of the .abk loops at `rpm`, accel/decel weighted by `load`. */
static float bank_voice(EngineSynthState *e, float rpm, float load, float master) {
    if (e->rules) return rules_voice(e, rpm, load) * master;
    float w[3]; eng_band_weights(rpm, w);
    float eng = 0.0f;
    float wi = (2200.0f - rpm) / 1200.0f;   /* 1 at idle, 0 by 2200 */
    if (wi < 0) { wi = 0; } if (wi > 1) wi = 1;
    AudioSampleBand *ib = &e->idle_band;
    if (!ib->sample_count) wi = 0;
    ib->playback_index += (rpm / ENG_IDLE_RPM) * (ib->srate / 44100.0f);
    while (ib->playback_index >= (float)ib->sample_count)
        ib->playback_index -= (float)ib->sample_count;
    ib->volume = wi * master;
    if (ib->volume > 1e-4f) {
        uint32_t i0 = (uint32_t)ib->playback_index;
        uint32_t i1 = i0 + 1 < ib->sample_count ? i0 + 1 : 0;
        float fr = ib->playback_index - (float)i0;
        eng += (ib->samples[i0]*(1.0f-fr) + ib->samples[i1]*fr) / 32768.0f * ib->volume;
    }
    for (int b = 0; b < 3; b++) {
        float ratio = rpm / ENG_CENTER[b];
        for (int a = 0; a < 2; a++) {
            AudioSampleBand *sb = a ? &e->accel_bands[b] : &e->decel_bands[b];
            sb->playback_index += ratio * (sb->srate / 44100.0f);
            while (sb->playback_index >= (float)sb->sample_count)
                sb->playback_index -= (float)sb->sample_count;
            sb->volume = w[b] * (1.0f - wi)
                       * (a ? load : 1.0f - load) * master;
            if (sb->volume < 1e-4f) continue;
            uint32_t i0 = (uint32_t)sb->playback_index;
            uint32_t i1 = i0 + 1 < sb->sample_count ? i0 + 1 : 0;
            float fr = sb->playback_index - (float)i0;
            float s = (sb->samples[i0]*(1.0f-fr) + sb->samples[i1]*fr) / 32768.0f;
            eng += s * sb->volume;
        }
    }
    return eng;
}

/* ---- opponent engines (opponent_sound.h) ----
 * Up to three banks are shared; each voice has its own cursors into one of them. The main thread
 * writes the targets, the callback owns the rest. */
typedef struct { EngineRecord rec; AudioSampleBand idle, accel[3], decel[3]; EngineProgram *program; } OpponentBank;
typedef struct {
    EngineSynthState bands;
    float rpm_min, rpm_max, detune;
    volatile float revs, load, gain, pitch, cutoff;
    volatile float pan_left, pan_right;
    float cur_revs, cur_load, cur_gain, cur_pitch, lp;
    volatile int burning, strong; volatile float near_;
    int turbo_bank, sound_class;
    RivalMotor motor;
    RivalSurface surface;
    RivalSkid skid;
} OpponentVoice;
static OpponentBank opp_bank[OPS_RECORDS];
static OpponentVoice opp_voice[OPS_VOICES];
static int opp_voices;
static volatile int opp_fresh;          /* samples the last update stays valid for */
static void reset_rival_effects(void) {
    for (int k = 0; k < opp_voices; k++) {
        opp_voice[k].motor = (RivalMotor){0};
        opp_voice[k].surface = (RivalSurface){0};
        opp_voice[k].skid = (RivalSkid){0};
    }
    sfg_rivals_reset(g_sfx_game);
}
/* Install all profiles before starting the audio device. After that the
 * game thread swaps one pointer, only when the race changes the profile. */
typedef struct {
    MixLevels levels;
    OpsMix car[4], rival_nos;
    RivalMix rival_turbo, rival_tyres;
    WindMix wind;
    float wind_reference;
    RainMix rain;
    float rain_reference;
    SceneEffectMix scene;
    HornMix horn;
    PassMix passing;
    float traffic_reference;
    HydraulicMix hydraulic;
    float hydraulic_reference;
    CityAmbienceMix city;
} GameplayMix;
static GameplayMix game_profiles[AUDIO_MIX_COUNT] = {
    [AUDIO_MIX_ROAD] = {.levels = MIX_LEVELS_BUILTIN}
};
static const GameplayMix *game_mix = &game_profiles[AUDIO_MIX_ROAD];
static int mix_available[AUDIO_MIX_COUNT];

static int parse_game_mix(GameplayMix *out, const unsigned char *data, size_t n) {
    *out = (GameplayMix){.levels = MIX_LEVELS_BUILTIN};
    if (!data) return 0;
    int complete = mix_levels_parse(data, n, &out->levels);
    /* Each effect references its own distance law. A missing effect leaves the engine profile usable. */
    rival_mix_parse(data, n, 1, &out->rival_turbo);
    ops_output_distance_parse(data, n, 2, 2, &out->rival_nos);
    rival_mix_parse(data, n, 3, &out->rival_tyres);
    if (wind_mix_parse(data,n,&out->wind))
        out->wind_reference=powf(10.f,-out->wind.engine_db/20.f);
    if (rain_mix_parse(data,n,&out->rain))
        out->rain_reference=powf(10.f,-out->rain.engine_db/20.f);
    scene_effect_mix_parse(data,n,&out->scene);
    int horn=horn_mix_parse(data,n,&out->horn);
    int passing=pass_mix_parse(data,n,&out->passing);
    if (horn || passing) {
        float engine_db=horn ? out->horn.engine_db : out->passing.engine_db;
        out->traffic_reference=powf(10.f,-engine_db/20.f);
    }
    city_ambience_mix_parse(data,n,&out->city);
    if (hydraulic_mix_parse(data,n,&out->hydraulic))
        out->hydraulic_reference=powf(10.f,-out->hydraulic.engine_db/20.f);
    /* The normal map can supply individual classes as before. Switch to
     * a race profile only if all four classes and tyre inputs are usable. */
    for (unsigned k = 0; k < 3; k++) {
        float gain;
        if (!mix_voice_gain(data, n, 1, 6, k, &gain) || !(gain > 0)) complete = 0;
    }
    for (unsigned m = 2; m <= 3; m++) {
        float player, other;
        if (!ops_mix_parse(data, n, m, &out->car[m]) ||
            !mix_output_db(data, n, 1, 0, &player) || !mix_output_db(data, n, m, 0, &other)) {
            complete = 0;
            continue;
        }
        out->car[m].level_db = other - player;
    }
    return complete;
}

static int read_game_mix(GameplayMix *out, const char *root, const char *name) {
    char path[1024];
    int written = snprintf(path, sizeof path, "%s/SOUND/MIXMAPS/%s", root, name);
    if (written < 0 || written >= (int)sizeof path) return 0;
    FILE *f = n2_data_fopen(path, "rb");
    if (!f) return 0;
    static unsigned char data[64 * 1024];
    size_t n = fread(data, 1, sizeof data, f);
    int ok = (n < sizeof data || fgetc(f) == EOF) && !ferror(f);
    fclose(f);
    return ok && parse_game_mix(out, data, n);
}

void audio_mix_levels_load(const char *dataroot) {
    static int tried;
    if (tried || !dataroot) return;
    tried = 1;
    static const char *const files[AUDIO_MIX_COUNT] = {
        [AUDIO_MIX_ROAD] = "MAPOUTPUT.mxb", [AUDIO_MIX_DRIFT] = "MAPOUTPUTDFT.mxb",
        [AUDIO_MIX_DRAG] = "MAPOUTPUTDRG.mxb", [AUDIO_MIX_URL] = "MAPOUTPUTURL.mxb"
    };
    for (unsigned i = 0; i < AUDIO_MIX_COUNT; ++i)
        mix_available[i] = read_game_mix(&game_profiles[i], dataroot, files[i]);
}

void audio_mix_select(SDL_AudioDeviceID device, AudioMixProfile profile) {
    if ((unsigned)profile >= AUDIO_MIX_COUNT || !mix_available[profile]) profile = AUDIO_MIX_ROAD;
    const GameplayMix *next = &game_profiles[profile];
    if (game_mix == next) return;
    if (device) SDL_LockAudioDevice(device);
    game_mix = next;
    sfg_wind_update(g_sfx_game,0,0,0,WIND_OPEN,1);
    sfg_traffic_update(g_sfx_game,NULL,NULL,NULL,0,1);
    sfg_hydraulic_update(g_sfx_game,NULL,0,0,1);
    if (device) SDL_UnlockAudioDevice(device);
}

static int boosted_environment(void) {
    return game_mix==&game_profiles[AUDIO_MIX_DRAG] || game_mix==&game_profiles[AUDIO_MIX_DRIFT];
}

void audio_rain_frame(SDL_AudioDeviceID device,float intensity,float dt,float master,float effects,float engine) {
    if (!device) return;
    SDL_LockAudioDevice(device);
    sfg_rain_update(g_sfx_game,&game_mix->rain,boosted_environment(),master,effects,engine,intensity,dt);
    SDL_UnlockAudioDevice(device);
}

/* An accepted crash camera can replace thunder or a Drag failure.
 * The scene loader and another camera voice keep their stream. */
static int camera_can_start_locked(int playing)
{
    return !playing || scene_effect == SCENE_THUNDER || scene_effect == SCENE_DRAG;
}

AudioSceneStart audio_scene_frame(SDL_AudioDeviceID device, AudioSceneEffects *cue,
                                  const char *root, float dt, float rain, int loading,
                                  int crash_camera, float master, float effects, float speech_volume)
{
    if (!device || !cue || !isfinite(dt) || dt <= 0) return AUDIO_SCENE_NONE;
    SDL_LockAudioDevice(device);
    if (g_audio_menu_only || replay_active || g_audio_sink.fill) {
        SDL_UnlockAudioDevice(device);
        return AUDIO_SCENE_NONE;
    }
    int playing = speech_voice(speech_intro) != 0;
    SceneEffectLevels level = scene_effect_mix_tick(&game_mix->scene, &cue->speech_gate, dt,
                                                    master, effects, speech_volume, speech_playing_locked());
    if (scene_effect == SCENE_THUNDER) scene_effect_gain = level.thunder.gain;
    if (scene_effect == SCENE_CRASH) scene_effect_gain = level.crash.gain;
    int crash = crash_camera && !loading;
    ThunderRequest request = thunder_clock_tick(&cue->clock, &cue->delay_seed,
                                                dt, rain, loading, playing || crash);
    if (scene_effect == SCENE_THUNDER_PENDING || !(game_mix->scene.engine_gain > 0) || !root)
        request = THUNDER_NONE;
    int crash_allowed = crash && root && game_mix->scene.has_crash &&
                        game_mix->scene.engine_gain > 0 && camera_can_start_locked(playing);
    /* Retire completed effects even during a long dry spell. */
    Speech *finished = NULL;
    if (!playing && (scene_effect == SCENE_THUNDER || scene_effect == SCENE_DRAG ||
                     scene_effect == SCENE_CRASH || request == THUNDER_HEAVY)) {
        finished = speech_intro;
        speech_intro = NULL;
        scene_effect = SCENE_INTRO;
    }
    /* The heavy request has no voice. It waits for a higher priority scene. */
    if (request == THUNDER_HEAVY) scene_effect = SCENE_THUNDER_PENDING;
    SDL_UnlockAudioDevice(device);
    if (finished) speech_destroy(finished);
    if (crash && !crash_allowed) return AUDIO_SCENE_NONE;
    if (!crash && request != THUNDER_LIGHT)
        return request == THUNDER_HEAVY ? AUDIO_SCENE_HEAVY : AUDIO_SCENE_NONE;

    /* Load one take outside the lock. Commit the draw only after it starts. */
    SceneDraw next = cue->draw;
    unsigned count = crash ? SPEECH_CRASH_TAKES : SPEECH_THUNDER_TAKES;
    unsigned take = scene_draw(&next, count);
    if (take >= count) return AUDIO_SCENE_NONE;
    Speech *clip = crash ? speech_load_crash_camera(root, take) : speech_load_thunder(root, 0, take);
    if (!clip) return AUDIO_SCENE_NONE;
    SDL_LockAudioDevice(device);
    playing = speech_voice(speech_intro) != 0;
    if ((!crash && (scene_effect == SCENE_THUNDER_PENDING || playing)) ||
        (crash && !camera_can_start_locked(playing)) ||
        !speech_play(clip, 1)) {
        SDL_UnlockAudioDevice(device);
        speech_destroy(clip);
        return AUDIO_SCENE_NONE;
    }
    Speech *old = speech_intro;
    speech_intro = clip;
    scene_effect = crash ? SCENE_CRASH : SCENE_THUNDER;
    scene_effect_gain = crash ? level.crash.gain : level.thunder.gain;
    cue->take = take;
    cue->draw = next;
    SDL_UnlockAudioDevice(device);
    speech_destroy(old);
    return crash ? AUDIO_SCENE_CRASH : AUDIO_SCENE_LIGHT;
}

void audio_traffic_effects_frame(SDL_AudioDeviceID device,const struct TrafficSoundFrame *frame,float dt,int reset) {
    if (!device) return;
    SDL_LockAudioDevice(device);
    sfg_traffic_update(g_sfx_game,frame,&game_mix->horn,&game_mix->passing,dt,reset);
    SDL_UnlockAudioDevice(device);
}

void audio_hydraulic_frame(SDL_AudioDeviceID device,const struct TrafficSoundFrame *frame,
                           const HydraulicSoundStep *steps,int count,int reset) {
    if (!device) return;
    SDL_LockAudioDevice(device);
    if (!frame || !steps || !game_mix->hydraulic.distance.loaded) {
        sfg_hydraulic_update(g_sfx_game,NULL,0,0,reset);
    } else if (count>0) {
        const float *car=frame->local[0].pos;
        TrafficPosition p=traffic_position(car[0]-frame->eye[0],car[1]-frame->eye[1],
            frame->look[0]-frame->eye[0],frame->look[1]-frame->eye[1]);
        int level=hydraulic_level(&game_mix->hydraulic,p,frame->master,frame->effects);
        /* A display frame can contain several driving ticks. Consume every
         * transition in order, even a bounce that ends before the last tick. */
        for (int i=0;i<count;i++)
            sfg_hydraulic_update(g_sfx_game,steps[i].status,steps[i].force,level,reset && !i);
    } else if (reset) {
        sfg_hydraulic_update(g_sfx_game,NULL,0,0,1);
    }
    SDL_UnlockAudioDevice(device);
}

const CityAmbienceMix *audio_city_mix(void) { return &game_mix->city; }

const OpsMix *audio_opponent_mix(const char *dataroot) {
    audio_mix_levels_load(dataroot);
    return &game_mix->car[2];
}
const OpsMix *audio_opponent_nitrous_mix(void) { return &game_mix->rival_nos; }
const OpsMix *audio_opponent_turbo_mix(void) { return &game_mix->rival_turbo.distance; }
const OpsMix *audio_opponent_tyre_mix(void) { return &game_mix->rival_tyres.distance; }
const OpsMix *audio_traffic_mix(const char *dataroot) {
    audio_mix_levels_load(dataroot);
    return &game_mix->car[3];
}

static const OpsLists *opponent_lists(const char *dataroot) {
    static OpsLists lists; static int tried;
    if (tried) return &lists;
    tried = 1;
    size_t len; unsigned char *d = read_exe(dataroot, &len);
    if (d) {
        static const uint32_t va[OPS_CLASSES] = {0x7ecaa8, 0x7ecae4, 0x7ecb14};
        const unsigned char *at[OPS_CLASSES];
        for (int c = 0; c < OPS_CLASSES; c++) at[c] = pe_at(d, len, va[c], 4 * (OPS_LIST_MAX + 1));
        if (!ops_lists_parse(at, ENG_RECORDS, &lists)) lists.loaded = 0;
    }
    free(d);
    return &lists;
}

static void free_opponent_banks(OpponentBank *b) {
    for (int i = 0; i < OPS_RECORDS; i++) {
        free_band(&b[i].idle);
        for (int k = 0; k < 3; k++) { free_band(&b[i].accel[k]); free_band(&b[i].decel[k]); }
        ep_free(b[i].program); b[i].program = NULL;
    }
}

int audio_opponents_select(SDL_AudioDeviceID adev, const char *dataroot, const char *const *cars, int n) {
    static char key[OPS_VOICES][64]; static int keyed;
    if (n > OPS_VOICES) n = OPS_VOICES;
    if (n < 0 || !audio_opponent_mix(dataroot)->loaded) n = 0;
    int same = n == keyed;
    for (int k = 0; k < n && same; k++) same = !strcmp(key[k], cars[k]);
    if (same) return opp_voices;
    static OpponentVoice voice[OPS_VOICES];
    OpponentBank bank[OPS_RECORDS], old[OPS_RECORDS];
    int own[OPS_VOICES], cls[OPS_VOICES], use[OPS_VOICES], record[OPS_RECORDS];
    memset(voice, 0, sizeof voice); memset(bank, 0, sizeof bank);
    for (int k = 0; k < n; k++) {
        own[k] = audio_engine_record_index(cars[k], 0);   /* opponents are drawn and driven stock */
        voice[k].turbo_bank = turbo_sound_select(cars[k], 0); /* own model, even with a shared engine recording */
        cls[k] = own[k] < 0 ? 0 : ENG_CARS[engine_car_row(cars[k])].sound_class;
        voice[k].sound_class = cls[k];
        snprintf(key[k], sizeof key[k], "%s", cars[k]);
    }
    keyed = n;
    const OpsLists *lists = opponent_lists(dataroot);
    static uint32_t field;      /* retail draws from the game's random numbers; here each new field draws anew */
    int count = lists->loaded ? ops_assign_listed(lists, own, cls, n, ++field * 2654435769u, record, use)
                              : ops_assign(own, n, record, use);
    int ok[OPS_RECORDS] = {0};
    for (int i = 0; i < count; i++)
        ok[i] = audio_engine_record(dataroot, record[i], &bank[i].rec) &&
                load_bank(dataroot, bank[i].rec.bank, 1, &bank[i].idle, bank[i].accel, bank[i].decel, NULL, &bank[i].program);
    for (int k = 0; k < n; k++) {
        if (use[k] < 0 || !ok[use[k]]) continue;
        OpponentVoice *v = &voice[k]; OpponentBank *b = &bank[use[k]];
        v->bands.idle_band = b->idle; v->bands.sample_mode = 1;
        memcpy(v->bands.accel_bands, b->accel, sizeof b->accel);
        memcpy(v->bands.decel_bands, b->decel, sizeof b->decel);
        v->bands.rules = rules_new(b->program);
        v->rpm_min = b->rec.rpm_min; v->rpm_max = b->rec.rpm_max; v->detune = ops_detune(k);
        v->pitch = v->cur_pitch = 1; v->cutoff = OPS_CUTOFF_OPEN;
    }
    struct EngineRules *rules[OPS_VOICES];
    if (adev) SDL_LockAudioDevice(adev);
    sfg_rivals_reset(g_sfx_game);
    for (int k = 0; k < OPS_VOICES; k++) rules[k] = opp_voice[k].bands.rules;
    memcpy(old, opp_bank, sizeof old); memcpy(opp_bank, bank, sizeof bank);
    memcpy(opp_voice, voice, sizeof opp_voice);
    opp_voices = n; opp_fresh = 0;
    if (adev) SDL_UnlockAudioDevice(adev);
    for (int k = 0; k < OPS_VOICES; k++) rules_free(&rules[k], 0);
    free_opponent_banks(old);
    return n;
}

void audio_opponent_pan(int k, float bearing) {
    if (k < 0 || k >= opp_voices) return;
    float left, right; audio_pan_gains(bearing, &left, &right);
    opp_voice[k].pan_left = left; opp_voice[k].pan_right = right;
}

void audio_opponent_nitrous(int k, int active, int strong, float near_) {
    if (k < 0 || k >= opp_voices) return;
    opp_voice[k].burning = active != 0; opp_voice[k].strong = strong; opp_voice[k].near_ = near_;
}

void audio_opponent_turbos(const RivalMotion *motion, const float *distance_gain, int count, float dt) {
    if (!opp_voices || !(dt > 0)) return;
    SfxGame *g = g_sfx_game;
    const RivalMix *mix = &game_mix->rival_turbo;
    if (!g || g_audio_menu_only || g_audio_sink.fill || replay_active) {
        reset_rival_effects();
    } else for (int k = 0; k < opp_voices; k++) {
        OpponentVoice *v = &opp_voice[k];
        RivalMotorFrame frame;
        if (!mix->distance.loaded || k >= count || !motion || !distance_gain || v->turbo_bank < 0 ||
            !rival_motor_step(&v->motor, &motion[k], dt, &frame)) {
            v->motor = (RivalMotor){0};
            sfg_rival_update(g, k, NULL);
            continue;
        }
        SfgRivalInput in = {.enabled=1, .bank=v->turbo_bank, .rpm=frame.rpm, .shifting=frame.phase!=0,
                            .torque=frame.torque, .demand=frame.demand, .dt=dt};
        for (int j = 0; j < 3; j++)
            in.gain[j] = g_engine.master_volume * distance_gain[k] * mix->gain[j];
        sfg_rival_update(g, k, &in);
    }
}

void audio_opponent_tyre(int k, const RivalTyrePose *p, int drift, float distance_gain, float dt) {
    if (k < 0 || k >= opp_voices) return;
    OpponentVoice *v = &opp_voice[k];
    SfxGame *g = g_sfx_game;
    const RivalMix *mix = &game_mix->rival_tyres;
    if (!p || !g || !mix->distance.loaded || g_audio_menu_only || g_audio_sink.fill || replay_active) {
        v->surface = (RivalSurface){0};
        v->skid = (RivalSkid){0};
        sfg_rival_tyre_update(g,k,NULL);
        return;
    }
    int material = rival_tyre_surface(&v->surface,p->ground);
    float ground = rival_tyre_ground_gain(p->contact_mask & 5u,material);
    float gain = g_sfx_master * g_tire_gain * distance_gain * ground;
    /* A rival publishes whole mph. The common tyre graph takes metres per second. */
    RivalSkidInput empty = {0};
    int tune = tyre_tune_pick(drift,v->sound_class==2);
    RivalSkidLevel level = rival_skid_step(&v->skid,p,p->wheels ? p->wheels : &empty,tune,dt);
    SfgRivalTyreInput in = {.bank=tys_select(v->sound_class,drift), .loose=rival_tyre_loose(v->surface.id[0]),
                           .speed=truncf(p->speed*2.237f)/2.237f, .spin=level.spin/1024.f,
                           .limit=level.limit/1024.f, .side=level.drag/1024.f};
    for (int j=0;j<3;j++) in.gain[j] = gain * mix->gain[j];
    sfg_rival_tyre_update(g,k,&in);
}

void audio_opponent_set(int k, float revs, float load, float gain, float pitch, float cutoff) {
    if (k < 0 || k >= opp_voices) return;
    OpponentVoice *v = &opp_voice[k];
    v->revs = revs; v->load = load; v->gain = gain; v->pitch = pitch; v->cutoff = cutoff;
    opp_fresh = 44100 / 4;
}

/* Adds every audible opponent to the float mix. A stopped host (menus, loading) fades them out. */
static void opponents_render(float *mix, int n, float master) {
    int fresh = opp_fresh;
    for (int k = 0; k < opp_voices; k++) {
        OpponentVoice *v = &opp_voice[k];
        float gain = fresh > 0 ? v->gain * master * 0.707f : 0.0f, revs = v->revs, load = v->load, pitch = v->pitch;
        if (!v->bands.sample_mode || (gain < 1e-4f && v->cur_gain < 1e-4f)) {
            v->cur_revs = revs; v->cur_load = load; v->cur_pitch = pitch; v->cur_gain = 0; v->lp = 0;
            continue;
        }
        float left = g_audio_spatial_enabled ? v->pan_left : 1, right = g_audio_spatial_enabled ? v->pan_right : 1;
        if (left == 0 && right == 0) left = right = 1;
        float a = v->cutoff >= 20000.0f ? 1.0f : 1.0f - expf(-6.2831853f * v->cutoff / 44100.0f);
        for (int i = 0; i < n; i++) {
            v->cur_revs += (revs - v->cur_revs) * 0.0002f;   /* same inertia as the player's engine */
            v->cur_load += (load - v->cur_load) * 0.0005f;
            v->cur_gain += (gain - v->cur_gain) * 0.001f;
            v->cur_pitch += (pitch - v->cur_pitch) * 0.001f;
            float rpm = (v->rpm_min + v->cur_revs * (v->rpm_max - v->rpm_min)) * v->detune * v->cur_pitch;
            v->lp += (bank_voice(&v->bands, rpm, v->cur_load, 1.0f) - v->lp) * a;
            float sample = v->lp * v->cur_gain * 32767.0f;
            if (output_channels == 2) { mix[2*i] += sample * left; mix[2*i+1] += sample * right; }
            else mix[i] += sample;
        }
    }
    opp_fresh = fresh > n ? fresh - n : 0;
}

/* ---- traffic engines (traffic_sound.h) ---- */
typedef struct {
    volatile unsigned serial;
    volatile float rate, volume, gain;
    volatile float pan_left, pan_right;
    unsigned cur_serial;
    float cur_rate, cur_volume, cur_gain, target, step;
    double at;
} TrafficVoice;
static TrsBank trf_bank;
static int16_t *trf_loop[TRS_LOOPS];
static TrafficVoice trf_voice[TRS_VOICES];
static volatile int trf_fresh;

const TrsBank *audio_traffic_open(SDL_AudioDeviceID adev, const char *dataroot) {
    static int tried;
    if (tried || !dataroot) return &trf_bank;
    tried = 1;
    char path[1024]; TrsBank bank; int16_t *loop[TRS_LOOPS] = {0};
    if (snprintf(path, sizeof path, "%s/SOUND/IG_GLOBAL/TRAFFIC_MB.abk", dataroot) >= (int)sizeof path) return &trf_bank;
    FILE *f = n2_data_fopen(path, "rb");
    if (!f) return &trf_bank;
    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
    /* Zeroed room behind the file: a damaged stream may be longer than its frame count says. */
    unsigned char *d = len > 0 && len < 1 << 24 ? calloc(1, (size_t)len + 61 * (TRS_LOOP_MAX / 28 + 1)) : NULL;
    int ok = d && fread(d, 1, (size_t)len, f) == (size_t)len && trs_parse(d, (size_t)len, &bank);
    fclose(f);
    for (int k = 0; k < TRS_LOOPS && ok; k++) {
        loop[k] = malloc(bank.loop[k].frames * sizeof *loop[k]);
        if (loop[k]) eaxa_decode(d + bank.loop[k].at, loop[k], bank.loop[k].frames);
        else ok = 0;
    }
    free(d);
    if (!ok) { for (int k = 0; k < TRS_LOOPS; k++) free(loop[k]); return &trf_bank; }
    if (adev) SDL_LockAudioDevice(adev);
    memcpy(trf_loop, loop, sizeof loop); trf_bank = bank;
    if (adev) SDL_UnlockAudioDevice(adev);
    return &trf_bank;
}

void audio_traffic_pan(int k, float bearing) {
    if (k < 0 || k >= TRS_VOICES) return;
    float left, right; audio_pan_gains(bearing, &left, &right);
    trf_voice[k].pan_left = left; trf_voice[k].pan_right = right;
}

void audio_traffic_set(int k, unsigned serial, float rate, float volume, float gain) {
    if (k < 0 || k >= TRS_VOICES) return;
    TrafficVoice *v = &trf_voice[k];
    v->rate = rate; v->volume = volume; v->gain = gain; v->serial = serial;
    trf_fresh = 44100 / 4;
}

static void traffic_render(float *mix, int n, float master) {
    if (!trf_bank.loaded) return;
    int fresh = trf_fresh;
    for (int k = 0; k < TRS_VOICES; k++) {
        TrafficVoice *v = &trf_voice[k];
        unsigned serial = v->serial;
        float gain = fresh > 0 && serial == v->cur_serial ? v->gain * master * 0.707f : 0.0f, rate = v->rate;
        if (gain < 1e-4f && v->cur_gain < 1e-4f) {      /* silent: a waiting new engine starts here */
            v->cur_gain = 0;
            if (serial != v->cur_serial) { v->cur_serial = serial; v->at = 0; v->cur_rate = rate; v->cur_volume = v->target = v->step = 0; }
            continue;
        }
        /* 0x720f32: the speed volume moves in a straight line over 200 units; [inferred] milliseconds */
        float target = v->volume;
        if (target != v->target) { v->target = target; v->step = fabsf(target - v->cur_volume) / (.2f * 44100); }
        float left = g_audio_spatial_enabled ? v->pan_left : 1, right = g_audio_spatial_enabled ? v->pan_right : 1;
        if (left == 0 && right == 0) left = right = 1;
        const TrsLoop *l = &trf_bank.loop[v->cur_serial % TRS_LOOPS];
        const int16_t *s = trf_loop[v->cur_serial % TRS_LOOPS];
        double step = l->rate / 44100.0;
        for (int i = 0; i < n; i++) {
            v->cur_gain += (gain - v->cur_gain) * 0.001f;
            v->cur_rate += (rate - v->cur_rate) * 0.001f;
            v->cur_volume = v->cur_volume < v->target ? fminf(v->target, v->cur_volume + v->step) : fmaxf(v->target, v->cur_volume - v->step);
            uint32_t a = (uint32_t)v->at, b = a + 1 < l->frames ? a + 1 : 0;
            float t = (float)(v->at - a);
            float sample = ((float)s[a] + (float)(s[b] - s[a]) * t) * v->cur_volume * v->cur_gain;
            if (output_channels == 2) { mix[2*i] += sample * left; mix[2*i+1] += sample * right; }
            else mix[i] += sample;
            v->at += v->cur_rate * step;
            if (v->at >= l->frames) v->at = fmod(v->at, l->frames);
        }
    }
    trf_fresh = fresh > n ? fresh - n : 0;
}

/* Final mix: engine, effects, music and speech are summed in floats and clamped once. Each bus
 * renderer adds into a zeroed int16 scratch block that is then added to the accumulator. */
#define MIX_CAP 65536
/* One trim for every bus, as high as 0.1% of clipped samples allows. In the game: engine 0..limiter at
 * full throttle plus a song, both at their map levels. Menus have no engine and keep their own. */
#ifndef MIX_TRIM_GAME
#define MIX_TRIM_GAME 1.0f
#endif
#define MIX_TRIM_MENU 0.84f
static float g_mix[MIX_CAP * 2];
static int16_t g_bus[MIX_CAP * 2];

/* Each continuous pair follows the engine's bearing. Valve releases are centered.
 * The two mono scratch buffers fit the same space as one stereo bus. */
static void mix_rival_effects(SfxGame *g, int n) {
    int fresh = opp_fresh;
    if (!g || !opp_voices || fresh <= 0) return;
    int frames = fresh < n ? fresh : n;
    int16_t *pan = g_bus, *center = g_bus + frames;
    memset(g_bus, 0, (size_t)frames * 2 * sizeof *g_bus);
    for (int k = 0; k < opp_voices; k++) {
        if (!sfg_rival_render(g, k, pan, center, frames)) continue;
        float left = g_audio_spatial_enabled ? opp_voice[k].pan_left : 1;
        float right = g_audio_spatial_enabled ? opp_voice[k].pan_right : 1;
        if (left == 0 && right == 0) left = right = 1;
        for (int i = 0; i < frames; i++) {
            if (output_channels == 2) {
                g_mix[2*i] += .707f * (pan[i] * left + center[i]);
                g_mix[2*i+1] += .707f * (pan[i] * right + center[i]);
            } else g_mix[i] += .707f * (pan[i] + center[i]);
            pan[i] = center[i] = 0;
        }
    }
    if (fresh <= n) reset_rival_effects();
}

/* The replay gameplay bus runs at one quarter of the output rate in Slow.
 * Endpoints and phase live on the callback thread; the mode is published without
 * taking the audio-device lock from the render thread. */
static SDL_atomic_t replay_slow_requested;
static struct { float from[2], to[2]; int phase, valid, slow; } replay_rate;   /* one pair per output channel */
static float replay_samples[(MIX_CAP / 4 + 2) * 2];
void audio_replay_slow(int slow) { SDL_AtomicSet(&replay_slow_requested, !!slow); }
static void replay_rate_reset(void) { memset(&replay_rate, 0, sizeof replay_rate); }


static void mix_bus_at(int n, float gain) {
    for (int i = 0; i < n; i++) {
        if (output_channels == 2) { g_mix[2*i] += g_bus[i] * gain; g_mix[2*i+1] += g_bus[i] * gain; }
        else g_mix[i] += g_bus[i] * gain;
        g_bus[i] = 0;
    }
}
static void mix_bus(int n) { mix_bus_at(n, 1.0f); }

static void mix_stereo_bus(int n, float gain) {
    for (int i = 0; i < 2 * n; i++) { g_mix[i] += g_bus[i] * gain; g_bus[i] = 0; }
}
static void mix_music(int n, int menu, float gain) {
    int stereo = output_channels == 2 && g_music_render_stereo;
    AudioStreamRender render = stereo ? g_music_render_stereo : g_music_render;
    if (render && render(g_music_user, g_bus, n, menu ? g_music_gain_menu : g_music_gain_game)) gain = 1;
    if (stereo) mix_stereo_bus(n, gain);
    else mix_bus_at(n, gain);
}
static void mix_speech(int n, int intro) {
    /* Hold live scene effects at their current position during replay. */
    if (intro && scene_effect && replay_active) return;
    float gain = 1;
    if (intro && scene_effect == SCENE_DRAG) gain = g_sfx_master * scene_effect_gain;
    if (intro && (scene_effect == SCENE_THUNDER || scene_effect == SCENE_CRASH))
        gain = g_sfx_master > 0 ? scene_effect_gain : 0;
    if (output_channels == 2) {
        if (intro) speech_render_stereo(speech_intro, g_bus, n);
        else {
            for (int cue = 0; cue < SPEECH_CUE_COUNT; cue++) speech_render_stereo(g_speech[cue], g_bus, n);
            speech_render_stereo(speech_clip_active, g_bus, n);
        }
        mix_stereo_bus(n, gain);
    } else {
        if (intro) speech_render(speech_intro, g_bus, n); else audio_speech_mix(g_bus, n);
        mix_bus_at(n, gain);
    }
}

/* Peak guard for sums that no fixed trim can hold, such as several traffic engines beside the car (3-5% of
 * samples clipped). [deviation] The whole mix steps back within 2 ms and returns over a third of a second,
 * so the levels between the buses stay as the mix map sets them; below full scale it does nothing. */
static float g_mix_guard = 1.0f;
static void mix_out(int16_t *out, int n, float trim) {
    float peak = 0, from = g_mix_guard;
    for (int i = 0; i < n * output_channels; i++) peak = fmaxf(peak, fabsf(g_mix[i]) * trim);
    float to = fminf(from + (1 - from) * fminf(1, n / (44100 * .33f)), peak > 32000 ? 32000 / peak : 1);
    int ramp = to < from && n > 88 ? 88 : n;
    g_mix_guard = to;
    for (int i = 0; i < n; i++) {
        float gain = trim * (i < ramp ? from + (to - from) * (float)(i + 1) / (float)ramp : to);
        for (int c = 0; c < output_channels; c++) {
            int k = i * output_channels + c;
            float v = g_mix[k] * gain;
            if (v > 32767.0f) { v = 32767.0f; } if (v < -32768.0f) v = -32768.0f;
            out[k] = (int16_t)v;
        }
    }
}

typedef struct { float hit, lp, hit_lp, scrape, scrape_lp, hp; double sq; } RoadAudio;
static RoadAudio road_audio;
/* The bank rules sit behind pointers the copies below share, so their contents are kept as well. */
static void rules_keep(struct EngineRules *kept, int back) {
    for (int k = 0; k <= OPS_VOICES; k++) {
        struct EngineRules *r = k ? opp_voice[k - 1].bands.rules : g_engine.rules;
        if (r && back) *r = kept[k]; else if (r) kept[k] = *r;
    }
}
/* The paused live mixer retains its voices; replay uses the same banks with another voice pool. */
void audio_replay(SDL_AudioDeviceID device, int mode) {
    static EngineSynthState engine;
    static EngHybrid hybrid;
    static OpponentVoice opponents[OPS_VOICES];
    static struct EngineRules rules[OPS_VOICES + 1];
    static TrafficVoice traffic[TRS_VOICES];
    static int opponent_fresh, traffic_fresh;
    static unsigned random;
    static SfxGame *effects;
    static AuxAudio aux;
    static RoadAudio road;
    static float saved[8], saved_tyre[2][2][3];
    static int saved_surface_valid, saved_surface[2], saved_turbo, saved_nos, saved_variant;
    if (!device) return;
    SDL_LockAudioDevice(device);
    replay_rate_reset();
    if (!mode) audio_replay_slow(0);
    if (mode) g_audio_spatial_enabled=0;
    if (mode == 1 && !replay_active) {
        rules_keep(rules, 0);
        engine = g_engine; hybrid = g_hyb; aux = g_aux; road = road_audio;
        memcpy(opponents,opp_voice,sizeof opponents);memcpy(traffic,trf_voice,sizeof traffic);
        opponent_fresh=opp_fresh;traffic_fresh=trf_fresh;random=g_rng;
        saved[0] = g_hit; saved[1] = g_skid; saved[2] = g_scrape;
        saved[3] = g_road_vol; saved[4] = g_road_mps; saved[5] = g_sfx_gear;
        saved[6]=contact_scrape_level;saved[7]=contact_scrape_gain;
        for (int i = 0; i < 12; i++) saved_tyre[i/6][i/3%2][i%3] = g_tyre[i/6][i/3%2][i%3];
        saved_surface_valid=g_road_surface_valid; saved_surface[0]=g_road_surface[0]; saved_surface[1]=g_road_surface[1];
        saved_turbo=g_turbo_present; saved_nos=g_nitrous_active; saved_variant=g_nitrous_variant;
        effects=g_sfx_game;
        if (!sfg_replay(effects, 1)) g_sfx_game=NULL;
        replay_active = 1;
    }
    if (replay_active && mode) {
        sfg_replay(g_sfx_game, 2);
        reset_rival_effects();
        memset(&g_aux, 0, sizeof g_aux); memset(&road_audio, 0, sizeof road_audio);
        g_hit = g_skid = g_scrape = 0; audio_tyres(0, NULL, 0); audio_tyres(1, NULL, 0);
        contact_scrape_level=contact_scrape_gain=0;
        g_road_surface_valid=0; g_nitrous_active=0;
    }
    if (!mode && replay_active) {
        sfg_replay(effects, 0);g_sfx_game=effects;
        g_engine = engine; g_hyb = hybrid; g_aux = aux; road_audio = road;
        memcpy(opp_voice,opponents,sizeof opponents);memcpy(trf_voice,traffic,sizeof traffic);
        rules_keep(rules, 1);
        opp_fresh=opponent_fresh;trf_fresh=traffic_fresh;g_rng=random;
        g_hit = saved[0]; g_skid = saved[1]; g_scrape = saved[2];
        g_road_vol = saved[3]; g_road_mps = saved[4]; g_sfx_gear = (int)saved[5];
        contact_scrape_level=saved[6];contact_scrape_gain=saved[7];
        for (int i = 0; i < 12; i++) g_tyre[i/6][i/3%2][i%3] = saved_tyre[i/6][i/3%2][i%3];
        g_road_surface_valid=saved_surface_valid; g_road_surface[0]=saved_surface[0]; g_road_surface[1]=saved_surface[1];
        g_turbo_present=saved_turbo; g_nitrous_active=saved_nos; g_nitrous_variant=saved_variant;
        replay_active = 0;
    }
    SDL_UnlockAudioDevice(device);
}

/* Render the complete game bus before menu, music and speech are added. */
static void audio_game_mix(int n) {
    const MixLevels *levels = &game_mix->levels;
    float hit = road_audio.hit, lp = road_audio.lp, hit_lp = road_audio.hit_lp;
    float scrape = road_audio.scrape, scrape_lp = road_audio.scrape_lp;
    float hp = road_audio.hp; double sq = road_audio.sq;
    EngineSynthState *e = &g_engine;
    float target = e->target_rpm, load = e->load, master = e->master_volume;
    float road = g_road_vol, skid = g_skid, wall=g_scrape;
    /* M8: groups the retail banks cover leave the synthesized path; the rest keep it */
    SfxGame *sg = g_sfx_game; SfgInput sfx_in; memset(&sfx_in, 0, sizeof sfx_in);
    int recorded_turbo=g_turbo_present && sfg_turbo_available(sg,g_sfx_turbo_bank);
    if (sg) {
        unsigned gr = sfg_groups(sg);
        sfx_in.hit = g_hit; sfx_in.skid = skid; sfx_in.skid2 = g_skid2; sfx_in.road = road; sfx_in.gear = g_sfx_gear; sfx_in.master = g_sfx_master;
        for (int i = 0; i < 4; i++) sfx_in.tyre[i / 2][i % 2] = (TyreControls){g_tyre[i / 2][i % 2][0], g_tyre[i / 2][i % 2][1], g_tyre[i / 2][i % 2][2]};
        for (int i = 0; i < 2; i++) { sfx_in.tyre_mps[i] = g_tyre_mps[i]; sfx_in.tyre_bank[i] = g_tyre_bank[i]; }
        for (int i = 0; i < 2; i++) { sfx_in.tyre_ground[0][i] = g_road_surface_valid ? g_road_surface[i] : -1; sfx_in.tyre_ground[1][i] = g_tyre_ground[1][i]; }
        sfx_in.tyre_sides = g_tyre_sides;
        for (int i = 0; i < 3; i++) sfx_in.tyre_level[i] = levels->tyre[i];
        sfx_in.shift_bank = g_sfx_shift_bank;
        sfx_in.turbo_present=g_turbo_present; sfx_in.turbo_bank=g_sfx_turbo_bank;
        sfx_in.turbo_rpm=e->current_rpm; sfx_in.turbo_load=e->load;
        sfx_in.turbo_pressure=e->current_load * e->current_rpm / ENG_REDLINE_RPM;
        sfx_in.turbo_gain=master;
        sfx_in.speed = g_road_mps;
        sfx_in.road_surface_valid=g_road_surface_valid; sfx_in.road_surface[0]=g_road_surface[0]; sfx_in.road_surface[1]=g_road_surface[1];
        sfx_in.nitrous_active=g_nitrous_active; sfx_in.nitrous_variant=g_nitrous_variant;
        for (int k = 0; k < opp_voices && k < SFG_RIVALS && opp_fresh > 0; k++) {
            sfx_in.rival_nos[k].active = opp_voice[k].burning; sfx_in.rival_nos[k].variant = opp_voice[k].strong;
            sfx_in.rival_nos[k].gain = opp_voice[k].near_;
        }
        sfx_in.skid_gain = levels->skid * g_tire_gain; sfx_in.road_gain = levels->road * g_tire_gain;
        sfx_in.scrape=replay_active?sfg_scrape_level(sg,fmaxf(0,g_scrape)*200):contact_scrape_level;
        sfx_in.scrape_gain=replay_active?(g_scrape>0?1:0):contact_scrape_gain;
        if (gr & SFG_HAS_IMPACT) { g_hit = 0.0f; } else sfx_in.hit = 0.0f;
        if (gr & SFG_HAS_SKID) skid = 0.0f;
        if (gr & SFG_HAS_ROAD) road = 0.0f;
        if (gr & SFG_HAS_SCRAPE) wall=0;
    }
    if (!sg || !(sfg_groups(sg) & SFG_HAS_SKID)) skid += g_skid2;
    road *= g_sfx_master * g_tire_gain; skid *= g_sfx_master * g_tire_gain;   /* the synthesized stand-ins */
    if (g_hit > hit) { hit = g_hit; } g_hit = 0.0f;   /* latch a new collision */
    if (echo_place != echo_running) { echo_running = echo_place; echo_send = 0; memset(&echo_memory, 0, sizeof echo_memory); }
    const EchoGraph *echo = echo_running >= 0 && echo_graph[echo_running].nodes ? &echo_graph[echo_running] : NULL;
    float send_to = echo_level * levels->engine * (100 / 127.0f) / 0.707f, send_step = (send_to - echo_send) / (float)n;   /* before the pan; percent to 127 steps */
    for (int i = 0; i < n; i++) {
        /* engine inertia: revs chase the target (~110ms), load a bit faster */
        e->current_rpm  += (target - e->current_rpm)  * 0.0002f;
        e->current_load += (load   - e->current_load) * 0.0005f;
        float eng = 0.0f, aux = 0.0f;
        if (e->hybrid) {
            EngHybrid *h = &g_hyb;
            if (h->tick <= 0) { eng_hybrid_update(e, h); h->tick = 735; }
            h->tick--;
            for (int k = 0; k < 3; k++) h->gain[k] += (h->want[k] - h->gain[k]) * 0.005f;   /* no steps */
            float rpm = h->rec.rpm_min + (eng_sound_rpm(h) - 1000.0f) / 9000.0f *
                        (h->rec.rpm_max - h->rec.rpm_min);
            float acc = gin_voice(&e->gin, 1, rpm);
            h->lp += (acc - h->lp) * h->lp_a;
            eng = bank_voice(e, e->gin.voice[1].revs, h->revs.load, 1.0f) * h->gain[0] + h->lp * h->gain[1];
            if (h->rec.has_decel) eng += gin_voice(&e->gin, 0, rpm) * h->gain[2];
            h->redline_gain += (h->redline * (float)h->rec.aems_vol / 32767.0f - h->redline_gain) * 0.005f;
            if (h->redline_gain > 1e-4f) eng += loop_voice(&e->redline_band, 1.0f) * h->redline_gain;
            eng *= 0.707f * master;   /* centred pan */
        } else if (e->gin.has_gin_data) {
            /* native Gnsu20 path without a record: accel/decel sweeps crossfade by load */
            for (int a = 0; a < 2; a++)
                eng += gin_voice(&e->gin, a, e->current_rpm) *
                       (a ? e->current_load * 0.554f        /* .783 * .707 */
                          : (1.0f - e->current_load) * 0.303f) * master;   /* .428 * .707 */
        } else if (e->sample_mode) {
            eng = bank_voice(e, e->current_rpm, e->current_load, master);
            eng *= 0.33f;
        } else {
            float w[3]; eng_band_weights(e->current_rpm, w);
            float fund = ENG_FIRE_HZ(e->current_rpm);
            for (int b = 0; b < 3; b++) {
                AudioBand *bd = &e->bands[b];
                /* pitch = base_freq * (rpm / center) == the shared fundamental */
                bd->phase += fund / 44100.0f; if (bd->phase >= 1.0f) bd->phase -= 1.0f;
                bd->volume = w[b] * (0.30f + 0.70f*e->current_load) * master;
                if (bd->volume < 1e-4f) continue;
                float s = 0.0f;
                for (int h = 0; h < 4; h++)
                    s += ENG_HARM[b][h].amp *
                         sinf(6.2831853f * ENG_HARM[b][h].mult * bd->phase);
                eng += s * bd->volume;
            }
            eng *= 0.20f;
        }

        if (engine_fade < 1.0f) {
            eng = engine_tail * (1.0f - engine_fade) + eng * engine_fade;
            engine_fade = fminf(1.0f, engine_fade + 1.0f / 882.0f);
        }
        engine_last = eng;

        /* --- auxiliary acoustics, layered over any engine mode --- */
        {
            AuxAudio *x = &g_aux;
            float rf = e->current_rpm / ENG_REDLINE_RPM;
            float anz = frand();
            if (!recorded_turbo) {
                /* turbo whine: pitch and volume follow load * rpm */
                float tv = e->current_load * rf; if (tv > 1.0f) tv = 1.0f;
                x->turbo_phase += (1200.0f * (1.0f + 1.5f*rf)) / 44100.0f;
                if (x->turbo_phase >= 1.0f) x->turbo_phase -= 1.0f;
                aux += (sinf(6.2831853f*x->turbo_phase)*0.8f + anz*0.2f)
                     * tv * 0.045f * master * (g_turbo_present != 0);
                /* blow-off valve: boost vented on a sharp lift-off (load falls
                   from >0.7 to <0.15 within the ~150ms hiload memory) */
                x->hiload -= 4.5f / 44100.0f;
                if (e->current_load > x->hiload) x->hiload = e->current_load;
                if (x->hiload > 0.7f && e->current_load < 0.15f && rf > 0.3f &&
                    x->bov_env < 0.01f) { x->bov_env = 0.9f; x->hiload = 0.0f; }
                if (x->bov_env > 0.002f) {
                    x->bov_hp += (anz - x->bov_hp) * 0.45f;   /* hissy top end */
                    aux += (anz - x->bov_hp) * x->bov_env * 0.5f * master * (g_turbo_present != 0);
                    x->bov_env *= 0.99975f;                   /* ~250ms tail */
                }
            }
            /* overrun pops: high rpm + closed throttle, irregular intervals */
            if (e->current_rpm > 4000.0f && e->current_load < 0.05f) {
                x->pop_timer -= 1.0f / 44100.0f;
                if (x->pop_timer <= 0.0f) {
                    g_rng = g_rng*1664525u + 1013904223u;
                    x->pop_timer = 0.10f + (float)(g_rng >> 20 & 1023) / 1023.0f * 0.20f;
                    x->pop_env = 0.5f + (float)(g_rng >> 8 & 255) / 255.0f * 0.5f;
                }
            } else x->pop_timer = 0.12f;
            if (x->pop_env > 0.003f) {
                x->pop_lp += (anz - x->pop_lp) * 0.10f;   /* deep bang */
                aux += x->pop_lp * x->pop_env * 2.2f * master;
                x->pop_env *= 0.9992f;                    /* ~35ms transient */
            }
        }
        /* road/wind: low-passed white noise scaled by speed */
        float nz = frand();
        lp += (nz - lp) * 0.25f;
        float env = lp * road;
        /* tyre screech: high-passed noise + a squeal square wave while drifting */
        hp += (nz - hp) * 0.5f;
        sq += 920.0/44100.0; if (sq >= 1.0) sq -= 1.0;
        float scr = ((nz - hp)*0.7f + (sq < 0.5 ? 0.15f : -0.15f)) * skid;
        /* collision: short noise burst that decays */
        hit_lp+=(frand()-hit_lp)*.08f;
        float thud = hit_lp * hit; hit *= 0.9985f;
        scrape+=(wall-scrape)*.0005f;scrape_lp+=(nz-scrape_lp)*.03f;
        /* only the engine sits on the full-scale level; aux and effects keep their scale */
        float sample = eng*32767.0f + (aux*0.66f + env + scr + (thud*.8f + scrape_lp*scrape)*g_sfx_master)*11000.0f;
        float left = 0, right = 0;
        if (echo) { echo_send += send_step; echo_step(echo, &echo_memory, eng * echo_send * 32767.0f, &left, &right); }
        if (output_channels == 2) { g_mix[2*i] = sample + left; g_mix[2*i+1] = sample + right; }
        else g_mix[i] = sample + (left + right) * .5f;
    }
    road_audio = (RoadAudio){hit, lp, hit_lp, scrape, scrape_lp, hp, sq};
    mix_rival_effects(sg, n);
    opponents_render(g_mix, n, master);
    traffic_render(g_mix, n, master);
    /* Traffic, hydraulics and rain already include master and effects volume. Retain
     * the immediate global mute used when leaving gameplay. */
    if (sg && game_mix->traffic_reference>0)
        sfg_traffic_render(sg,g_mix,n,output_channels,g_sfx_master>0 ? game_mix->traffic_reference : 0);
    if (sg && game_mix->hydraulic_reference>0)
        sfg_hydraulic_render(sg,g_mix,n,output_channels,g_sfx_master>0 ? game_mix->hydraulic_reference : 0);
    if (sg && game_mix->rain_reference>0)
        sfg_rain_render(sg,g_mix,n,output_channels,g_sfx_master>0 ? game_mix->rain_reference : 0);
    if (sg && game_mix->wind_reference>0)
        sfg_wind_render(sg,&game_mix->wind,boosted_environment(),g_mix,n,output_channels,g_sfx_master*game_mix->wind_reference);
    memset(g_bus, 0, (size_t)n * output_channels * sizeof *g_bus);
    if (sg) { sfg_render(sg, &sfx_in, g_bus, n); mix_bus(n); }
}

static void audio_game_mix_slow(int n) {
    if (n <= 0) return;
    int channels = output_channels;
    int advances = ((replay_rate.valid ? replay_rate.phase : 0) + n - 1) / 4;
    int count = advances + (replay_rate.valid ? 0 : 2);
    if (count) {
        audio_game_mix(count);
        memcpy(replay_samples, g_mix, (size_t)(count * channels) * sizeof *replay_samples);
    }
    const float *next = replay_samples;
    if (!replay_rate.valid) {
        for (int c = 0; c < channels; c++) replay_rate.from[c] = *next++;
        for (int c = 0; c < channels; c++) replay_rate.to[c] = *next++;
        replay_rate.phase = 0; replay_rate.valid = 1;
    }
    for (int i = 0; i < n; i++) {
        if (replay_rate.phase == 4) {
            for (int c = 0; c < channels; c++) { replay_rate.from[c] = replay_rate.to[c]; replay_rate.to[c] = *next++; }
            replay_rate.phase = 0;
        }
        float t = replay_rate.phase * .25f;
        for (int c = 0; c < channels; c++)
            g_mix[i * channels + c] = replay_rate.from[c] + (replay_rate.to[c] - replay_rate.from[c]) * t;
        replay_rate.phase++;
    }
}

static void audio_cb(void *ud, Uint8 *stream, int len) {
    (void)ud;
    int16_t *out = (int16_t *)stream;
    int n = len / (2 * output_channels);
    if (n > MIX_CAP) {
        int bytes = MIX_CAP * 2 * output_channels;
        audio_cb(ud, stream, bytes);
        audio_cb(ud, stream + bytes, len - bytes);
        return;
    }
    g_audio_produced += n;
    if (g_audio_sink.fill) {         /* a movie owns the output: nothing else plays over it */
        g_audio_sink.fill(g_audio_sink.user, out, n);
        if (g_audio_sink_probe) {   /* test-only: what did that fill actually put out? */
            int k; long peak = 0; double e = 0;
            for (k = 0; k < n * output_channels; k++) {
                long v = out[k], a = v < 0 ? -v : v;
                e += (double)v * (double)v;
                if (a > peak) peak = a;
            }
            g_audio_sink_frames += n;
            g_audio_sink_energy += e;
            if (peak > g_audio_sink_peak) g_audio_sink_peak = peak;
        }
        speech_pending = 0;
        speech_clip_pending = NULL;
        return;
    }
    for (int cue = 0; cue < SPEECH_CUE_COUNT; ++cue) {
        if (speech_pending & (1u << cue))
            speech_play(g_speech[cue], g_speech_volume);
    }
    speech_pending = 0;
    if (speech_clip_pending) {
        speech_stop(speech_clip_active);
        speech_clip_active = speech_clip_pending;
        speech_clip_pending = NULL;
        speech_play(speech_clip_active, g_speech_volume);
    }
    if (g_audio_menu_only) {
        memset(g_mix, 0, (size_t)n * output_channels * sizeof *g_mix);
        /* A pause silences rain but its pitch cycles keep running. */
        sfg_rain_render(g_sfx_game,g_mix,n,output_channels,0);
        memset(g_bus, 0, (size_t)n * output_channels * sizeof *g_bus);
        mix_music(n, 1, 1);
        if (g_sfx_fe) { sfx_fe_render(g_sfx_fe, g_bus, n); mix_bus(n); }
        mix_speech(n, 0);
        mix_out(out, n, MIX_TRIM_MENU);
        return;
    }
    int slow = SDL_AtomicGet(&replay_slow_requested);
    if (slow != replay_rate.slow) { replay_rate_reset(); replay_rate.slow = slow; }
    if (slow) audio_game_mix_slow(n); else audio_game_mix(n);
    mix_music(n, 0, game_mix->levels.music);
    if (g_sfx_fe) { sfx_fe_render(g_sfx_fe, g_bus, n); mix_bus(n); }   /* AQ: drains the menu-event ring */
    mix_speech(n, 0);
    mix_speech(n, 1);
    mix_out(out, n, MIX_TRIM_GAME);
}

/* asserts the crossfade math: pure bands at the centers, 50/50 at the
 * midpoints, and the weights always partition to 1. */
void audio_selftest(void) {
    g_hit=0;
    audio_wall_contact(20,4,1);
    assert(g_hit>.3f && g_scrape>0 && g_scrape<=.06f);
    g_hit=0;audio_wall_contact(20,4,1.0f/60);
    assert(g_hit==0); /* one sustained contact cannot restart a crash each tick */
    for(int i=0;i<60;i++)audio_wall_contact(.15f,2,1.0f/60);
    assert(g_hit==0 && g_scrape>0 && g_scrape<.02f);
    audio_wall_contact(.15f,0,1.0f/60);assert(g_scrape==0);
    audio_wall_contact(0,20,1.0f/60);assert(g_scrape==0);
    audio_wall_contact(20,4,1);assert(g_hit==0); /* still touching */
    audio_wall_contact(0,0,.12f);
    audio_wall_contact(20,4,1);assert(g_hit>.3f);
    audio_wall_contact(0,0,1);g_hit=0;
    float w[3];
    eng_band_weights(1000.0f, w); assert(w[0]==1.0f && w[1]==0.0f && w[2]==0.0f);
    eng_band_weights(1500.0f, w); assert(w[0]==1.0f);
    eng_band_weights(2750.0f, w); assert(fabsf(w[0]-0.5f)<1e-4f && fabsf(w[1]-0.5f)<1e-4f);
    eng_band_weights(4000.0f, w); assert(w[1]==1.0f);
    eng_band_weights(5500.0f, w); assert(fabsf(w[1]-0.5f)<1e-4f && fabsf(w[2]-0.5f)<1e-4f);
    eng_band_weights(8000.0f, w); assert(w[2]==1.0f && w[0]==0.0f);
    for (float r = 800.0f; r <= 8200.0f; r += 37.0f) {
        eng_band_weights(r, w);
        assert(fabsf(w[0]+w[1]+w[2]-1.0f) < 1e-4f);
    }
    /* gearbox: a 20s 0->top ramp must climb 1..6 with rpm in [idle, redline]
     * and no flapping; the way back down must land in 1st. */
    int gear = 1, maxg = 1; float st = 0.0f;
    for (int i = 0; i <= 1200; i++) {
        eng_gearbox_step(i/1200.0f, 1.0f, 1.0f/60.0f, &gear, &st);
        assert(gear >= 1 && gear <= ENG_GEARS);
        assert(g_engine.target_rpm >= ENG_IDLE_RPM - 1.0f &&
               g_engine.target_rpm <= ENG_REDLINE_RPM + 1.0f);
        if (gear > maxg) maxg = gear;
    }
    assert(maxg == ENG_GEARS);
    for (int i = 1200; i >= 0; i--)
        eng_gearbox_step(i/1200.0f, 0.0f, 1.0f/60.0f, &gear, &st);
    assert(gear == 1);
    gear = 0; st = 0.0f;
    for (int i = 0; i < 120; i++)
        eng_gearbox_step(.3f, 1.0f, 1.0f/60.0f, &gear, &st);
    assert(gear >= 1 && g_engine.target_rpm > ENG_IDLE_RPM * 1.5f);
    gear = -1; st = ENG_SHIFT_S;
    eng_gearbox_step(0, 0, 1.0f/60.0f, &gear, &st);
    assert(gear == 1);
    gear = ENG_GEARS + 1; st = 0.0f;
    eng_gearbox_step(1, 1, 1.0f/60.0f, &gear, &st);
    assert(gear == ENG_GEARS);
    g_engine.target_rpm = ENG_IDLE_RPM; g_engine.load = 0.0f;   /* reset */
}

/* The device spec as it reads on the log line. SDL_GetAudioFormatName() is SDL3-only, so the
 * name is built from the format macros, which every SDL2 understands. */
static void audio_spec_text(const SDL_AudioSpec *s, char *out, size_t cap) {
    snprintf(out, cap, "%d Hz %d-ch %d-bit%s", s->freq, s->channels,
             (int)SDL_AUDIO_BITSIZE(s->format),
             SDL_AUDIO_ISFLOAT(s->format) ? " float"
             : SDL_AUDIO_ISUNSIGNED(s->format) ? " u" : " s");
}

/* What a sink has to write into the callback buffer. audio_init() fixes the rate and sample
 * format, negotiates mono or stereo, and publishes the obtained callback spec instead of it being
 * guessed at the sink's end. SDL2 has no call that reads a format back out of a live device id:
 * SDL_GetAudioDeviceSpec() takes a list *index* and reports what a device would prefer before
 * anything is opened, not what an open device's callback is handed. */
static SDL_AudioSpec g_audio_callback_spec;
const char *audio_sink_format_text(void) {
    static char text[64];
    if (!g_audio_callback_spec.freq) return "format unknown";
    audio_spec_text(&g_audio_callback_spec, text, sizeof text);
    return text;
}

SDL_AudioDeviceID audio_init(void) {
    SDL_AudioSpec want, got; SDL_memset(&want, 0, sizeof want); SDL_memset(&got, 0, sizeof got);
    want.freq = 44100; want.format = AUDIO_S16SYS; want.channels = 2;
    want.samples = 1024; want.callback = audio_cb;
    /* Accept a native mono callback so panning cannot change mono-device loudness. SDL
     * converts rate and sample format as needed, while the callback sees got.channels. */
    SDL_AudioDeviceID adev = SDL_OpenAudioDevice(NULL, 0, &want, &got, SDL_AUDIO_ALLOW_CHANNELS_CHANGE);
    if (adev && got.channels != 1 && got.channels != 2) {
        SDL_CloseAudioDevice(adev);
        SDL_memset(&got, 0, sizeof got);
        adev = SDL_OpenAudioDevice(NULL, 0, &want, &got, 0);
    }
    if (!adev) {
        want.channels = 1;
        SDL_memset(&got, 0, sizeof got);
        adev = SDL_OpenAudioDevice(NULL, 0, &want, &got, 0);
    }
    if (adev) {
        output_channels = got.channels;
        g_audio_callback_spec = got;
        SDL_PauseAudioDevice(adev, 0);
    }
    char want_txt[64], got_txt[64];
    audio_spec_text(&want, want_txt, sizeof want_txt);
    audio_spec_text(&got, got_txt, sizeof got_txt);
    printf("audio: driver=%s wanted %s, callback runs at %s\n",
           SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "none",
           want_txt, got_txt);
    return adev;
}

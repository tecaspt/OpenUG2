/* audio.h — OpenUG2 Audio module: a procedural engine/road/skid/thud synth
 * (no audio assets). The main thread writes the g_* controls, the SDL audio
 * thread reads them — benign float races. */
#ifndef OPENUG2_AUDIO_H
#define OPENUG2_AUDIO_H

#include "engine_sweep.h"
#include "engine_revs.h"
#include "speech.h"
#include "opponent_sound.h"
#include "traffic_sound.h"
#include "mix_levels.h"
#include "scene_draw.h"
#include "thunder_clock.h"
#include "city_ambience_control.h"
#include <SDL.h>
#include <stdint.h>

/* --- engine synth: 3 RPM bands (idle/powerband/scream) crossfaded by RPM,
 * timbre + volume shaped by load. All bands pitch-track the same engine
 * fundamental (base_freq * rpm/center); what crossfades is the harmonic mix. */
#define ENG_IDLE_RPM      1000.0f
#define ENG_REDLINE_RPM   8000.0f
#define ENG_UPSHIFT_RPM   7000.0f
#define ENG_DOWNSHIFT_RPM 3200.0f
#define ENG_SHIFT_S       0.15f     /* clutch/shift-cut window, seconds */
#define ENG_GEARS         6

typedef struct {
    float base_freq;      /* fundamental at this band's center RPM */
    float phase;          /* phase accumulator (audio thread) */
    float volume;         /* rpm-weight * load mix (audio thread) */
} AudioBand;

/* Ginsu-style sample band: a decoded PCM loop from the game's own .abk
 * engine bank, pitch-shifted by a fractional read cursor. */
typedef struct {
    int16_t *samples;       /* decoded 16-bit mono PCM loop */
    uint32_t sample_count;
    float playback_index;   /* fractional read cursor (audio thread) */
    float base_freq;        /* estimated fundamental of the recording, Hz */
    float srate;            /* recording sample rate, Hz */
    float volume;           /* rpm-weight * accel/decel mix (audio thread) */
} AudioSampleBand;

/* The decoded Gnsu20 recordings (SOUND/ENGINE/GIN_*.gin) and where each one plays: 0 closed throttle, 1 open. */
typedef struct {
    GinsuSweep accel_sweep, decel_sweep;
    EngineSweepVoice voice[2];
    int   decel_is_alias;   /* decel_sweep shares accel's buffers (no _DCL file) */
    int   has_gin_data;
} Ginsu20State;

typedef struct {
    float current_rpm;              /* audio thread: smoothed toward target */
    volatile float target_rpm;      /* main thread writes */
    volatile float load;            /* main thread writes: 0 coast .. 1 full throttle */
    float current_load;             /* audio thread: smoothed load */
    AudioBand bands[3];             /* low / mid / high (procedural fallback) */
    AudioSampleBand accel_bands[3]; /* .abk Ginsu loops under load */
    AudioSampleBand decel_bands[3]; /* .abk Ginsu loops on coast */
    AudioSampleBand idle_band;      /* stationary loop, blended out by ~2200rpm */
    AudioSampleBand redline_band;   /* the bank's last loop: the engine on its limiter */
    struct EngineRules *rules;      /* the bank's own mixing rules (engine_program.h); NULL = the plain crossfade */
    Ginsu20State gin;               /* native Gnsu20 sweeps (preferred) */
    int sample_mode;                /* 1 = .abk loops loaded, 0 = synth fallback */
    volatile float master_volume;   /* main thread writes */
    volatile float rpm_idle, rpm_redline;   /* main thread writes: maps rpm to the sound rpm 1000..10000 */
    int hybrid;                     /* 1 = retail layers: accel .gin + decel .gin + .abk bank */
    volatile int shifting;          /* main thread writes: no limiter sound during a gear change */
} EngineSynthState;

extern EngineSynthState g_engine;
extern volatile float g_road_vol;   /* road noise 0..0.35 (road_noise_level), before every volume option */
extern volatile float g_road_mps;   /* road speed, for the pitch of the road noise */
extern volatile int g_road_surface_valid, g_road_surface[2];
extern volatile int g_turbo_present, g_nitrous_active, g_nitrous_variant;
extern volatile int g_sfx_turbo_bank;
extern volatile float g_tire_gain;  /* the Tire volume option: skids and road noise */
extern volatile float g_hit;        /* collision thud amplitude (main sets, cb decays) */
/* What the tyres of the two local cars do: car, side, {spin, limit, side}, 0..1. */
extern volatile float g_tyre[2][2][3], g_tyre_mps[2];
extern volatile int g_tyre_ground[2][2];         /* surface id under each side, below 0 = not known */
extern volatile int g_tyre_bank[2], g_tyre_sides;   /* tys_select(); 2 alone, 1 in split screen */
void audio_tyres(int car, const TyreNoise *noise, float mps);   /* NULL = silent */
int audio_car_sound_class(const char *carname);                 /* 0 small, 1 sports, 2 off-roader and V8 */
extern volatile float g_skid2;      /* second local car tyre slide */
extern volatile float g_skid;       /* tyre-screech volume while drifting */
struct SfxGame;
extern struct SfxGame *volatile g_sfx_game;   /* M8 retail effects (sfx_game.h); set after audio_init */
extern volatile int g_sfx_shift_bank;
extern volatile int g_audio_spatial_enabled;
extern volatile int g_sfx_gear;                /* current gear for shift sounds */
extern volatile int g_sfx_gearbox;             /* transmission level 0..3, for how the engine note changes gear */
extern volatile float g_sfx_master;            /* FE master volume for effects */
struct SfxFe;
extern struct SfxFe *volatile g_sfx_fe;        /* task AQ menu sounds (sfx_fe.h); the callback drains its ring */
/* Career clips are installed under the device lock and owned by the game. */
extern Speech *g_speech[SPEECH_CUE_COUNT];
extern volatile float g_speech_volume;
/* A mask of 1u << SpeechCue lets a scene start layered cues on the same callback. */
/* The shared stream callback returns 1 for city audio with its own gain,
 * or 0 for normal music routing. Install under the device lock. */
typedef int (*AudioStreamRender)(void *user, int16_t *out, int frames, float gain);
extern AudioStreamRender volatile g_music_render;
extern AudioStreamRender volatile g_music_render_stereo;
extern void *volatile g_music_user;
extern volatile float g_music_gain_menu, g_music_gain_game;
void audio_speech_request(SDL_AudioDeviceID device, unsigned cues);
/* Main thread. The world speech lane excludes intro and ending effects. */
int audio_speech_playing(SDL_AudioDeviceID device);
struct CityAmbienceMix;
const struct CityAmbienceMix *audio_city_mix(void);
/* The caller keeps a requested clip alive until the device is closed. */
void audio_speech_clip(SDL_AudioDeviceID device, Speech *clip);
/* Takes ownership of clip; NULL stops and frees the previous owned clip. */
void audio_speech_owned(SDL_AudioDeviceID device, Speech *clip);
void audio_speech_stop(SDL_AudioDeviceID device, unsigned cues);
extern volatile float g_scrape;     /* quiet, continuous world-wall friction */
/* Game-thread collision input, independent of when the device consumes its latch. */
void audio_impact(float strength);
float audio_tick_impact(void);
/* Enter, clear on discontinuity, and leave the replay's private sound state. */
void audio_replay(SDL_AudioDeviceID device, int mode);
/* Publish replay Slow state without locking the audio device. */
void audio_replay_slow(int slow);
void audio_wall_contact(float inward_mps,float tangent_mps,float dt);
/* Wall response approximation: exchanged momentum is mass * velocity change.
 * forward_normal_dot is the dot product of the car forward axis and wall normal. */
void audio_wall_contact_event(SDL_AudioDeviceID device, float inward_mps, float tangent_mps,
                              float dt, float mass_tonnes, float forward_normal_dot);
/* Class and momentum come from a collision contact; device serializes the callback. */
int audio_collision(SDL_AudioDeviceID device, int contact_class, float momentum_tonne_mps);
/* A batch contains every observed local-player contact for one simulation tick.
   Keys must include actor/placement generation; material -1 means unresolved.
   Momentum is zero for a near contact without an actual inward response. */
typedef struct {
    uint64_t key;
    int contact_class, material;
    float momentum, tangent_mps, fallback_hit;
} AudioContact;
void audio_contacts(SDL_AudioDeviceID device, const AudioContact *contacts, int count, float dt);
void audio_contacts_reset(SDL_AudioDeviceID device);
/* Trigger the existing exhaust pop from a driving event. */
void audio_backfire(SDL_AudioDeviceID device, float intensity);

/* RPM crossfade weights for the 3 bands (pure function, used by the synth
 * and the selftest). */
void eng_band_weights(float rpm, float w[3]);

/* 6-speed virtual gearbox: per-frame step. speed_frac = |speed|/top (0..1),
 * dt in seconds. Advances *gear / *shift_t and writes g_engine.target_rpm +
 * .load; during a shift the load is cut and revs sag toward idle. */
void eng_gearbox_step(float speed_frac, float throttle, float dt,
                      int *gear, float *shift_t);

/* Pick an engine bank (0..40) for a car folder name. Deterministic name
 * hash — every car gets a stable, distinct voice. NOT the game's authentic
 * assignment: no car->bank table exists in the data; the real per-car
 * recordings are the named Gnsu20 files (SOUND/ENGINE/GIN_*.gin). */
int audio_bank_for_car(const char *carname);

/* Load the game's engine sound bank (SOUND/ENGINE/CAR_%02d_ENG_MB_SPU.abk)
 * into g_engine's idle/accel/decel bands, freeing any previous bank. Call
 * BEFORE audio_init (no locking). Returns loops decoded (7), 0 = synth. */
int audio_load_engine_bank(const char *dataroot, int carbank);

/* Load the car's native Gnsu20 sweeps: scans SOUND/ENGINE for GIN_*.gin
 * whose filename contains the car folder name (accel) and its _DCL/Decel
 * variant (decel; falls back to the accel sweep if absent). Call BEFORE
 * audio_init. Returns sweeps loaded (1-2), 0 = none (use the .abk bank). */
int audio_load_ginsu_sweeps(const char *dataroot, const char *carname);

/* One retail engine record with its decel record (tables at 0x7f0de0 and 0x7f1aa8). Mix pairs
 * are {bank, recording}; volumes are on the retail 0..32767 scale. */
typedef struct {
    int bank;                       /* CAR_nn bank */
    char gin[48], dgin[48];
    int has_decel, pedal;           /* pedal: row for pulling away, -1 unknown */
    float rpm_max, rpm_min;         /* sound rpm 10000 and 1000 map here */
    int aems_vol, gin_vol, cutoff;  /* cutoff: off-throttle filter, records without decel only */
    float span, hi[2], lo[2], steady[2];
    int dec_aems, dec_gin, fade_lo, fade_hi;
    float fade_top, fade_bottom, dec_span, dec_hi[2], dec_lo[2];
} EngineRecord;

/* Record numbers per car and engine level 0..3; -1 for a car without one. */
int audio_engine_record_index(const char *carname, int level);
/* Reads record `index` from <dataroot>/speed2.exe. Returns 0 when it cannot. */
int audio_engine_record(const char *dataroot, int index, EngineRecord *out);

/* Opponent engines. select: one voice per car name, up to OPS_VOICES; cheap while the names stay
 * the same, otherwise loads up to three banks and swaps them in under the device lock. Returns the
 * voices. set: targets for one voice; revs and load 0..1, pitch 1 = none, cutoff in Hz. Voices
 * fall silent when set is no longer called. */
const OpsMix *audio_opponent_mix(const char *dataroot);
const OpsMix *audio_opponent_nitrous_mix(void);
const OpsMix *audio_opponent_turbo_mix(void);
const OpsMix *audio_opponent_tyre_mix(void);
struct RivalMotion;
struct RivalTyrePose;
/* Called under the device lock once per game sound frame. A missing motion clears that slot. */
void audio_opponent_turbos(const struct RivalMotion *motion, const float *distance_gain, int count, float dt);
void audio_opponent_tyre(int k, const struct RivalTyrePose *pose, int drift, float distance_gain, float dt);
/* Static mix maps in the order at 0x7ede4c. Load before playback.
 * Missing race profiles fall back to the normal map. */
typedef enum {
    AUDIO_MIX_ROAD, AUDIO_MIX_DRIFT, AUDIO_MIX_DRAG, AUDIO_MIX_URL, AUDIO_MIX_COUNT
} AudioMixProfile;
void audio_mix_levels_load(const char *dataroot);
void audio_mix_select(SDL_AudioDeviceID device, AudioMixProfile profile);
/* Echo on the player's engine (echo.h). track: the loaded TRACKS/<stem>.BUN; call when the track changes.
 * audio_echo: one simulation tick with the player's car at x,y,z. */
void audio_echo_track(SDL_AudioDeviceID adev, const char *dataroot, const char *stem, const unsigned char *track, long size);
void audio_echo(float x, float y, float z, float dt);
/* Pass NULL for a paused or absent listener. Reset only for a new drive. */
void audio_wind_frame(SDL_AudioDeviceID device, const float position[3], float mps, int view, int reset);
/* Uses the listener, speed and echo zone published by audio_wind_frame. */
void audio_rain_frame(SDL_AudioDeviceID device,float intensity,float dt,float master,float effects,float engine);
struct TrafficSoundFrame;
void audio_traffic_effects_frame(SDL_AudioDeviceID device,const struct TrafficSoundFrame *frame,float dt,int reset);
typedef struct { int status[4]; unsigned force; } HydraulicSoundStep;
/* One entry per advancing physics tick. No listener parks the live voices. */
void audio_hydraulic_frame(SDL_AudioDeviceID device,const struct TrafficSoundFrame *frame,
                           const HydraulicSoundStep *steps,int count,int reset);
int audio_opponents_select(SDL_AudioDeviceID adev, const char *dataroot, const char *const *cars, int n);
/* Call before audio_opponent_set. near: the distance gain alone, 0..1. */
void audio_opponent_nitrous(int k, int active, int strong, float near_);
void audio_opponent_set(int voice, float revs, float load, float gain, float pitch, float cutoff);
void audio_opponent_pan(int voice, float bearing);
/* Traffic engines (traffic_sound.h). open reads the bank once and returns its curves; loaded = 0 without it.
 * set: serial names one engine's life and picks its recording, rate 1 = as recorded; volume follows the
 * road speed and gain the distance. Voices fall silent when set is no longer called. */
const TrsBank *audio_traffic_open(SDL_AudioDeviceID adev, const char *dataroot);
const OpsMix *audio_traffic_mix(const char *dataroot);
void audio_traffic_set(int voice, unsigned serial, float rate, float volume, float gain);
void audio_traffic_pan(int voice, float bearing);
int audio_engine_record_builtin(const char *dataroot, int index, EngineRecord *out);   /* without the exe table */
/* One 60 Hz update of the retail layer mix (0x4701a0 / 0x470540). throttle 0..1, delta = |mean rpm
 * change per update| in sound rpm, rpm = mapped record rpm, state = slewed mix (starts at 0).
 * out = {bank, accel recording, decel recording} gains before master and pan. */
void audio_engine_mix(const EngineRecord *r, float throttle, float delta, float rpm,
                      float state[2], float out[3]);
/* Load the sound of a car at an installed engine level, replacing the current one (safe while the
 * device runs). No-op when unchanged. Returns 2 = retail layers, 1 = one of the older fallbacks
 * (missing files or unknown car), 0 = synth. */
int audio_engine_select(SDL_AudioDeviceID adev, const char *dataroot, const char *carname, int level);

/* Open + start the synth device. Returns 0 if unavailable (engine runs silent). */
SDL_AudioDeviceID audio_init(void);
/* Callback channel count: negotiated mono or stereo; mono before device open. */
int audio_output_channels(void);
/* Menu-only mode: game audio silent, menu sounds still play (device stays running). */
void audio_menu_only(SDL_AudioDeviceID adev, int on);
/* Require a new simulation sample after a blocked interval. */
static inline int audio_nitrous_live_sample(int *needs_tick, int blocked, int sim_steps, int active) {
    if (blocked) *needs_tick=1;
    else if (sim_steps>0) *needs_tick=0;
    return !blocked && !*needs_tick && active;
}
/* Publish live or replay nitrous input while serialized with the callback. */
void audio_nitrous_input(SDL_AudioDeviceID device, int active, int variant, int blocked);

/* A host that must own the device's whole output — the movie player (task BL) plays a
 * 32 kHz stereo soundtrack through the game's 44.1 kHz device. `fill` runs on the
 * audio thread and must not decode or allocate: it writes `frames` S16 frames with
 * audio_output_channels() interleaved channels and
 * returns. Pass NULL to hand the device back to the game's mix. */
typedef struct {
    void (*fill)(void *user, int16_t *out, int frames);
    void *user;
} AudioSink;
void audio_attach_sink(SDL_AudioDeviceID adev, const AudioSink *sink);
/* The format a sink must write into the callback buffer (interleaved S16 at the rate audio_init asked
 * for), as printable text. SDL2 cannot read a live device's format back, so audio_init publishes
 * it; "format unknown" until a device is actually open. */
const char *audio_sink_format_text(void);
/* Test hook for the movie attach window (src/movie_screen.c ms_audio_try): while the countdown
 * is positive, audio_device_playing() reports the device as not playing, whatever its real
 * state — the state an AVAudioSession interruption leaves behind on iOS. The movie host has to
 * ride that window out and attach when it clears. The counter advances once per status read, so
 * it doubles as the count of retry attempts; frames = 0 clears a leftover simulation.
 * Test scaffolding: nothing in the game calls it, and only a tool that asks for it ever runs the
 * simulation (see reports/parity/cq). */
int audio_device_playing(SDL_AudioDeviceID adev);
void audio_test_pause_for(int frames);
unsigned audio_test_status_reads(void);
/* Second test hook: while g_audio_sink_probe is non-zero, the callback weighs the buffer a sink
 * just wrote (frames, sum of squares, peak). Needed because SDL_RunAudio does not call the
 * callback at all while the device is paused, so a driver's output file cannot tell "the sink
 * produced silence" from "the sink never ran" — and because the movie's own fill() is static and
 * cannot be called from a test. Zero in every game run. */
extern volatile int g_audio_sink_probe;
extern volatile long g_audio_sink_frames;
extern volatile double g_audio_sink_energy;
extern volatile long g_audio_sink_peak;
/* S16 frames the callback has produced since the device opened (audio-thread
 * bookkeeping a movie host paces its last frames against). */
Sint64 audio_produced_frames(void);

/* One startup read for scene curves and city sound references. Caller frees the image. */
unsigned char *audio_read_reference_image(const char *dataroot, size_t *size);
int audio_nis_engine_load_image(const unsigned char *data, size_t size);
int audio_nis_engine_available(unsigned pattern);

/* Game-thread NIS engine controls for event 13 patterns 3-15.
 * Pass the number of audio updates since the cue (zero on its first update).
 * Call after normal drivetrain controls while the scene owns the engine.
 * Returns zero for unsupported patterns and leaves controls alone. */
int audio_nis_engine_step(unsigned pattern, unsigned update);
/* Pure controls sampler; unsupported patterns leave outputs untouched. */
int audio_nis_engine_sample(unsigned pattern, unsigned update, float *rpm, float *load);

/* Takes ownership of the race-intro stream and starts it; NULL stops and frees the current one. */
struct Speech;
void audio_intro_speech(SDL_AudioDeviceID device, struct Speech *s);

/* Stop an intro at its tail without interrupting an effect that followed it. */
void audio_end_intro(SDL_AudioDeviceID device);

/* Game-thread state. The scene event history is shared by its effect users. */
typedef struct AudioSceneEffects {
    SceneDraw draw;
    ThunderClock clock;
    uint32_t delay_seed;
    Speech *drag[4];
    unsigned drag_ready, take;
    float gain;
    CityEnvelope speech_gate;
} AudioSceneEffects;

/* NULL root releases the unused takes without clearing event history. */
void audio_drag_prepare(AudioSceneEffects *cue, const char *root);
/* Transfers a prepared take only when the shared scene stream is free. */
int audio_drag_failure(SDL_AudioDeviceID device, AudioSceneEffects *cue);

typedef enum AudioSceneStart {
    AUDIO_SCENE_NONE, AUDIO_SCENE_LIGHT, AUDIO_SCENE_HEAVY, AUDIO_SCENE_CRASH
} AudioSceneStart;
/* Call once per active view update. Set crash_camera only on entry to
 * the accepted shot. Leaving the camera lets the recording play out.
 * A heavy thunder request is pending and silent. */
AudioSceneStart audio_scene_frame(SDL_AudioDeviceID device, AudioSceneEffects *cue,
                                  const char *root, float dt, float rain, int loading,
                                  int crash_camera, float master, float effects, float speech_volume);

void audio_selftest(void);   /* band crossfade, gearbox and wall sound controls */

#endif

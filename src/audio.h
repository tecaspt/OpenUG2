/* audio.h — OpenUG2 Audio module: a procedural engine/road/skid/thud synth
 * (no audio assets). The main thread writes the g_* controls, the SDL audio
 * thread reads them — benign float races. */
#ifndef OPENUG2_AUDIO_H
#define OPENUG2_AUDIO_H

#include "speech.h"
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

/* A decoded Gnsu20 RPM sweep (SOUND/ENGINE/GIN_*.gin): one continuous
 * recording of the engine revving rpm_min -> rpm_max, with the file's own
 * rpm->sample-position curve and cycle-aligned grain (loop point) table. */
typedef struct {
    int16_t *samples;
    uint32_t total_samples;
    float rpm_min, rpm_max;
    uint32_t sample_rate;
    uint32_t *rpm_pos;      /* n_rpm+1 sample positions at evenly spaced RPMs */
    int n_rpm;
    uint32_t *grain;        /* n_grain+1 ascending cycle-aligned loop points */
    int n_grain;
} GinsuSweep;

typedef struct {
    GinsuSweep accel_sweep, decel_sweep;
    float play_cursor[2];   /* per-sweep looping cursor (accel, decel) */
    int   grain_idx[2];     /* per-sweep current grain window */
    float grain_rpm[2];     /* recorded rpm at the current grain (cached) */
    /* sub-grain crossfade: a secondary cursor sprouts at the rpm-target
       grain and fades in over ~12ms, then becomes the primary */
    int   xf_on[2], xf_grain[2];
    float xf_cursor[2], xf_rpm[2], xf_t[2];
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
    Ginsu20State gin;               /* native Gnsu20 sweeps (preferred) */
    int sample_mode;                /* 1 = .abk loops loaded, 0 = synth fallback */
    volatile float master_volume;   /* main thread writes */
} EngineSynthState;

extern EngineSynthState g_engine;
extern volatile float g_road_vol;   /* tyre/wind noise, scales with speed */
extern volatile float g_hit;        /* collision thud amplitude (main sets, cb decays) */
extern volatile float g_skid;       /* tyre-screech volume while drifting */
struct SfxGame;
extern struct SfxGame *volatile g_sfx_game;   /* M8 retail effects (sfx_game.h); set after audio_init */
extern volatile int g_sfx_gear;                /* current gear for shift sounds */
extern volatile float g_sfx_master;            /* FE master volume for effects */
struct SfxFe;
extern struct SfxFe *volatile g_sfx_fe;        /* task AQ menu sounds (sfx_fe.h); the callback drains its ring */
/* Career clips are installed under the device lock and owned by the game. */
extern Speech *g_speech[SPEECH_CUE_COUNT];
extern volatile float g_speech_volume;
/* A mask of 1u << SpeechCue lets a scene start layered cues on the same callback. */
/* In-game music (music_player.c): the callback adds fn(user, out, frames, gain) with the menu or
 * the in-game gain. Set user before fn; NULL fn = no music. */
extern void (*volatile g_music_render)(void *user, int16_t *out, int frames, float gain);
extern void *volatile g_music_user;
extern volatile float g_music_gain_menu, g_music_gain_game;
void audio_speech_request(SDL_AudioDeviceID device, unsigned cues);
void audio_speech_stop(SDL_AudioDeviceID device, unsigned cues);
extern volatile float g_scrape;     /* quiet, continuous world-wall friction */
void audio_wall_contact(float inward_mps,float tangent_mps,float dt);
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

/* Open + start the synth device. Returns 0 if unavailable (engine runs silent). */
SDL_AudioDeviceID audio_init(void);
/* Menu-only mode: game audio silent, menu sounds still play (device stays running). */
void audio_menu_only(SDL_AudioDeviceID adev, int on);

/* A host that must own the device's whole output — the movie player (task BL) plays a
 * 32 kHz stereo soundtrack through the game's one mono 44.1 kHz device. `fill` runs on the
 * audio thread and must not decode or allocate: it writes `frames` mono S16 samples and
 * returns. Pass NULL to hand the device back to the game's mix. */
typedef struct {
    void (*fill)(void *user, int16_t *out, int frames);
    void *user;
} AudioSink;
void audio_attach_sink(SDL_AudioDeviceID adev, const AudioSink *sink);
/* The format a sink must write into the callback buffer (mono S16 at the rate audio_init asked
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
/* Mono S16 frames the callback has produced since the device opened (audio-thread
 * bookkeeping a movie host paces its last frames against). */
Sint64 audio_produced_frames(void);

/* Game-thread NIS engine controls for event 13 patterns 3 and 4.
 * Pass the number of audio updates since the cue (zero on its first update).
 * Call after normal drivetrain controls while the scene owns the engine.
 * Returns zero for unsupported patterns and leaves controls alone. */
int audio_nis_engine_step(unsigned pattern, unsigned update);

void audio_selftest(void);   /* band crossfade, gearbox and wall sound controls */

#endif

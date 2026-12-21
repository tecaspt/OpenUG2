#include "data_path.h"
/* audio.c — OpenUG2 Audio module implementation. */
#include "audio.h"
#include "sfx_game.h"
#include "sfx_fe.h"
#include <assert.h>
#include <math.h>
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* band center RPMs (idle / powerband / scream) */
static const float ENG_CENTER[3] = { 1500.0f, 4000.0f, 7000.0f };
/* 4-cyl 4-stroke: 2 firing events per rev -> fundamental = rpm/60*2 */
#define ENG_FIRE_HZ(rpm) ((rpm) / 60.0f * 2.0f)

EngineSynthState g_engine = {
    .current_rpm = ENG_IDLE_RPM, .target_rpm = ENG_IDLE_RPM,
    .load = 0.0f, .current_load = 0.0f, .master_volume = 0.0f,
    .bands = { { ENG_FIRE_HZ(1500.0f), 0, 0 },
               { ENG_FIRE_HZ(4000.0f), 0, 0 },
               { ENG_FIRE_HZ(7000.0f), 0, 0 } },
};
volatile float g_road_vol = 0.0f;
volatile float g_hit = 0.0f;
volatile float g_skid = 0.0f;
volatile float g_scrape = 0.0f;
SfxGame *volatile g_sfx_game = NULL;   /* M8: retail effects; NULL = synthesized effects only */
volatile int g_sfx_gear = 0;
volatile float g_sfx_master = 1.0f;
SfxFe *volatile g_sfx_fe = NULL;       /* AQ: menu sounds; NULL = silent menus */
Speech *g_speech[SPEECH_CUE_COUNT];
volatile float g_speech_volume = 1.0f;
static unsigned speech_pending;

void audio_speech_request(SDL_AudioDeviceID device, unsigned cues)
{
    if (!device) return;
    SDL_LockAudioDevice(device);
    speech_pending |= cues;
    SDL_UnlockAudioDevice(device);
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

void (*volatile g_music_render)(void *user, int16_t *out, int frames, float gain) = NULL;
void *volatile g_music_user = NULL;
volatile float g_music_gain_menu = 1.0f, g_music_gain_game = 1.0f;

static void audio_music_mix(int16_t *out, int frames, int menu)
{
    void (*fn)(void *, int16_t *, int, float) = g_music_render;
    if (fn) fn(g_music_user, out, frames, menu ? g_music_gain_menu : g_music_gain_game);
}

static void audio_speech_mix(int16_t *out, int frames)
{
    for (int cue = 0; cue < SPEECH_CUE_COUNT; ++cue)
        speech_render(g_speech[cue], out, frames);
}

/* While a menu is open (front end, pause, SMS) the device keeps running but only the menu sounds
 * play; pausing the device here would also silence them. */
static volatile int g_audio_menu_only = 0;
void audio_menu_only(SDL_AudioDeviceID adev, int on) {
    if (!adev) return;
    SDL_LockAudioDevice(adev); g_audio_menu_only = on != 0; SDL_UnlockAudioDevice(adev);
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
    if (sink) { g_audio_sink.user = sink->user; g_audio_sink.fill = sink->fill; }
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

void audio_wall_contact(float inward_mps,float tangent_mps,float dt) {
    static float cooldown=0, separated=.12f;
    static int armed=1;
    cooldown=fmaxf(0,cooldown-fmaxf(0,dt));
    /* [inferred] Rearm after 120 ms clear of the wall. Solver impulses in
     * one sustained contact must not play a fresh crash every cooldown. */
    if(inward_mps<=.001f) {
        separated+=fmaxf(0,dt);
        if(separated>=.12f) armed=1;
    } else separated=0;
    g_scrape=inward_mps>0.001f ? .06f*fminf(1,fmaxf(0,tangent_mps)/12) : 0;
    /* Small, repeated engine impulses against a wall are friction, not crashes. */
    if(inward_mps>2.5f && cooldown<=0 && armed) {
        g_hit=fmaxf(g_hit,fminf(.45f,(inward_mps-2.5f)*.025f));
        cooldown=.18f; armed=0;
    }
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

int audio_nis_engine_step(unsigned pattern, unsigned update) {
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
    g_engine.target_rpm = fmaxf(ENG_IDLE_RPM, rpm);
    g_engine.load = fmaxf(0.0f, throttle) * 0.01f;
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

/* rpm at a sample position, from the sweep's marker curve (works for the
 * descending decel curves too) */
static float gin_rpm_at(const GinsuSweep *s, float pos) {
    float step = (s->rpm_max - s->rpm_min) / (float)s->n_rpm;
    for (int i = 0; i < s->n_rpm; i++) {
        float a = (float)s->rpm_pos[i], b = (float)s->rpm_pos[i+1];
        if ((pos >= a && pos <= b) || (pos >= b && pos <= a)) {
            float t = (b != a) ? (pos - a) / (b - a) : 0.0f;
            return s->rpm_min + ((float)i + t) * step;
        }
    }
    /* Deceleration markers descend in sample position as RPM increases.
     * Their endpoint grains can extend past the marker curve: clamp to the
     * RPM at that end, rather than reversing the low/high recording RPM. */
    if (s->rpm_pos[0] > s->rpm_pos[s->n_rpm])
        return pos >= (float)s->rpm_pos[0] ? s->rpm_min : s->rpm_max;
    return pos <= (float)s->rpm_pos[0] ? s->rpm_min : s->rpm_max;
}

/* sample position for an rpm (clamped to the sweep's range) */
static float gin_pos_at(const GinsuSweep *s, float rpm) {
    float t = (rpm - s->rpm_min) / (s->rpm_max - s->rpm_min);
    if (t < 0) { t = 0; } if (t > 1) t = 1;
    float fi = t * (float)s->n_rpm;
    int i = (int)fi; if (i >= s->n_rpm) i = s->n_rpm - 1;
    return (float)s->rpm_pos[i] + (fi - (float)i) *
           ((float)s->rpm_pos[i+1] - (float)s->rpm_pos[i]);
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

int audio_load_ginsu_sweeps(const char *dataroot, const char *carname) {
    Ginsu20State *g = &g_engine.gin;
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
    for (int a = 0; a < 2; a++) {   /* same indexing as the callback: 1=accel */
        GinsuSweep *sw = a ? &g->accel_sweep : &g->decel_sweep;
        g->play_cursor[a] = (float)sw->grain[0];
        g->grain_rpm[a] = gin_rpm_at(sw,
            0.5f*((float)sw->grain[0] + (float)sw->grain[1]));
        if (g->grain_rpm[a] < 1.0f) g->grain_rpm[a] = sw->rpm_min;
    }
    g->has_gin_data = 1;
    return n;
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

int audio_load_engine_bank(const char *dataroot, int carbank) {
    for (int b = 0; b < 3; b++) { free_band(&g_engine.accel_bands[b]); free_band(&g_engine.decel_bands[b]); }
    free_band(&g_engine.idle_band);
    g_engine.sample_mode = 0;
    char path[512];
    snprintf(path, sizeof path, "%s/SOUND/ENGINE/CAR_%02d_ENG_MB_SPU.abk", dataroot, carbank);
    FILE *f = n2_data_fopen(path, "rb");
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
    /* Ginsu engine bank layout: [0]=idle, [1..3]=accel L/M/H, [4..6]=decel
       L/M/H, [7]=high/whine. ponytail: idle+whine unused — fold them in when
       the 3+3 blend feels thin at the extremes. */
    if (nst < 7) { free(d); return 0; }
    int loaded = 0;
    for (int b = 0; b < 7; b++) {
        /* stream 0 = idle, 1..3 = accel L/M/H, 4..6 = decel L/M/H */
        AudioSampleBand *sb = b == 0 ? &g_engine.idle_band
                            : b < 4 ? &g_engine.accel_bands[b-1]
                                    : &g_engine.decel_bands[b-4];
        uint32_t si = (uint32_t)b;
        if (boff + st[si].off >= len) continue;
        sb->samples = (int16_t *)malloc(st[si].count * sizeof(int16_t));
        if (!sb->samples) continue;
        eaxa_decode(d + boff + st[si].off, sb->samples, st[si].count);
        sb->sample_count = st[si].count;
        sb->srate = (float)st[si].rate;
        sb->base_freq = loop_base_freq(sb->samples, sb->sample_count, sb->srate);
        sb->playback_index = 0; sb->volume = 0;
        loaded++;
    }
    free(d);
    g_engine.sample_mode = (loaded == 7);
    return g_engine.sample_mode ? loaded : 0;
}

static void audio_cb(void *ud, Uint8 *stream, int len) {
    (void)ud;
    static float hit = 0.0f, lp = 0.0f, hit_lp=0, scrape=0, scrape_lp=0;
    int16_t *out = (int16_t *)stream;
    int n = len / 2;                 /* mono S16 */
    g_audio_produced += n;
    if (g_audio_sink.fill) {         /* a movie owns the output: nothing else plays over it */
        g_audio_sink.fill(g_audio_sink.user, out, n);
        if (g_audio_sink_probe) {   /* test-only: what did that fill actually put out? */
            int k; long peak = 0; double e = 0;
            for (k = 0; k < n; k++) {
                long v = out[k], a = v < 0 ? -v : v;
                e += (double)v * (double)v;
                if (a > peak) peak = a;
            }
            g_audio_sink_frames += n;
            g_audio_sink_energy += e;
            if (peak > g_audio_sink_peak) g_audio_sink_peak = peak;
        }
        speech_pending = 0;
        return;
    }
    for (int cue = 0; cue < SPEECH_CUE_COUNT; ++cue) {
        if (speech_pending & (1u << cue))
            speech_play(g_speech[cue], g_speech_volume);
    }
    speech_pending = 0;
    if (g_audio_menu_only) {
        memset(stream, 0, (size_t)len);
        audio_music_mix(out, n, 1);
        if (g_sfx_fe) sfx_fe_render(g_sfx_fe, out, n);
        audio_speech_mix(out, n);
        return;
    }
    static float hp = 0.0f; static double sq = 0.0;
    EngineSynthState *e = &g_engine;
    float target = e->target_rpm, load = e->load, master = e->master_volume;
    float road = g_road_vol, skid = g_skid, wall=g_scrape;
    /* M8: groups the retail banks cover leave the synthesized path; the rest keep it */
    SfxGame *sg = g_sfx_game; SfgInput sfx_in; memset(&sfx_in, 0, sizeof sfx_in);
    if (sg) {
        unsigned gr = sfg_groups(sg);
        sfx_in.hit = g_hit; sfx_in.skid = skid; sfx_in.road = road; sfx_in.gear = g_sfx_gear; sfx_in.master = g_sfx_master;
        if (gr & SFG_HAS_IMPACT) { g_hit = 0.0f; } else sfx_in.hit = 0.0f;
        if (gr & SFG_HAS_SKID) skid = 0.0f;
        if (gr & SFG_HAS_ROAD) road = 0.0f;
    }
    if (g_hit > hit) { hit = g_hit; } g_hit = 0.0f;   /* latch a new collision */
    for (int i = 0; i < n; i++) {
        /* engine inertia: revs chase the target (~110ms), load a bit faster */
        e->current_rpm  += (target - e->current_rpm)  * 0.0002f;
        e->current_load += (load   - e->current_load) * 0.0005f;
        float w[3]; eng_band_weights(e->current_rpm, w);
        float eng = 0.0f;
        if (e->gin.has_gin_data) {
            /* native Gnsu20 path: loop the cycle-aligned grain matching the
               current rpm, pitch-corrected by the grain's recorded rpm.
               When rpm moves >6% off the playing grain, a secondary cursor
               sprouts at the target grain and crossfades in over ~12ms
               (dual-grain interpolation — no staircase on fast sweeps).
               Accel/decel sweeps crossfade by load. */
            Ginsu20State *g = &e->gin;
            for (int a = 0; a < 2; a++) {
                GinsuSweep *sw = a ? &g->accel_sweep : &g->decel_sweep;
                float rate = (float)sw->sample_rate / 44100.0f;
                int j = g->grain_idx[a];
                if (g->play_cursor[a] >= (float)sw->grain[j+1])   /* loop own grain */
                    g->play_cursor[a] -= (float)(sw->grain[j+1] - sw->grain[j]);
                if (g->play_cursor[a] < (float)sw->grain[j])
                    g->play_cursor[a] = (float)sw->grain[j];
                if (!g->xf_on[a] &&
                    fabsf(e->current_rpm - g->grain_rpm[a]) > 0.06f * g->grain_rpm[a]) {
                    float pos = gin_pos_at(sw, e->current_rpm);
                    int lo = 0, hi = sw->n_grain - 1;
                    while (lo < hi) {
                        int mid = (lo + hi) / 2;
                        if (pos >= (float)sw->grain[mid+1]) lo = mid + 1; else hi = mid;
                    }
                    if (lo != j) {
                        g->xf_on[a] = 1; g->xf_grain[a] = lo; g->xf_t[a] = 0.0f;
                        g->xf_cursor[a] = (float)sw->grain[lo];
                        g->xf_rpm[a] = gin_rpm_at(sw,
                            0.5f*((float)sw->grain[lo] + (float)sw->grain[lo+1]));
                        if (g->xf_rpm[a] < 1.0f) g->xf_rpm[a] = sw->rpm_min;
                    }
                }
                uint32_t i0 = (uint32_t)g->play_cursor[a];
                float fr = g->play_cursor[a] - (float)i0;
                float s = (sw->samples[i0]*(1.0f-fr) + sw->samples[i0+1]*fr) / 32768.0f;
                g->play_cursor[a] += (e->current_rpm / g->grain_rpm[a]) * rate;
                if (g->xf_on[a]) {
                    int k = g->xf_grain[a];
                    if (g->xf_cursor[a] >= (float)sw->grain[k+1])
                        g->xf_cursor[a] -= (float)(sw->grain[k+1] - sw->grain[k]);
                    uint32_t i1 = (uint32_t)g->xf_cursor[a];
                    float f1 = g->xf_cursor[a] - (float)i1;
                    float s2 = (sw->samples[i1]*(1.0f-f1) + sw->samples[i1+1]*f1) / 32768.0f;
                    float t = g->xf_t[a];
                    s = s*(1.0f-t) + s2*t;
                    g->xf_cursor[a] += (e->current_rpm / g->xf_rpm[a]) * rate;
                    g->xf_t[a] += 1.0f / (0.012f * 44100.0f);
                    if (g->xf_t[a] >= 1.0f) {   /* promote secondary to primary */
                        g->grain_idx[a] = k; g->play_cursor[a] = g->xf_cursor[a];
                        g->grain_rpm[a] = g->xf_rpm[a]; g->xf_on[a] = 0;
                    }
                }
                eng += s * (a ? e->current_load : 1.0f - e->current_load) * master;
            }
            eng *= 0.55f;   /* sweeps are recorded near full scale */
        } else if (e->sample_mode) {
            /* Ginsu path: idle loop below ~2200rpm, crossfading into the 3
               RPM-band loop pairs; accel vs decel crossfaded by load */
            float wi = (2200.0f - e->current_rpm) / 1200.0f;   /* 1 at idle, 0 by 2200 */
            if (wi < 0) { wi = 0; } if (wi > 1) wi = 1;
            AudioSampleBand *ib = &e->idle_band;
            ib->playback_index += (e->current_rpm / ENG_IDLE_RPM) * (ib->srate / 44100.0f);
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
                float ratio = e->current_rpm / ENG_CENTER[b];
                for (int a = 0; a < 2; a++) {
                    AudioSampleBand *sb = a ? &e->accel_bands[b] : &e->decel_bands[b];
                    sb->playback_index += ratio * (sb->srate / 44100.0f);
                    while (sb->playback_index >= (float)sb->sample_count)
                        sb->playback_index -= (float)sb->sample_count;
                    sb->volume = w[b] * (1.0f - wi)
                               * (a ? e->current_load : 1.0f - e->current_load) * master;
                    if (sb->volume < 1e-4f) continue;
                    uint32_t i0 = (uint32_t)sb->playback_index;
                    uint32_t i1 = i0 + 1 < sb->sample_count ? i0 + 1 : 0;
                    float fr = sb->playback_index - (float)i0;
                    float s = (sb->samples[i0]*(1.0f-fr) + sb->samples[i1]*fr) / 32768.0f;
                    eng += s * sb->volume;
                }
            }
            eng *= 1.6f;   /* the game loops are quieter than full scale */
        } else {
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
            eng *= 0.6f;   /* mix gain: matches the old synth's loudness */
        }

        /* --- auxiliary acoustics, layered over any engine mode --- */
        {
            AuxAudio *x = &g_aux;
            float rf = e->current_rpm / ENG_REDLINE_RPM;
            float anz = frand();
            /* turbo whine: pitch and volume follow load * rpm */
            float tv = e->current_load * rf; if (tv > 1.0f) tv = 1.0f;
            x->turbo_phase += (1200.0f * (1.0f + 1.5f*rf)) / 44100.0f;
            if (x->turbo_phase >= 1.0f) x->turbo_phase -= 1.0f;
            eng += (sinf(6.2831853f*x->turbo_phase)*0.8f + anz*0.2f)
                 * tv * 0.045f * master;
            /* blow-off valve: boost vented on a sharp lift-off (load falls
               from >0.7 to <0.15 within the ~150ms hiload memory) */
            x->hiload -= 4.5f / 44100.0f;
            if (e->current_load > x->hiload) x->hiload = e->current_load;
            if (x->hiload > 0.7f && e->current_load < 0.15f && rf > 0.3f &&
                x->bov_env < 0.01f) { x->bov_env = 0.9f; x->hiload = 0.0f; }
            if (x->bov_env > 0.002f) {
                x->bov_hp += (anz - x->bov_hp) * 0.45f;   /* hissy top end */
                eng += (anz - x->bov_hp) * x->bov_env * 0.5f * master;
                x->bov_env *= 0.99975f;                   /* ~250ms tail */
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
                eng += x->pop_lp * x->pop_env * 2.2f * master;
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
        float s = eng + env + scr + thud*.8f + scrape_lp*scrape;
        int v = (int)(s * 11000.0f);
        if (v > 32767) { v = 32767; } if (v < -32768) v = -32768;
        out[i] = (int16_t)v;
    }
    if (sg) sfg_render(sg, &sfx_in, out, n);
    audio_music_mix(out, n, 0);
    if (g_sfx_fe) sfx_fe_render(g_sfx_fe, out, n);   /* AQ: drains the menu-event ring */
    audio_speech_mix(out, n);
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

/* What a sink has to write into the callback buffer. audio_init() fixes it at 44100 Hz mono S16
 * and SDL keeps that spec for the callback whatever the hardware took (see the note in
 * audio_init), so it is published here — the one place that decides it — instead of being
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
    want.freq = 44100; want.format = AUDIO_S16SYS; want.channels = 1;
    want.samples = 1024; want.callback = audio_cb;
    /* allowed_changes stays 0, so this changes nothing about the open: SDL copies `want` into
     * `got` either way (SDL_audio.c open_audio_device() substitutes its own struct when
     * obtained is NULL) and converts to the hardware format after the callback. The point of
     * taking `got` is only to be able to say both specs out loud on the device log; the
     * callback still runs at want's 44100 mono S16 whatever the hardware took. */
    SDL_AudioDeviceID adev = SDL_OpenAudioDevice(NULL, 0, &want, &got, 0);
    if (adev) {
        SDL_PauseAudioDevice(adev, 0);
        g_audio_callback_spec = want;   /* the spec audio_cb is invoked in; see above */
    }
    char want_txt[64], got_txt[64];
    audio_spec_text(&want, want_txt, sizeof want_txt);
    audio_spec_text(&got, got_txt, sizeof got_txt);
    printf("audio: driver=%s wanted %s, device took %s; callback runs at %s\n",
           SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "none",
           want_txt, got_txt, want_txt);
    return adev;
}

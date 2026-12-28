/* Front-end common-bank action graph. */
#include "sfx_fe.h"

#include "sfx_bank.h"
#include "sfx_play.h"
#include "sfx_fe_curve.h"

#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Both banks decode to mono EA-XA at 44100 Hz (measured, every sample). */
#define SFXFE_BANK_FE     "SOUND/FE/FE_MB.abk"
#define SFXFE_BANK_COMMON "SOUND/GLOBAL/FE_COMMON_MB.abk"

/* Default frontend action selectors refer to the common-bank entries. */
enum { ROLE_NAV, ROLE_ACCEPT, ROLE_BACK, ROLE_DENIED, ROLE_SELECT, ROLE_LOOP, ROLE_DRIVE,
       ROLE_TICK, ROLE_DOWN, ROLE_RIGHT, ROLE_GPS_CONNECTED, ROLE_COUNT };
static const int role_bank[ROLE_COUNT] = { 1, 1, 1, 1, 1, 0, 1, 0, 1, 1, 1 };
static const int role_index[ROLE_COUNT] = { 0, 6, 5, 10, 2, 47, 16, 0, 1, 3, 17 };
static const int event_role[SFX_FE_EVENT_COUNT] = {
    [SFX_FE_MOVE] = ROLE_NAV, [SFX_FE_SCROLL] = ROLE_NAV,
    [SFX_FE_ACCEPT] = ROLE_ACCEPT, [SFX_FE_BACK] = ROLE_BACK,
    [SFX_FE_ERROR] = ROLE_DENIED, [SFX_FE_TAB] = ROLE_SELECT,
    [SFX_FE_SCREEN_IN] = -1, [SFX_FE_SCREEN_OUT] = -1,
    [SFX_FE_DIALOG_OPEN] = -1, [SFX_FE_DIALOG_CLOSE] = -1,
    [SFX_FE_UP] = ROLE_NAV, [SFX_FE_DOWN] = ROLE_DOWN,
    [SFX_FE_LEFT] = ROLE_SELECT, [SFX_FE_RIGHT] = ROLE_RIGHT,
    [SFX_FE_GPS_CONNECTED] = ROLE_GPS_CONNECTED,
};

struct SfxFe {
    SfxBank bank[2];
    SfxClip clip[ROLE_COUNT];
    int role_ok[ROLE_COUNT];
    struct SfxPlayer *mix;
    atomic_uint volume_bits;
    int q[SFX_FE_QUEUE];
    atomic_uint q_head;                    /* consumer (audio thread) */
    atomic_uint q_tail;                    /* producer (game thread) */
    atomic_uint dropped;
    int voice[SFX_MAX_VOICES];
    unsigned next_voice;
    int8_t pitch_curve[31];
    int pitch_curve_valid;
    uint32_t random_state[6];  /* audio graph RNG, locally scoped until shared graph state is wired */
};

/* Use the same lock-free word type as the playback queue. Preserve the
 * slider product exactly, including values below one gain step. */
static unsigned volume_bits(float volume) {
    unsigned bits;
    memcpy(&bits, &volume, sizeof bits);
    return bits;
}

static int open_bank(SfxBank *b, const char *root, const char *rel) {
    char path[1024];
    if (snprintf(path, sizeof path, "%s/%s", root, rel) >= (int)sizeof path) return 0;
    if (!sfx_bank_open_file(b, path)) { fprintf(stderr, "sfx_fe: %s unavailable: %s\n", rel, b->error); return 0; }
    return 1;
}

SfxFe *sfx_fe_create(const char *dataroot, uint32_t out_rate) {
    if (!dataroot || !out_rate) return NULL;
    SfxFe *m = (SfxFe *)calloc(1, sizeof *m);
    if (!m) return NULL;
    if (sizeof(float) != sizeof(unsigned) || !atomic_is_lock_free(&m->volume_bits)) {
        free(m);
        return NULL;
    }
    atomic_init(&m->volume_bits,volume_bits(1.0f));
    atomic_init(&m->q_head,0); atomic_init(&m->q_tail,0); atomic_init(&m->dropped,0);
    int have[2] = { open_bank(&m->bank[0], dataroot, SFXFE_BANK_FE),
                    open_bank(&m->bank[1], dataroot, SFXFE_BANK_COMMON) };
    if (have[1]) m->pitch_curve_valid=sfx_fe_curve(m->bank[1].file,m->bank[1].file_len,m->pitch_curve);
    for (int r = 0; r < ROLE_COUNT; r++) {
        m->role_ok[r] = have[role_bank[r]] &&
            sfx_clip_from_bank(&m->clip[r], &m->bank[role_bank[r]], role_index[r]);
    }
    if (!m->role_ok[ROLE_NAV] && !m->role_ok[ROLE_ACCEPT] && !m->role_ok[ROLE_BACK] &&
        !m->role_ok[ROLE_DENIED] && !m->role_ok[ROLE_SELECT]) {
        sfx_fe_destroy(m);                                       /* nothing playable: stay silent */
        return NULL;
    }
    m->mix = sfx_player_create(out_rate);
    if (!m->mix) { sfx_fe_destroy(m); return NULL; }
    return m;
}

void sfx_fe_destroy(SfxFe *m) {
    if (!m) return;
    if (m->mix) sfx_stop_all(m->mix);                            /* voices before their clips */
    for (int r = 0; r < ROLE_COUNT; r++) sfx_clip_free(&m->clip[r]);
    sfx_bank_close(&m->bank[0]);
    sfx_bank_close(&m->bank[1]);
    sfx_player_destroy(m->mix);
    free(m);
}

void sfx_fe_set_volume(SfxFe *m, float volume) {
    if (!m) return;
    if (!(volume >= 0.0f)) volume = 0.0f;                        /* NaN and negatives -> silent */
    atomic_store_explicit(&m->volume_bits, volume_bits(volume > 1.0f ? 1.0f : volume), memory_order_relaxed);
}

int sfx_fe_event(SfxFe *m, int event) {
    if (!m || event < 0 || event >= SFX_FE_EVENT_COUNT) return 0;
    if (event_role[event] < 0) return 0;                         /* silent events never queue */
    unsigned tail = atomic_load_explicit(&m->q_tail,memory_order_relaxed);
    unsigned next = (tail + 1) % SFX_FE_QUEUE;
    if (next == atomic_load_explicit(&m->q_head,memory_order_acquire)) {
        atomic_fetch_add_explicit(&m->dropped,1,memory_order_relaxed); return 0;
    }
    m->q[tail] = event;
    atomic_store_explicit(&m->q_tail,next,memory_order_release);
    return 1;
}

/* Six-word audio graph generator with carry propagation. */
static uint32_t fe_random(SfxFe *m) {
    uint32_t *s = m->random_state;
    uint32_t old4 = s[4], old5 = s[5];
    uint32_t x = old4 + old5;
    uint32_t carry = x < old4 || x < old5;
    s[4] = x;
    uint32_t old = s[3];
    x += old + carry;
    carry = x < old;
    s[3] = x;
    old = s[2]; x += old + carry; carry = x < old; s[2] = x;
    old = s[1]; x += old + carry; carry = x < old; s[1] = x;
    x += carry;
    s[0] += x;
    uint32_t result = s[0];
    if (++s[5] == 0 && ++s[4] == 0 && ++s[3] == 0 && ++s[2] == 0 && ++s[1] == 0) {
        ++s[0];
        ++result;
    }
    return result;
}

static void fe_start_graph(SfxFe *m, int role, float volume) {
    static const int pitch_offset[3] = { 60, -70, 0 };
    unsigned index=fe_random(m)%31u;
    int j=m->pitch_curve_valid?m->pitch_curve[index]:0;
    /* The original receives an integer settings gain. The port's float-to-integer
     * conversion is not yet traced; use nearest rounding as the adapter here. */
    int setting = (int)lrintf(volume * 32767.0f);
    int side = (int)lrint(8000.0 * setting * 0x1.0002p-15);
    int center = (int)lrint(32767.0 * setting * 0x1.0002p-15);
    for (int i = 0; i < 3; i++) {
        float gain = (float)((i == 2 ? center : side) >> 8) / 127.0f;
        float pitch = (float)(4096 + pitch_offset[i] + (int)j) / 4096.0f;
        int v = sfx_play(m->mix, &m->clip[role], gain, pitch, 0);
        if (v) m->voice[m->next_voice++ % SFX_MAX_VOICES] = v;
    }
}

void sfx_fe_render(SfxFe *m, int16_t *out, int n) {
    if (!m || n <= 0) return;
    unsigned bits = atomic_load_explicit(&m->volume_bits,memory_order_relaxed);
    float vol;
    memcpy(&vol, &bits, sizeof vol);
    unsigned head = atomic_load_explicit(&m->q_head,memory_order_relaxed);
    /* A producer burst cannot keep this callback busy beyond one ring. */
    const unsigned tail = atomic_load_explicit(&m->q_tail,memory_order_acquire);
    while (head != tail) {
        int event = m->q[head];
        head = (head + 1) % SFX_FE_QUEUE;
        atomic_store_explicit(&m->q_head,head,memory_order_release);
        int r = event_role[event];
        if (!(vol > 0.0f)) { atomic_fetch_add_explicit(&m->dropped,1,memory_order_relaxed); continue; }
        if (r < 0 || !m->role_ok[r]) continue;
        fe_start_graph(m, r, vol);
    }
    sfx_mix_s16(m->mix, out, n);
}

unsigned sfx_fe_dropped(const SfxFe *m) { return m ? atomic_load_explicit(&m->dropped,memory_order_relaxed) : 0; }
int sfx_fe_voices(const SfxFe *m) {
    if (!m) return 0;
    int n = 0;
    for (int r = 0; r < SFX_MAX_VOICES; r++)
        if (sfx_active(m->mix, m->voice[r])) n++;
    return n;
}
int sfx_fe_event_voice(const SfxFe *m, int event) {
    if (!m || event < 0 || event >= SFX_FE_EVENT_COUNT) return -1;
    int r = event_role[event];
    return (r >= 0 && m->role_ok[r]) ? role_index[r] : -1;
}

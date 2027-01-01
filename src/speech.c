/* SDATA stream decoding and career cue lookup. See docs/parity/CAREER-SPEECH.md. */
#include "speech.h"
#include "data_path.h"

#include "bigf.h"
#include "mtalk.h"
#include "sfx_play.h"
#include "sfx_bank.h"

#include <stdio.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#define EACS_HDR        8      /* fourcc + LE size that counts those 4 bytes */
#define SPEECH_BANK     "speech/UG2_Speech"
#define NIS_BANK        "speech/nisaudio"
#define SPEECH_ENTRY    SPEECH_BANK ".big"
#define CUE_OUTPUT_RATE 44100u
#define CODEC_MICROTALK 0x16u
#define DEF_RATE        22050u /* the PT block of a speech stream carries no 0x84 rate tag */
#define SPEECH_MAX_SAMPLES 0x40000000u  /* == sfx_clip_from_pcm's bound, so the two agree */

static uint32_t le32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

struct Speech {
    SfxPlayer *mix;
    SfxClip clip;
    int voice;
    uint32_t rate;
    SfxPlayer *stereo_mix[2];
    SfxClip stereo_clip[2];
    int stereo_voice[2], rendered_stereo;
};

/* PT tag 0xfd starts the subheader. Length 0xff encodes a four-byte value. */
static int pt_read(const unsigned char *d, size_t len, size_t p, uint32_t *codec,
                   uint32_t *frames, int *stereo, uint32_t *rate)
{
    size_t q = p + 4;

    *codec = 0;
    *frames = 0;
    *stereo = 0;
    while (q < len) {
        unsigned tag = d[q];
        unsigned n;
        uint32_t v = 0;

        if (tag == 0xff || tag == 0xfe) return 1;
        if (tag == 0xfd) { q++; continue; }
        if (q + 1 >= len) return 0;
        n = d[q + 1];
        if (n == 0xff) {
            if (q + 6 > len) return 0;
            v = be32(d + q + 2);
            q += 6;
        } else {
            if (q + 2 + n > len) return 0;
            for (unsigned k = 0; k < n; k++) v = (v << 8) | d[q + 2 + k];
            q += 2 + n;
        }
        if (tag == 0x85) *frames = v;
        else if (tag == 0xa0) *codec = v;
        else if (tag == 0x82) *stereo = v == 2 ? 1 : v == 1 ? 0 : -1;
        else if (tag == 0x84) *rate = v;
    }
    return 0;
}

/* A chunk fourcc is printable ASCII, which is what separates a real header from the zero padding
 * between chunks and from a stream body misread as one (the rule tools/speech_wav.c walks by). */
static int is_fourcc(const unsigned char *p)
{
    for (int k = 0; k < 4; k++) if (p[k] < 32 || p[k] > 126) return 0;
    return 1;
}

/* Decodes SCHl section `want` of the entry image into a malloc'd mono PCM buffer, the packets
 * going to mtalk_decode exactly as tools/speech_wav.c feeds them (payload + MTALK_SCDL_HDR + 1,
 * which is body + 1: the sample count, the mono channel offset and the start flag are framing, not
 * data — §4b measured the flag 0 in every speech packet, and mistaking it for data is what made an
 * early decode noise).
 * *out_rate takes the stream's rate, which is DEF_RATE for every speech stream: its PT block
 * carries no 0x84 tag (§3), so the rate is the project's own assumption, not a read field.
 * Returns the sample count and sets *pcm_out, or 0 for: stream not present, a codec this module
 * cannot decode, a declared count that disagrees with the packet sum, a stream too long for the
 * mixer, a packet that will not split or decode, or no memory.
 *
 * The buffer is sized from the packet sum, and §5a's other fact — SUM(SCDl word0) equals the
 * stream's own PT 0x85 count exactly, on all 857 speech streams — is then asserted rather than
 * trusted, because that agreement is what proves the walk saw every packet: §5 records a walk that
 * silently discarded half of them, and a half-count is exactly the wrong number this module would
 * otherwise play at half length. */
static uint32_t decode_stream(const unsigned char *d, size_t len, int want,
                              uint32_t *out_rate, int16_t **pcm_out)
{
    size_t pos = 0;
    int section = -1, seen = 0;
    uint32_t total = 0, codec = 0, declared = 0;
    int stereo = 0;
    int16_t *pcm = NULL;
    size_t produced = 0;
    MtalkDecoder dec;

    *out_rate = DEF_RATE;
    /* Pass 1: the PT block and the packet sum. */
    while (pos + EACS_HDR <= len) {
        uint32_t size = le32(d + pos + 4);
        const unsigned char *fc = d + pos;

        if (!is_fourcc(fc) || size < EACS_HDR || pos + size > len) break;
        if (memcmp(fc, "SCHl", 4) == 0) {
            section++;
            if (section == want && !seen) {
                seen = 1;
                for (size_t k = pos + EACS_HDR; k + 4 <= pos + size; k++) {
                    if (memcmp(d + k, "PT\0\0", 4) != 0) continue;
                    pt_read(d, len, k, &codec, &declared, &stereo, out_rate);
                    break;
                }
            }
        } else if (memcmp(fc, "SCDl", 4) == 0 && section == want) {
            uint32_t frames;
            const unsigned char *body;
            size_t body_len;
            if (mtalk_scdl(d + pos + EACS_HDR, size - EACS_HDR, &frames, &body, &body_len)) {
                if (frames > SPEECH_MAX_SAMPLES - total) return 0;
                total += frames;
            }
        } else if (memcmp(fc, "SCEl", 4) == 0 && section == want) {
            break;
        }
        pos += size;
    }
    if (!seen || codec != CODEC_MICROTALK || stereo) return 0;
    /* `!total` is a separate refusal so the reason stays legible: a section that carries no usable
     * SCDl is empty, and there is nothing to allocate or play. */
    if (!total) return 0;
    if (declared && declared != total) return 0;

    pcm = (int16_t *)malloc((size_t)total * sizeof *pcm);
    if (!pcm) return 0;
    mtalk_init(&dec);
    pos = 0; section = -1;
    while (pos + EACS_HDR <= len) {
        uint32_t size = le32(d + pos + 4);
        const unsigned char *fc = d + pos;

        if (!is_fourcc(fc) || size < EACS_HDR || pos + size > len) break;
        if (memcmp(fc, "SCHl", 4) == 0) section++;
        else if (memcmp(fc, "SCDl", 4) == 0 && section == want) {
            uint32_t frames;
            const unsigned char *body;
            size_t body_len;
            if (!mtalk_scdl(d + pos + EACS_HDR, size - EACS_HDR, &frames, &body, &body_len) ||
                frames > total - produced ||
                !mtalk_decode(&dec, body + 1, body_len - 1, pcm + produced, frames)) {
                free(pcm);
                return 0;
            }
            produced += frames;
        } else if (memcmp(fc, "SCEl", 4) == 0 && section == want) {
            break;
        }
        pos += size;
    }
    if (produced != total) { free(pcm); return 0; }
    *pcm_out = pcm;
    return total;
}

static Speech *speech_from_pcm(int16_t *pcm, uint32_t samples, uint32_t rate,
                               uint32_t out_rate)
{
    Speech *s;
    if (!samples) return NULL;
    s = (Speech *)calloc(1, sizeof *s);
    if (!s) { free(pcm); return NULL; }
    s->mix = sfx_player_create(out_rate);
    if (!s->mix || !sfx_clip_from_pcm(&s->clip, pcm, samples, rate)) {
        free(pcm);
        if (s->mix) sfx_player_destroy(s->mix);
        free(s);
        return NULL;
    }
    s->rate = rate;
    return s;
}

/* Indexed selectors for the supported career and NIS cues. */
static const struct CueSelector {
    int nis;
    uint16_t event;
    unsigned char bits[3];
} cue_selectors[SPEECH_CUE_COUNT] = {
    [SPEECH_INTRO_SMS]     = {0, 0x0027, {0, 11, 5}},
    [SPEECH_AIRPORT_VOICE] = {0, 0x0027, {0, 15, 5}},
    [SPEECH_AIRPORT_NIS]   = {1, 0x4024, {10, 14, 0}},
    [SPEECH_SHOP_ENTER]    = {1, 0x4024, {9, 14, 0}},
    [SPEECH_SHOP_EXIT]     = {1, 0x4024, {9, 15, 0}},
};

/* -1 = malformed index, 0 = valid event but absent tuple, 1 = match. */
static int selector_offset_checked(const struct CueSelector *selector, unsigned unit,
                           const unsigned char *idx, size_t size, uint32_t *offset)
{
    if (!idx || !offset ||
        size < 0x50 || le32(idx) != 1 || !unit) return -1;
    uint32_t count = le32(idx + 4);
    if (count < 2 || count > (size - 0x50) / 16) return -1;

    size_t table_end = 0x50 + (size_t)count * 16;
    int found_event = 0, found_tuple = 0;
    for (uint32_t i = 1; i < count; ++i) {
        const unsigned char *row = idx + 0x50 + (size_t)i * 16;
        size_t pos = le32(row);
        size_t len = le32(row - 4);
        uint32_t base = le32(row + 4);
        if (pos < table_end || pos > size || len > size - pos || len < 12) return -1;
        const unsigned char *record = idx + pos;
        unsigned entries = record[5];
        if ((unsigned)(record[0] | record[1] << 8) != selector->event) continue;
        if (found_event++ || record[2] != 0xff || record[3] != 0xff || record[4] != 3 ||
            entries > (len - 12) / 5) return -1;
        for (unsigned j = 0; j < entries; ++j) {
            const unsigned char *entry = record + 12 + j * 5;
            uint64_t relative = (uint64_t)(entry[0] << 8 | entry[1]) * unit;
            if (memcmp(entry + 2, selector->bits, sizeof selector->bits) == 0) {
                if (found_tuple++ || relative > UINT32_MAX - base) return -1;
                *offset = base + (uint32_t)relative;
            }
        }
    }
    return found_event ? found_tuple : -1;
}

/* SoundFX_Select uses the final directory row, two bit numbers and
 * 256-byte units. Check the whole event, including unrelated selectors.
 * Bound the read by the next stream, even if it has a different selector. */
static int soundfx_offset(const unsigned char *idx, size_t size, uint32_t bank_size,
                          unsigned first, unsigned second, unsigned expected,
                          unsigned take, uint32_t *offset, uint32_t *end)
{
    if (!idx || !offset || !end || take >= expected || size < 0x58 || le32(idx) != 1) return 0;
    uint32_t count = le32(idx + 4);
    if (!count || count > (size - 0x58) / 16) return 0;
    size_t table_end = 0x58 + (size_t)count * 16;
    int found = 0;
    unsigned matches = 0;
    uint32_t start = 0, limit = bank_size;
    for (uint32_t i = 1; i <= count; i++) {
        const unsigned char *row = idx + 0x50 + (size_t)i * 16;
        size_t pos = le32(row), len = le32(row - 4);
        uint32_t base = le32(row + 4);
        if (pos < table_end || pos > size || len > size - pos || len < 12) return 0;
        const unsigned char *r = idx + pos;
        if ((r[0] | r[1] << 8) != 0x400e) continue;
        unsigned n = r[5];
        if (found++ || r[2] != 0xff || r[3] != 0xff || r[4] != 2 || n > (len - 12) / 4) return 0;
        uint32_t previous = 0;
        for (unsigned j = 0; j < n; j++) {
            const unsigned char *e = r + 12 + j * 4;
            uint32_t relative = (uint32_t)(e[0] << 8 | e[1]) * 256u;
            if (base >= bank_size || relative >= bank_size - base || (j && relative <= previous) ||
                e[2] >= 32 || e[3] >= 32) return 0;
            previous = relative;
            if (matches > take && limit == bank_size) limit = base + relative;
            if (e[2] == first && e[3] == second && matches++ == take) start = base + relative;
        }
    }
    if (matches != expected) return 0;
    *offset = start;
    *end = limit;
    return 1;
}

static int blown_offset(const unsigned char *idx, size_t size, uint32_t bank_size,
                        unsigned take, uint32_t *offset, uint32_t *end)
{
    return soundfx_offset(idx, size, bank_size, 3, 4, 4, take, offset, end);
}

static int selector_offset(const struct CueSelector *selector, unsigned unit,
                           const unsigned char *idx, size_t size, uint32_t *offset)
{
    if (!idx || !offset || size < 0x50 || le32(idx) != 1) return 0;
    uint32_t count = le32(idx + 4);
    if (count < 2 || count > (size - 0x50) / 16) return 0;
    size_t table_end = 0x50 + (size_t)count * 16;
    for (uint32_t i = 1; i < count; ++i) {
        const unsigned char *row = idx + 0x50 + (size_t)i * 16;
        size_t pos = le32(row), len = le32(row - 4);
        uint32_t base = le32(row + 4);
        if (pos < table_end || pos > size || len > size - pos || len < 12) continue;
        const unsigned char *record = idx + pos;
        unsigned entries = record[5];
        if ((unsigned)(record[0] | record[1] << 8) != selector->event ||
            record[2] != 0xff || record[3] != 0xff || record[4] != 3 || entries > (len - 12) / 5) continue;
        for (unsigned j = 0; j < entries; ++j) {
            const unsigned char *entry = record + 12 + j * 5;
            uint32_t relative = (uint32_t)(entry[0] << 8 | entry[1]) * unit;
            if (memcmp(entry + 2, selector->bits, sizeof selector->bits) == 0 && relative <= UINT32_MAX - base) {
                *offset = base + relative;
                return 1;
            }
        }
    }
    return 0;
}

int speech_cue_offset(SpeechCue cue, const unsigned char *idx, size_t size, uint32_t *offset)
{
    if ((unsigned)cue >= SPEECH_CUE_COUNT) return 0;
    return selector_offset(&cue_selectors[cue], cue_selectors[cue].nis ? 512u : 256u,
                           idx, size, offset);
}

/* Retail 0x4847b1-0x4848d5 / 0x484a50-0x484a60. camera is the
 * effective selector camera (authored track plus retail's context adjustment). */
int speech_intro_offset(unsigned scene, unsigned camera, int race_mode_three,
                        const unsigned char *idx, size_t size, uint32_t *offset)
{
    if (scene < 1 || scene > 28 || camera > 13) return 0;
    struct CueSelector selector = {1, 0x4023,
        {(unsigned char)(scene - 1), (unsigned char)(camera ? camera - 1 : 13),
         (unsigned char)(race_mode_three ? 2 : 0)}};
    return selector_offset(&selector, 2048u, idx, size, offset);
}

static uint32_t decode_nis(const unsigned char *d, size_t len, int want_stereo, uint32_t *rate, int16_t **out)
{
    enum { MAX_PACKET_FRAMES = 2156 };
    int16_t left[MAX_PACKET_FRAMES], right[MAX_PACKET_FRAMES];
    SfxXaState channels[2] = {{0}, {0}};
    uint32_t declared, codec, produced = 0;
    int stereo;
    size_t pos;
    if (len < 12 || memcmp(d, "SCHl", 4) || memcmp(d + 8, "PT\0\0", 4)) return 0;
    pos = le32(d + 4);
    if (pos < 12 || pos > len ||
        !pt_read(d, pos, 8, &codec, &declared, &stereo, rate) || codec || stereo != want_stereo ||
        *rate != 32000 || !declared || declared > SPEECH_MAX_SAMPLES ||
        declared > len * (uint64_t)28 / (stereo ? 30u : 15u) ||
        (uint64_t)declared * 2 * sizeof(int16_t) > SIZE_MAX) return 0;

    int16_t *pcm = malloc((size_t)declared * (stereo ? 2 : 1) * sizeof *pcm);
    if (!pcm) return 0;
    while (len - pos >= EACS_HDR) {
        const unsigned char *packet = d + pos;
        uint32_t size = le32(packet + 4);
        if (size < EACS_HDR || size > len - pos) break;
        if (memcmp(packet, "SCEl", 4) == 0 && produced == declared) {
            *out = pcm;
            return produced;
        }
        if (memcmp(packet, "SCDl", 4) == 0) {
            if (size < (stereo ? 20u : 16u)) break;
            uint32_t frames = le32(packet + 8);
            if (le32(packet + 12) || !frames || frames > MAX_PACKET_FRAMES || frames > declared - produced) break;
            if (!stereo) {
                if (!sfx_xa_decode(&channels[0], packet + 16, size - 16, pcm + produced, frames)) break;
                produced += frames;
                pos += size;
                continue;
            }
            uint32_t split = le32(packet + 16);
            uint32_t body_len = size - 20;
            if (split > body_len ||
                !sfx_xa_decode(&channels[0], packet + 20, split, left, frames) ||
                !sfx_xa_decode(&channels[1], packet + 20 + split, body_len - split, right, frames))
                break;
            for (uint32_t i = 0; i < frames; ++i) {
                pcm[2 * (produced + i)] = left[i];
                pcm[2 * (produced + i) + 1] = right[i];
            }
            produced += frames;
        } else if (memcmp(packet, "SCCl", 4) != 0) {
            break;
        }
        pos += size;
    }
    free(pcm);
    return 0;
}

/* All allocation happens while loading the cue. Preserve the legacy mono decode before
 * resampling and independent source channels for stereo. */
static Speech *speech_from_stereo(int16_t *pcm, uint32_t frames, uint32_t rate, uint32_t out_rate)
{
    if (!frames) return NULL;
    int16_t *mono = malloc((size_t)frames * sizeof *mono);
    int16_t *left = malloc((size_t)frames * sizeof *left);
    int16_t *right = malloc((size_t)frames * sizeof *right);
    if (!mono || !left || !right) { free(mono); free(left); free(right); free(pcm); return NULL; }
    for (uint32_t i = 0; i < frames; i++) {
        left[i] = pcm[2*i]; right[i] = pcm[2*i+1];
        mono[i] = (int16_t)(((int)left[i] + right[i]) / 2);
    }
    free(pcm);
    Speech *s = speech_from_pcm(mono, frames, rate, out_rate);
    if (!s) { free(left); free(right); return NULL; }
    s->stereo_mix[0] = sfx_player_create(out_rate);
    s->stereo_mix[1] = sfx_player_create(out_rate);
    if (!s->stereo_mix[0] || !s->stereo_mix[1]) {
        free(left); free(right); speech_destroy(s); return NULL;
    }
    sfx_clip_from_pcm(&s->stereo_clip[0], left, frames, rate);
    sfx_clip_from_pcm(&s->stereo_clip[1], right, frames, rate);
    return s;
}

static int speech_open(const char *root, Bigf *viv)
{
    char path[1024];
    if (!root || snprintf(path, sizeof path, "%s/SDATA/sdat.viv", root) >= (int)sizeof path)
        return 0;
    if (bigf_open_file(viv, path)) return 1;
    fprintf(stderr, "speech: %s unavailable: %s\n", path, viv->error);
    return 0;
}

Speech *speech_create(const char *dataroot, int stream)
{
    Bigf viv;
    if (stream < 0 || !speech_open(dataroot, &viv)) return NULL;
    int idx = bigf_find(&viv, SPEECH_ENTRY);
    int16_t *pcm = NULL;
    uint32_t rate = DEF_RATE, samples = 0;
    if (bigf_entry_ok(&viv, idx)) {
        const BigfEntry *entry = &viv.entries[idx];
        samples = decode_stream(viv.file + entry->off, entry->size, stream, &rate, &pcm);
    }
    bigf_close(&viv);
    return speech_from_pcm(pcm, samples, rate, rate);
}

void speech_load_cues(const char *root, Speech *clips[SPEECH_CUE_COUNT])
{
    Bigf viv;
    for (int cue = 0; cue < SPEECH_CUE_COUNT; ++cue) clips[cue] = NULL;
    if (!speech_open(root, &viv)) return;

    for (int cue = 0; cue < SPEECH_CUE_COUNT; ++cue) {
        int nis = cue_selectors[cue].nis;
        int idx = bigf_find(&viv, nis ? NIS_BANK ".idx" : SPEECH_BANK ".idx");
        int big = bigf_find(&viv, nis ? NIS_BANK ".big" : SPEECH_ENTRY);
        if (!bigf_entry_ok(&viv, idx) || !bigf_entry_ok(&viv, big)) continue;
        const BigfEntry *index = &viv.entries[idx], *bank = &viv.entries[big];
        uint32_t offset;
        if (!speech_cue_offset(cue, viv.file + index->off, index->size, &offset) ||
            bank->size < EACS_HDR || offset > bank->size - EACS_HDR) continue;
        const unsigned char *data = viv.file + bank->off + offset;
        size_t len = bank->size - offset;
        if (memcmp(data, "SCHl", 4) != 0) continue;
        uint32_t rate = DEF_RATE;
        int16_t *pcm = NULL;
        uint32_t frames = nis ? decode_nis(data, len, 1, &rate, &pcm) :
                                decode_stream(data, len, 0, &rate, &pcm);
        clips[cue] = nis ? speech_from_stereo(pcm, frames, rate, CUE_OUTPUT_RATE) :
                           speech_from_pcm(pcm, frames, rate, CUE_OUTPUT_RATE);
    }
    bigf_close(&viv);
}

typedef struct OutrunTake {
    uint32_t offset;
    unsigned char moment, voice, variant, ordinal;
} OutrunTake;

struct SpeechOutrun {
    OutrunTake *takes;
    size_t count;
    int recent[5][7];
    char *path;
    unsigned char *image;
    size_t image_size;
    uint32_t bank_offset, bank_size;
};

static int outrun_variant(unsigned voice)
{
    switch (voice) {
    case 1u: return 0;
    case 2u: return 1;
    case 4u: return 2;
    case 8u: return 3;
    case 0x200u: return 4;
    default: return -1;
    }
}

SpeechOutrun *speech_outrun_from_index(const unsigned char *idx, size_t idx_size,
                                      const unsigned char *bank, size_t bank_size)
{
    if (!idx || idx_size < 0x58 || le32(idx) != 1) return NULL;
    uint32_t rows = le32(idx + 4);
    if (!rows || rows > (idx_size - 0x50 - 8) / 16) return NULL;
    SpeechOutrun *out = calloc(1, sizeof *out);
    if (!out) return NULL;
    unsigned seen_variants = 0;
    for (int v = 0; v < 5; ++v)
        for (int j = 0; j < 7; ++j) out->recent[v][j] = -1;
    for (uint32_t i = 1; i <= rows; ++i) {
        size_t row = 0x50 + (size_t)i * 16;
        size_t pos = le32(idx + row), len = le32(idx + row - 4);
        uint32_t base = le32(idx + row + 4);
        if (pos < 0x50 + (size_t)rows * 16 + 8 || pos > idx_size || len > idx_size - pos || len < 12) continue;
        const unsigned char *record = idx + pos;
        if (record[0] != 0x28 || record[1] || record[4] != 3 || record[5] > (len - 12) / 5) continue;
        unsigned record_variant = (unsigned)(record[2] | record[3] << 8);
        if (record_variant < 1 || record_variant > 5 || (seen_variants & (1u << record_variant))) {
            speech_outrun_destroy(out); return NULL;
        }
        seen_variants |= 1u << record_variant;
        for (unsigned j = 0; j < record[5]; ++j) {
            const unsigned char *entry = record + 12 + j * 5;
            if (entry[2] != 3 || entry[3] > 7 || entry[4] > 9) continue;
            unsigned voice = 1u << entry[4];
            int variant = outrun_variant(voice);
            static const unsigned variant_number[] = {3, 1, 2, 4, 5};
            if (variant < 0 || (unsigned)(record[2] | record[3] << 8) != variant_number[variant]) continue;
            OutrunTake *takes = realloc(out->takes, (out->count + 1) * sizeof *takes);
            if (!takes) { speech_outrun_destroy(out); return NULL; }
            out->takes = takes;
            OutrunTake *take = &out->takes[out->count++];
            uint64_t offset = (uint64_t)base + (uint64_t)(entry[0] << 8 | entry[1]) * 256u;
            *take = (OutrunTake){offset <= UINT32_MAX ? (uint32_t)offset : UINT32_MAX,
                entry[3], entry[4], (unsigned char)variant, (unsigned char)j};

        }
    }
    if (bank && bank_size) {
        if (bank_size > (256u << 10) || !(out->image = malloc(bank_size))) {
            speech_outrun_destroy(out); return NULL;
        }
        memcpy(out->image, bank, bank_size);
        out->image_size = bank_size;
        out->bank_size = (uint32_t)bank_size;
    }
    return out;
}

static unsigned char *read_range(FILE *f, uint32_t off, size_t size);

SpeechOutrun *speech_outrun_load_file(const char *path)
{
    enum { MAX_INDEX = 1 << 20, MAX_DIRECTORY = 1 << 20 };
    unsigned char head[16], *dir = NULL, *index = NULL;
    uint32_t idx_off = 0, idx_size = 0, big_off = 0, big_size = 0;
    SpeechOutrun *out = NULL;
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (!f) return NULL;
    long file_size = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
    if (fseek(f, 0, SEEK_SET) != 0) file_size = -1;
    uint32_t dir_size = file_size >= 0 && fread(head, 1, sizeof head, f) == sizeof head &&
                        !memcmp(head, "BIG4", 4) ? be32(head + 12) : 0;
    if (dir_size > 16 && dir_size <= MAX_DIRECTORY) dir = read_range(f, 0, dir_size);
    size_t at = 16, remaining = dir ? be32(head + 8) : 0;
    for (; remaining && at + 8 < dir_size; --remaining) {
        const unsigned char *name = dir + at + 8, *end = memchr(name, 0, dir_size - at - 8);
        if (!end) break;
        if (!strcmp((const char *)name, SPEECH_BANK ".idx")) {
            if (idx_size) break;
            idx_off = be32(dir + at); idx_size = be32(dir + at + 4);
        }
        if (!strcmp((const char *)name, SPEECH_ENTRY)) {
            if (big_size) break;
            big_off = be32(dir + at); big_size = be32(dir + at + 4);
        }
        at = (size_t)(end - dir) + 1;
    }
    if (!remaining && idx_size && idx_size <= MAX_INDEX && big_size && idx_off >= dir_size &&
        big_off >= dir_size && (uint64_t)idx_off + idx_size <= (uint64_t)file_size &&
        (uint64_t)big_off + big_size <= (uint64_t)file_size)
        index = read_range(f, idx_off, idx_size);
    if (index && (out = speech_outrun_from_index(index, idx_size, NULL, 0))) {
        size_t n = strlen(path) + 1;
        out->path = malloc(n);
        if (!out->path) { speech_outrun_destroy(out); out = NULL; }
        else { memcpy(out->path, path, n); out->bank_offset = big_off; out->bank_size = big_size; }
    }
    free(index); free(dir); fclose(f);
    return out;
}

SpeechOutrun *speech_outrun_load(const char *root)
{
    char path[4096], resolved[4096];
    if (!root || snprintf(path, sizeof path, "%s/SDATA/sdat.viv", root) >= (int)sizeof path ||
        !n2_resolve_path(path, resolved, sizeof resolved)) return NULL;
    return speech_outrun_load_file(resolved);
}

void speech_outrun_destroy(SpeechOutrun *bank)
{
    if (!bank) return;
    free(bank->image);
    free(bank->path);
    free(bank->takes);
    free(bank);
}

int speech_outrun_select_id(SpeechOutrun *bank, unsigned moment_mask,
                            unsigned voice_mask, uint32_t random_value, size_t *id)
{
    int variant = outrun_variant(voice_mask);
    if (!bank || !id || variant < 0 || !moment_mask || (moment_mask & (moment_mask - 1))) return 0;
    size_t eligible = 0, chosen = SIZE_MAX, oldest = SIZE_MAX;
    int oldest_age = -1;
    for (size_t i = 0; i < bank->count; ++i) {
        OutrunTake *t = &bank->takes[i];
        if (t->variant != variant || (1u << t->moment) != moment_mask) continue;
        int age = -1;
        for (int j = 0; j < 7; ++j) if (bank->recent[variant][j] == t->ordinal) { age = j; break; }
        if (age < 0) ++eligible;
        else if (age > oldest_age) { oldest_age = age; oldest = i; }
    }
    if (eligible) {
        size_t target = random_value % eligible;
        for (size_t i = 0; i < bank->count; ++i) {
            OutrunTake *t = &bank->takes[i];
            if (t->variant != variant || (1u << t->moment) != moment_mask) continue;
            int recent = 0;
            for (int j = 0; j < 7; ++j) recent |= bank->recent[variant][j] == t->ordinal;
            if (!recent && !target--) { chosen = i; break; }
        }
    } else chosen = oldest;
    if (chosen == SIZE_MAX) return 0;
    for (int j = 6; j > 0; --j) bank->recent[variant][j] = bank->recent[variant][j - 1];
    bank->recent[variant][0] = bank->takes[chosen].ordinal;
    *id = chosen;
    return 1;
}

size_t speech_outrun_count(const SpeechOutrun *bank) { return bank ? bank->count : 0; }
int speech_outrun_info(const SpeechOutrun *bank, size_t index, unsigned *moment, unsigned *voice)
{
    if (!bank || index >= bank->count) return 0;
    const OutrunTake *t = &bank->takes[index];
    if (moment) *moment = 1u << t->moment;
    if (voice) *voice = 1u << t->voice;
    return 1;
}

size_t speech_outrun_bytes(const SpeechOutrun *bank)
{
    return bank ? sizeof *bank + bank->count * sizeof *bank->takes + bank->image_size +
                  (bank->path ? strlen(bank->path) + 1 : 0) : 0;
}

Speech *speech_outrun_decode(const SpeechOutrun *bank, size_t index)
{
    enum { OUTRUN_MAX_INPUT = 256 << 10, OUTRUN_MAX_PCM = 1 << 20 };
    if (!bank || index >= bank->count) return NULL;
    uint32_t off = bank->takes[index].offset;
    if (off >= bank->bank_size) return NULL;
    FILE *f = bank->path ? fopen(bank->path, "rb") : NULL;
    if (!f && !bank->image) return NULL;
    if (f && ((uint64_t)bank->bank_offset + off > LONG_MAX ||
              fseek(f, (long)((uint64_t)bank->bank_offset + off), SEEK_SET))) { fclose(f); return NULL; }
    unsigned char *data = NULL;
    size_t len = 0;
    uint32_t samples = 0;
    int ended = 0;
    while (len + EACS_HDR <= OUTRUN_MAX_INPUT && (uint64_t)off + len + EACS_HDR <= bank->bank_size) {
        unsigned char hdr[EACS_HDR];
        if (f) { if (fread(hdr, 1, sizeof hdr, f) != sizeof hdr) break; }
        else memcpy(hdr, bank->image + off + len, sizeof hdr);
        uint32_t size = le32(hdr + 4);
        if (!is_fourcc(hdr) || size < EACS_HDR || size > OUTRUN_MAX_INPUT - len ||
            (uint64_t)off + len + size > bank->bank_size) break;
        unsigned char *next = realloc(data, len + size);
        if (!next) break;
        data = next; memcpy(data + len, hdr, sizeof hdr);
        if (f) { if (fread(data + len + EACS_HDR, 1, size - EACS_HDR, f) != size - EACS_HDR) break; }
        else memcpy(data + len + EACS_HDR, bank->image + off + len + EACS_HDR, size - EACS_HDR);
        if (!memcmp(hdr, "SCDl", 4)) {
            uint32_t frames; const unsigned char *body; size_t body_len;
            if (mtalk_scdl(data + len + EACS_HDR, size - EACS_HDR, &frames, &body, &body_len)) {
                if (frames > OUTRUN_MAX_PCM / 2 - samples) break;
                samples += frames;
            }
        }
        len += size;
        if (!memcmp(hdr, "SCEl", 4)) { ended = 1; break; }
    }
    if (f) fclose(f);
    Speech *clip = NULL;
    if (ended && len >= EACS_HDR && !memcmp(data, "SCHl", 4)) {
        uint32_t rate = DEF_RATE; int16_t *pcm = NULL;
        uint32_t frames = decode_stream(data, len, 0, &rate, &pcm);
        clip = speech_from_pcm(pcm, frames, rate, CUE_OUTPUT_RATE);
    }
    free(data);
    return clip;
}

int speech_outrun_start(SpeechOutrunSession *s, int result_seen, uint32_t random_value,
                        unsigned *moment, unsigned *voice)
{
    static const unsigned voices[] = {1, 2, 4, 8, 0x200};
    if (!s || !moment || !voice || s->active) return 0;
    s->first = !result_seen;
    s->voice = s->first ? 0x200u : voices[random_value % 5];
    s->active = 1;
    *moment = s->first ? 0x20u : 1u;
    *voice = s->voice;
    return 1;
}

int speech_outrun_result(SpeechOutrunSession *s, int won, uint32_t random_value,
                         unsigned *moment, unsigned *voice)
{
    if (!s || !moment || !voice || !s->active || (won != 0 && won != 1)) return 0;
    *moment = s->first ? (won ? 0x40u : 0x80u) :
                         (won ? (random_value & 1 ? 0x10u : 0x8u) :
                                (random_value & 1 ? 0x2u : 0x4u));
    *voice = s->voice;
    s->active = 0;
    return 1;
}

/* Reads `size` bytes at `off`; NULL on any failure. */
static unsigned char *read_range(FILE *f, uint32_t off, size_t size)
{
    unsigned char *p = size && fseek(f, (long)off, SEEK_SET) == 0 ? malloc(size) : NULL;
    if (p && fread(p, 1, size, f) != size) { free(p); p = NULL; }
    return p;
}

enum NisClip { NIS_SCENE, NIS_FAILURE, NIS_THUNDER, NIS_CRASH_CAMERA };

/* This runs on the game thread. The archive is about 260 MB, so only the BIG4 directory
 * (bigf.h), the stream index and the one selected stream are read. */
static Speech *load_nis_clip(const char *root, const struct CueSelector *tuple, unsigned unit,
                             int *status, enum NisClip kind, unsigned take)
{
    enum { MAX_STREAM = 4 << 20, MAX_DIRECTORY = 1 << 20 };
    char path[1024];
    unsigned char head[16], *dir = NULL, *index = NULL, *stream = NULL;
    uint32_t idx_off = 0, idx_size = 0, big_off = 0, big_size = 0, offset = 0, stream_end = UINT32_MAX;
    Speech *clip = NULL;
    if (status) *status = SPEECH_NIS_ERROR;
    if (!root || snprintf(path, sizeof path, "%s/SDATA/sdat.viv", root) >= (int)sizeof path) return NULL;
    FILE *f = n2_data_fopen(path, "rb");
    if (!f) return NULL;
    long file_size = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
    if (fseek(f, 0, SEEK_SET) != 0) file_size = -1;
    uint32_t dir_size = file_size >= 0 && fread(head, 1, sizeof head, f) == sizeof head && !memcmp(head, "BIG4", 4)
                        ? be32(head+12) : 0;
    if (dir_size > 16 && dir_size <= MAX_DIRECTORY) dir = read_range(f, 0, dir_size);
    size_t at = 16, remaining = dir ? be32(head+8) : 0;
    for (; remaining && at + 8 < dir_size; remaining--) {
        const unsigned char *name = dir + at + 8, *end = memchr(name, 0, dir_size - at - 8);
        if (!end) break;
        if (!strcmp((const char *)name, NIS_BANK ".idx")) {
            if (idx_size) break;
            idx_off = be32(dir+at); idx_size = be32(dir+at+4);
        }
        if (!strcmp((const char *)name, NIS_BANK ".big")) {
            if (big_size) break;
            big_off = be32(dir+at); big_size = be32(dir+at+4);
        }
        at = (size_t)(end - dir) + 1;
    }
    if (!remaining && idx_size && idx_size <= MAX_DIRECTORY && big_size && idx_off >= dir_size && big_off >= dir_size &&
        (uint64_t)idx_off + idx_size <= (uint64_t)file_size && (uint64_t)big_off + big_size <= (uint64_t)file_size)
        index = read_range(f, idx_off, idx_size);
    int selected = -1;
    if (index) {
        if (kind == NIS_FAILURE) selected = blown_offset(index, idx_size, big_size, take, &offset, &stream_end);
        else if (kind == NIS_THUNDER)
            selected = soundfx_offset(index, idx_size, big_size, 2, 0, SPEECH_THUNDER_TAKES, take, &offset, &stream_end);
        else if (kind == NIS_CRASH_CAMERA)
            selected = soundfx_offset(index, idx_size, big_size, 1, 3, SPEECH_CRASH_TAKES, take, &offset, &stream_end);
        else if (status) selected = selector_offset_checked(tuple, unit, index, idx_size, &offset);
        else selected = selector_offset(tuple, unit, index, idx_size, &offset);
    }
    if (selected == 0 && status) *status = SPEECH_NIS_UNMAPPED;
    if (selected == 1 && offset < big_size && (uint64_t)big_off + offset <= UINT32_MAX) {
        size_t size = big_size - offset < MAX_STREAM ? big_size - offset : MAX_STREAM;
        if (stream_end - offset < size) size = stream_end - offset;
        if ((stream = read_range(f, big_off + offset, size))) {
            uint32_t rate = DEF_RATE;
            int16_t *pcm = NULL;
            int stereo = kind != NIS_FAILURE;
            uint32_t frames = decode_nis(stream, size, stereo, &rate, &pcm);
            clip = stereo ? speech_from_stereo(pcm, frames, rate, CUE_OUTPUT_RATE)
                          : speech_from_pcm(pcm, frames, rate, CUE_OUTPUT_RATE);
            if (clip && status) *status = SPEECH_NIS_LOADED;
        }
    }
    free(stream); free(index); free(dir);
    fclose(f);
    return clip;
}

Speech *speech_load_nis_checked(const char *root, uint16_t event, const unsigned char bits[3],
                                unsigned unit, int *status)
{
    if (status) *status = SPEECH_NIS_ERROR;
    if (!bits || !unit) return NULL;
    const struct CueSelector tuple = {1, event, {bits[0], bits[1], bits[2]}};
    return load_nis_clip(root, &tuple, unit, status, NIS_SCENE, 0);
}

Speech *speech_load_blown_engine(const char *root, unsigned take)
{
    return take < 4 ? load_nis_clip(root, NULL, 0, NULL, NIS_FAILURE, take) : NULL;
}

Speech *speech_load_thunder(const char *root, unsigned variant, unsigned take)
{
    if (variant != 0 || take >= SPEECH_THUNDER_TAKES) return NULL;
    return load_nis_clip(root, NULL, 0, NULL, NIS_THUNDER, take);
}

Speech *speech_load_crash_camera(const char *root, unsigned take)
{
    return take < SPEECH_CRASH_TAKES ? load_nis_clip(root, NULL, 0, NULL, NIS_CRASH_CAMERA, take) : NULL;
}

Speech *speech_load_nis(const char *root, uint16_t event, const unsigned char bits[3], unsigned unit)
{
    return speech_load_nis_checked(root,event,bits,unit,NULL);
}

Speech *speech_load_intro(const char *root, unsigned scene, unsigned camera, int race_mode_three)
{
    if (scene < 1 || scene > 28 || camera > 13) return NULL;
    const unsigned char bits[3] = {(unsigned char)(scene - 1),
        (unsigned char)(camera ? camera - 1 : 13), (unsigned char)(race_mode_three ? 2 : 0)};
    return speech_load_nis(root, 0x4023, bits, 2048u);
}

void speech_destroy(Speech *s)
{
    if (!s) return;
    if (s->mix) {
        sfx_stop_all(s->mix);      /* voices before the PCM they borrow */
        sfx_player_destroy(s->mix);
    }
    sfx_clip_free(&s->clip);
    for (int c = 0; c < 2; c++) {
        sfx_player_destroy(s->stereo_mix[c]); sfx_clip_free(&s->stereo_clip[c]);
    }
    free(s);
}

uint32_t speech_rate(const Speech *s) { return s ? s->rate : 0; }
uint32_t speech_samples(const Speech *s) { return s ? s->clip.frames : 0; }
size_t speech_bytes(const Speech *s) { return s ? (size_t)s->clip.frames * (s->stereo_mix[0] ? 6u : 2u) : 0; }

int speech_play(Speech *s, float volume)
{
    if (!s) return 0;
    if (!(volume >= 0.0f)) volume = 0.0f;              /* NaN and negatives -> silent */
    speech_stop(s);
    s->voice = sfx_play(s->mix, &s->clip, volume > 1.0f ? 1.0f : volume, 1.0f, 0);
    s->rendered_stereo = 0;
    for (int c = 0; c < 2; c++)
        s->stereo_voice[c] = sfx_play(s->stereo_mix[c], &s->stereo_clip[c], volume > 1.0f ? 1.0f : volume, 1.0f, 0);
    return s->voice;
}

void speech_stop(Speech *s)
{
    if (!s) return;
    sfx_stop(s->mix, s->voice);
    s->voice = 0;
    for (int c = 0; c < 2; c++) {
        sfx_stop(s->stereo_mix[c], s->stereo_voice[c]); s->stereo_voice[c] = 0;
    }
}

void speech_render(Speech *s, int16_t *out, int n)
{
    if (!s || !n) return;
    sfx_mix_s16(s->mix, out, n);
}

void speech_render_stereo(Speech *s, int16_t *out, int n)
{
    if (!s || n <= 0) return;
    int16_t channel[2][256];
    s->rendered_stereo = s->stereo_mix[0] != NULL;
    while (n > 0) {
        int count = n < 256 ? n : 256;
        memset(channel, 0, sizeof channel);
        if (s->rendered_stereo) {
            for (int c = 0; c < 2; c++) sfx_mix_s16(s->stereo_mix[c], channel[c], count);
        } else {
            sfx_mix_s16(s->mix, channel[0], count);
            memcpy(channel[1], channel[0], (size_t)count * sizeof channel[0][0]);
        }
        for (int i = 0; i < count; i++) for (int c = 0; c < 2; c++) {
            int v = out[2*i+c] + channel[c][i];
            out[2*i+c] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
        out += 2 * count; n -= count;
    }
}

int speech_voice(const Speech *s)
{
    if (!s || !s->voice) return 0;
    return s->rendered_stereo ? (sfx_active(s->stereo_mix[0], s->stereo_voice[0]) ? s->voice : 0) :
        (sfx_active(s->mix, s->voice) ? s->voice : 0);
}

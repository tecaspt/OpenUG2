/* SDATA stream decoding and career cue lookup. See docs/parity/CAREER-SPEECH.md. */
#include "speech.h"
#include "data_path.h"

#include "bigf.h"
#include "mtalk.h"
#include "sfx_play.h"
#include "sfx_bank.h"

#include <stdio.h>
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
        else if (tag == 0x82) *stereo = v == 2;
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

static int selector_offset(const struct CueSelector *selector, unsigned unit,
                           const unsigned char *idx, size_t size, uint32_t *offset)
{
    if (!idx || !offset ||
        size < 0x50 || le32(idx) != 1) return 0;
    uint32_t count = le32(idx + 4);
    if (count < 2 || count > (size - 0x50) / 16) return 0;

    size_t table_end = 0x50 + (size_t)count * 16;
    for (uint32_t i = 1; i < count; ++i) {
        const unsigned char *row = idx + 0x50 + (size_t)i * 16;
        size_t pos = le32(row);
        size_t len = le32(row - 4);
        uint32_t base = le32(row + 4);
        if (pos < table_end || pos > size || len > size - pos || len < 12) continue;
        const unsigned char *record = idx + pos;
        unsigned entries = record[5];
        if ((unsigned)(record[0] | record[1] << 8) != selector->event ||
            record[2] != 0xff || record[3] != 0xff || record[4] != 3 ||
            entries > (len - 12) / 5) continue;
        for (unsigned j = 0; j < entries; ++j) {
            const unsigned char *entry = record + 12 + j * 5;
            uint32_t relative = (uint32_t)(entry[0] << 8 | entry[1]) * unit;
            if (memcmp(entry + 2, selector->bits, sizeof selector->bits) == 0 &&
                relative <= UINT32_MAX - base) {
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

static uint32_t decode_nis(const unsigned char *d, size_t len, uint32_t *rate, int16_t **out)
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
        !pt_read(d, pos, 8, &codec, &declared, &stereo, rate) || codec || !stereo ||
        *rate != 32000 || !declared || declared > SPEECH_MAX_SAMPLES ||
        declared > len * (uint64_t)28 / 30) return 0;

    int16_t *pcm = malloc((size_t)declared * sizeof *pcm);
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
            if (size < 20) break;
            uint32_t frames = le32(packet + 8);
            uint32_t split = le32(packet + 16);
            uint32_t body_len = size - 20;
            if (le32(packet + 12) || split > body_len || frames > MAX_PACKET_FRAMES ||
                frames > declared - produced ||
                !sfx_xa_decode(&channels[0], packet + 20, split, left, frames) ||
                !sfx_xa_decode(&channels[1], packet + 20 + split, body_len - split, right, frames))
                break;
            for (uint32_t i = 0; i < frames; ++i)
                pcm[produced + i] = (int16_t)(((int)left[i] + right[i]) / 2);
            produced += frames;
        } else if (memcmp(packet, "SCCl", 4) != 0) {
            break;
        }
        pos += size;
    }
    free(pcm);
    return 0;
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
        uint32_t frames = nis ? decode_nis(data, len, &rate, &pcm) :
                                decode_stream(data, len, 0, &rate, &pcm);
        clips[cue] = speech_from_pcm(pcm, frames, rate, CUE_OUTPUT_RATE);
    }
    bigf_close(&viv);
}

/* Reads `size` bytes at `off`; NULL on any failure. */
static unsigned char *read_range(FILE *f, uint32_t off, size_t size)
{
    unsigned char *p = size && fseek(f, (long)off, SEEK_SET) == 0 ? malloc(size) : NULL;
    if (p && fread(p, 1, size, f) != size) { free(p); p = NULL; }
    return p;
}

/* This runs at race start on the game thread, and sdat.viv is about 260 MB, so only the BIG4 directory
 * (bigf.h), the stream index and the one selected stream are read. */
Speech *speech_load_intro(const char *root, unsigned scene, unsigned camera, int race_mode_three)
{
    enum { MAX_STREAM = 4 << 20, MAX_DIRECTORY = 1 << 20 };
    char path[1024];
    unsigned char head[16], *dir = NULL, *index = NULL, *stream = NULL;
    uint32_t idx_off = 0, idx_size = 0, big_off = 0, big_size = 0, offset = 0;
    Speech *clip = NULL;
    if (!root || snprintf(path, sizeof path, "%s/SDATA/sdat.viv", root) >= (int)sizeof path) return NULL;
    FILE *f = n2_data_fopen(path, "rb");
    if (!f) return NULL;
    uint32_t dir_size = fread(head, 1, sizeof head, f) == sizeof head && !memcmp(head, "BIG4", 4)
                        ? be32(head+12) : 0;
    if (dir_size > 16 && dir_size <= MAX_DIRECTORY) dir = read_range(f, 0, dir_size);
    for (size_t at = 16, n = dir ? be32(head+8) : 0; n && at + 8 < dir_size; n--) {
        const unsigned char *name = dir + at + 8, *end = memchr(name, 0, dir_size - at - 8);
        if (!end) break;
        if (!strcmp((const char *)name, NIS_BANK ".idx")) { idx_off = be32(dir+at); idx_size = be32(dir+at+4); }
        if (!strcmp((const char *)name, NIS_BANK ".big")) { big_off = be32(dir+at); big_size = be32(dir+at+4); }
        at = (size_t)(end - dir) + 1;
    }
    if (idx_size && idx_size <= MAX_DIRECTORY && big_size) index = read_range(f, idx_off, idx_size);
    if (index && speech_intro_offset(scene, camera, race_mode_three, index, idx_size, &offset) &&
        offset < big_size) {
        size_t size = big_size - offset < MAX_STREAM ? big_size - offset : MAX_STREAM;
        if ((stream = read_range(f, big_off + offset, size))) {
            uint32_t rate = DEF_RATE;
            int16_t *pcm = NULL;
            uint32_t frames = decode_nis(stream, size, &rate, &pcm);
            clip = speech_from_pcm(pcm, frames, rate, CUE_OUTPUT_RATE);
        }
    }
    free(stream); free(index); free(dir);
    fclose(f);
    return clip;
}

void speech_destroy(Speech *s)
{
    if (!s) return;
    if (s->mix) {
        sfx_stop_all(s->mix);      /* voices before the PCM they borrow */
        sfx_player_destroy(s->mix);
    }
    sfx_clip_free(&s->clip);
    free(s);
}

uint32_t speech_rate(const Speech *s) { return s ? s->rate : 0; }
uint32_t speech_samples(const Speech *s) { return s ? s->clip.frames : 0; }
size_t speech_bytes(const Speech *s) { return s ? (size_t)s->clip.frames * 2u : 0; }

int speech_play(Speech *s, float volume)
{
    if (!s) return 0;
    if (!(volume >= 0.0f)) volume = 0.0f;              /* NaN and negatives -> silent */
    speech_stop(s);
    s->voice = sfx_play(s->mix, &s->clip, volume > 1.0f ? 1.0f : volume, 1.0f, 0);
    return s->voice;
}

void speech_stop(Speech *s)
{
    if (!s) return;
    sfx_stop(s->mix, s->voice);
    s->voice = 0;
}

void speech_render(Speech *s, int16_t *out, int n)
{
    if (!s || !n) return;
    sfx_mix_s16(s->mix, out, n);
}

int speech_voice(const Speech *s)
{
    if (!s || !s->voice) return 0;
    return sfx_active(s->mix, s->voice) ? s->voice : 0;
}

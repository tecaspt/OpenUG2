/* Extract and decode an EA speech stream to 16-bit WAV. */
#include "bigf.h"
#include "mtalk.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#define EACS_HDR       8          /* fourcc + LE size that includes those 4 bytes */
#define SCDL_BODY_OFF  MTALK_SCDL_HDR
#define PCM_SLACK      4096       /* one frame's worth of headroom over the declared count */
#define SPEECH_ENTRY   "speech/UG2_Speech.big"
#define NIS_ENTRY      "speech/nisaudio.big"
#define DEF_RATE       22050u     /* PT carries no 0x84; matches src/audio.c's default */
#define CODEC_MICROTALK 0x16u
#define CODEC_EALAYER3  0x17u
#define NO_CODEC        0xffffffffu

static uint32_t le32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

/* Packs one synthetic SCDl packet (LE count, LE channel offset 0, `body_len` filler bytes) at `p`, which
 * needs room for MTALK_SCDL_HDR + body_len. `count` only has to be non-zero: the split is geometry,
 * so no packing assumption is baked into the fixture. */
static size_t synth_scdl(unsigned char *p, uint32_t count, size_t body_len)
{
    p[0] = (unsigned char)count; p[1] = (unsigned char)(count >> 8);
    p[2] = (unsigned char)(count >> 16); p[3] = (unsigned char)(count >> 24);
    memset(p + 4, 0, 4);
    if (body_len) memset(p + MTALK_SCDL_HDR, 0xa5, body_len);
    return MTALK_SCDL_HDR + body_len;
}

/* One EACS chunk: fourcc, LE size that counts these 4 bytes, then `body_len` bytes. Mirrors the
 * retail framing measured in docs/parity/M8-MUSIC-SPEECH.md, including the interleave being plain
 * concatenation with no padding between chunks. */
static size_t synth_chunk(unsigned char *p, const char *fc, uint32_t body_len)
{
    uint32_t sz = body_len + EACS_HDR;

    memcpy(p, fc, 4);
    p[4] = (unsigned char)sz; p[5] = (unsigned char)(sz >> 8);
    p[6] = (unsigned char)(sz >> 16); p[7] = (unsigned char)(sz >> 24);
    return EACS_HDR + body_len;
}

/* A SCHl chunk carrying 'PT' + two NULs and then one 14-byte TLV list (0xFD sub-header marker, two
 * 1-byte tags, one 0xFF-length tag, terminator), which is how retail lays it out. The PT bytes go in
 * after the 8-byte chunk header, because writing them first lets the header's fourcc walk over them.
 * Returns the chunk's total size. */
static size_t synth_schl_pt(unsigned char *p)
{
    static const unsigned char pt[] = "PT\0\0";
    static const unsigned char tlv[14] = {
        0xfd,                             /* sub-header marker: a tag with no length byte */
        0x82, 0x01, 0x02,                 /* channels = 2 */
        0x85, 0x01, 0x07,                 /* frame count = 7 */
        0xa0, 0xff, 0, 0, 0, 0x16,        /* codec2, 0xFF length => 4-byte BE value */
        0xff                              /* end of block */
    };
    size_t body = sizeof pt - 1 + sizeof tlv;

    synth_chunk(p, "SCHl", (uint32_t)body);
    memcpy(p + EACS_HDR, pt, sizeof pt - 1);
    memcpy(p + EACS_HDR + sizeof pt - 1, tlv, sizeof tlv);
    return EACS_HDR + body;
}

/* ------------------------------------------------------------------ PT header block */

typedef struct Pt {
    uint32_t rate, channels, frames, codec2, level;
    int have_rate;
} Pt;

/* Walks the PT TLV list at `p`. 0xFD is a sub-header marker that carries no length byte (treating it
 * as a length shifts every later tag one byte and the codec fields then read as absent); 0xFF/0xFE
 * end the list; a length of 0xFF means a 4-byte big-endian value follows. Returns the byte after the
 * terminator, or 0 on a malformed block. */
static size_t pt_parse(const unsigned char *d, size_t len, size_t p, Pt *pt)
{
    size_t q = p + 4;

    memset(pt, 0, sizeof *pt);
    pt->rate = DEF_RATE;
    pt->channels = 1;
    pt->level = 100;
    pt->codec2 = NO_CODEC;
    while (q < len) {
        unsigned tag = d[q];
        unsigned n;
        uint32_t v = 0;

        if (tag == 0xff || tag == 0xfe) return q + 1;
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
        switch (tag) {
        case 0x06: pt->level = v; break;
        case 0x82: pt->channels = v; break;
        case 0x84: pt->rate = v; pt->have_rate = 1; break;
        case 0x85: pt->frames = v; break;
        case 0xa0: pt->codec2 = v; break;
        default: break;
        }
    }
    return 0;
}

static const char *codec_name(uint32_t c)
{
    if (c == CODEC_MICROTALK) return "MicroTalk";
    if (c == CODEC_EALAYER3) return "EALayer3";
    if (c == NO_CODEC) return "absent";
    return "other";
}

/* ------------------------------------------------------------------ stream packets */

typedef struct Pkt {
    const unsigned char *payload;   /* starts at the SCDl header words */
    size_t payload_len;
    uint32_t frames;
    size_t body_len;
} Pkt;

/* Collects the SCDl payloads of stream `want` (counting SCHl sections from 0) into a malloc'd array
 * of *count packets. Each payload pointer points into `d`, which the caller owns. Returns the array
 * or NULL (empty stream on success returns NULL with *count 0); -1 in *count means `want` is past the
 * end of the entry. The whole stream is kept, not a window: the census is the evidence this tool
 * ships, and a window's tail is all short packets, which skews bits/sample badly. */
static Pkt *collect(const unsigned char *d, size_t len, int want, long *count)
{
    size_t pos = 0;
    int section = -1;
    long n = 0, cap = 0;
    Pkt *pk = NULL;
    int seen = 0;

    *count = -1;
    while (pos + EACS_HDR <= len) {
        uint32_t size = le32(d + pos + 4);
        const unsigned char *fc = d + pos;

        if (memcmp(fc, "\0\0\0\0", 4) == 0) { pos += 4; continue; }
        for (int k = 0; k < 4; k++)
            if (fc[k] < 32 || fc[k] > 126) break;
        if (size < EACS_HDR || pos + size > len) break;

        if (memcmp(fc, "SCHl", 4) == 0) {
            section++;
            if (section == want) seen = 1;
        } else if (memcmp(fc, "SCDl", 4) == 0 && section == want) {
            uint32_t frames;
            const unsigned char *body;
            size_t body_len;
            if (mtalk_scdl(d + pos + EACS_HDR, size - EACS_HDR, &frames, &body, &body_len)) {
                if (n == cap) {
                    Pkt *more;
                    cap = cap ? cap * 2 : 1024;
                    more = realloc(pk, (size_t)cap * sizeof *pk);
                    if (!more) { free(pk); return NULL; }
                    pk = more;
                }
                pk[n].payload = d + pos + EACS_HDR;
                pk[n].payload_len = size - EACS_HDR;
                pk[n].frames = frames;
                pk[n].body_len = body_len;
                n++;
            } else {
                /* Geometry is not contested, so a packet that will not split is worth printing
                 * rather than dropping quietly -- that is how the old half-count got in. */
                fprintf(stderr, "speech_wav: SCDl at +%zu does not split (size %u)\n", pos, size);
            }
        } else if (memcmp(fc, "SCEl", 4) == 0 && section == want) {
            break;
        }
        pos += size;
    }
    if (!seen && !n) { free(pk); return NULL; }
    *count = n;
    return pk;
}

/* First PT block of stream `want`, searched across the whole section rather than only at its first
 * body byte: the retail speech .big keeps PT at the head of SCHl, while nisaudio keeps it inside the
 * SCCl that follows (both are read by this tool, and audio_data_dump.c sees the same split). 0 if
 * `want` is past the end or carries no parsable PT. */
static int first_pt(const unsigned char *d, size_t len, int want, Pt *pt)
{
    size_t pos = 0;
    int section = -1;

    while (pos + EACS_HDR <= len) {
        uint32_t size = le32(d + pos + 4);
        if (memcmp(d + pos, "\0\0\0\0", 4) == 0) { pos += 4; continue; }
        if (size < EACS_HDR || pos + size > len) return 0;
        if (memcmp(d + pos, "SCHl", 4) == 0) {
            section++;
            if (section == want) {
                for (size_t k = pos + EACS_HDR; k + 4 <= pos + size; k++)
                    if (memcmp(d + k, "PT\0\0", 4) == 0 && pt_parse(d, len, k, pt)) return 1;
                return 0;
            }
        }
        pos += size;
    }
    return 0;
}

/* ------------------------------------------------------------------ census + WAV */

static void census(const Pkt *pk, long n)
{
    unsigned long long frames = 0, bytes = 0;
    size_t bmin = (size_t)-1, bmax = 0, mode_len = 0;
    int seen[4096];
    int nratios = 0, ndistinct = 0;
    long mode_ct = 0;
    long i;

    memset(seen, 0, sizeof seen);
    for (i = 0; i < n; i++) {
        double bps = pk[i].body_len * 8.0 / pk[i].frames;
        int key = (int)(bps * 8.0);              /* 0.125 bits/sample resolution */
        int c = 0;
        if (key < 0) key = 0;
        if (key > 4095) key = 4095;
        if (!seen[key]) nratios++;
        seen[key]++;
        frames += pk[i].frames;
        bytes += pk[i].body_len;
        if (pk[i].body_len < bmin) bmin = pk[i].body_len;
        if (pk[i].body_len > bmax) bmax = pk[i].body_len;
        for (long j = 0; j < i; j++) if (pk[j].body_len == pk[i].body_len) c++;
        if (!c) ndistinct++;
        if (c + 1 > mode_ct) { mode_ct = c + 1; mode_len = pk[i].body_len; }
    }
    printf("  packets                     %ld\n", n);
    printf("  declared samples            %llu  (= SUM of the SCDl count words)\n", frames);
    printf("  body bytes                  %llu\n", bytes);
    printf("  body length min/max         %zu / %zu bytes\n", bmin == (size_t)-1 ? 0 : bmin, bmax);
    printf("  whole-stream mean           %.2f bits/sample (%llu body bytes / %llu samples)\n",
           frames ? (double)bytes * 8.0 / (double)frames : 0.0, bytes, frames);
    if (n) {
        const Pkt *ref = NULL;
        for (long j = 0; j < n; j++)
            if (pk[j].body_len == mode_len) { ref = &pk[j]; break; }
        printf("  mode of body length         %zu bytes, %ld of %ld packets\n",
               mode_len, mode_ct, n);
        printf("  distinct body lengths       %d  -> variable bitrate\n", ndistinct);
        printf("  distinct bits/sample bins   %d  -> no constant a fixed-bit packing could use\n",
               nratios);
        if (ref)
            printf("  bits/sample at that mode    %.2f (%u samples declared in %zu body bytes,\n"
                   "                              %zu 4-byte words)\n",
                   mode_len * 8.0 / ref->frames, ref->frames, mode_len, mode_len / 4);
    }
}

static void report_unknown(const char *why, uint32_t codec2)
{
    printf("\nRESULT: no WAV written.\n");
    printf("  %s\n", why);
    printf("  Writing a WAV from a guessed packing is what produced the output this repository\n");
    printf("  documents as its cautionary case: it looked finished, passed its own tests, and was\n");
    printf("  92 %% RMS with 64 %% of samples clamped. codec2 = 0x%x (%s).\n",
           codec2, codec_name(codec2));
    printf("  See docs/parity/M8-MUSIC-SPEECH.md for the supported codec.\n");
}

static int mkdirs(const char *path)
{
    char tmp[512];
    size_t n = strlen(path);

    if (n == 0 || n >= sizeof tmp) return 0;
    memcpy(tmp, path, n + 1);
    for (size_t i = 1; i < n; i++) {
        if (tmp[i] != '/') continue;
        tmp[i] = '\0';
        if (mkdir(tmp, 0777) != 0 && errno != EEXIST) return 0;
        tmp[i] = '/';
    }
    if (mkdir(tmp, 0777) != 0 && errno != EEXIST) return 0;
    return 1;
}

static int write_wav(const char *path, uint32_t rate, uint32_t channels,
                     const int16_t *pcm, size_t samples)
{
    FILE *f = fopen(path, "wb");
    unsigned char h[44];
    uint32_t dlen = (uint32_t)(samples * 2u);
    uint32_t bps = rate * channels * 2u;
    int ok;

    if (!f) return 0;
    memcpy(h, "RIFF", 4);
    h[4] = (unsigned char)(36 + dlen); h[5] = (unsigned char)((36 + dlen) >> 8);
    h[6] = (unsigned char)((36 + dlen) >> 16); h[7] = (unsigned char)((36 + dlen) >> 24);
    memcpy(h + 8, "WAVEfmt ", 8);
    h[16] = 16; h[17] = 0; h[18] = 0; h[19] = 0;
    h[20] = 1; h[21] = 0;                       /* PCM */
    h[22] = (unsigned char)channels; h[23] = 0;
    h[24] = (unsigned char)rate; h[25] = (unsigned char)(rate >> 8);
    h[26] = (unsigned char)(rate >> 16); h[27] = (unsigned char)(rate >> 24);
    h[28] = (unsigned char)bps; h[29] = (unsigned char)(bps >> 8);
    h[30] = (unsigned char)(bps >> 16); h[31] = (unsigned char)(bps >> 24);
    h[32] = (unsigned char)(channels * 2u); h[33] = 0;
    h[34] = 16; h[35] = 0;
    memcpy(h + 36, "data", 4);
    h[40] = (unsigned char)dlen; h[41] = (unsigned char)(dlen >> 8);
    h[42] = (unsigned char)(dlen >> 16); h[43] = (unsigned char)(dlen >> 24);
    ok = fwrite(h, 1, sizeof h, f) == sizeof h &&
         (dlen == 0 || fwrite(pcm, 1, dlen, f) == dlen);
    if (fclose(f) != 0) ok = 0;
    return ok;
}

static void stats(const char *label, const int16_t *pcm, size_t samples, uint32_t channels, uint32_t rate)
{
    long peak = 0;
    double ss = 0;
    size_t rails = 0, i;

    if (!samples) { printf("  %s: (no samples)\n", label); return; }
    for (i = 0; i < samples; i++) {
        long v = pcm[i];
        if (v < 0) v = -v;
        if (v > peak) peak = v;
        ss += (double)pcm[i] * pcm[i];
        if (pcm[i] == 32767 || pcm[i] == -32768) rails++;
    }
    printf("  %s: samples %zu  duration %.3f s\n", label, samples,
           samples / (double)channels / rate);
    printf("  %s: peak %ld/32767  RMS %.1f  at-rails %.1f%%\n",
           label, peak, sqrt(ss / samples), 100.0 * rails / samples);
}

/* ------------------------------------------------------------------ self-test */

static int st_fails;

static void st_check(int ok, const char *what)
{
    printf("  %-58s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) st_fails++;
}

/* A synthetic in-memory stream, so the framing walk and the RIFF writer are covered even though the
 * fixture contains no game data. Run with --selftest. */
static int selftest(void)
{
    static unsigned char img[EACS_HDR * 4 + 3 * (MTALK_SCDL_HDR + 16) + 256];
    static int16_t pcm[64];
    size_t pos = 0;
    const char *tmp = getenv("TMPDIR");
    long count = -1;
    Pt pt;
    char path[256];
    FILE *f;
    unsigned char hdr[44];
    int16_t probe[4];
    uint32_t riff, dlen;

    printf("speech_wav selftest: synthetic EACS stream, no game data\n");

    /* PT block in the SCHl chunk, exactly as retail lays it out. */
    pos += synth_schl_pt(img + pos);

    pos += synth_chunk(img + pos, "SCDl", (uint32_t)synth_scdl(img + pos + EACS_HDR, 7, 16));
    pos += synth_chunk(img + pos, "SCDl", (uint32_t)synth_scdl(img + pos + EACS_HDR, 7, 12));
    pos += synth_chunk(img + pos, "SCEl", 0);

    st_check(first_pt(img, pos, 0, &pt), "reads the PT block of stream 0");
    st_check(pt.channels == 2, "  ...decoding the 1-byte channels tag");
    st_check(pt.frames == 7, "  ...decoding the frame-count tag");
    st_check(pt.codec2 == CODEC_MICROTALK, "  ...decoding the 4-byte codec2 tag");
    st_check(!pt.have_rate && pt.rate == DEF_RATE,
             "  ...reporting the rate as absent, not as a tag that is not there");
    st_check(!first_pt(img, pos, 3, &pt), "a stream index past the end has no PT block");

    {
        /* Differential: the two buffers differ by exactly one byte, the 0xFD sub-header marker. Read
         * as a length byte it consumes 0x82 as the tag and swallows 0x01 0x02 0x85 0x01, so the real
         * tags never line up. first_pt alone cannot show this -- it re-scans every byte offset and
         * would still find the codec tag by accident -- so the parse itself is probed here. */
        static unsigned char blk[4 + 14];
        const unsigned char tlv[14] = {
            0xfd, 0x82, 0x01, 0x02, 0x85, 0x01, 0x07, 0xa0, 0xff, 0, 0, 0, 0x16, 0xff
        };
        Pt a, b;
        size_t r;

        memcpy(blk, "PT\0\0", 4);
        memcpy(blk + 4, tlv, sizeof tlv);
        r = pt_parse(blk, sizeof blk, 0, &a);
        st_check(r != 0 && a.channels == 2 && a.frames == 7 && a.codec2 == CODEC_MICROTALK,
                 "a PT block parses with 0xFD as a marker that carries no length");
        blk[4] = 0x82;                              /* now it looks length-prefixed */
        r = pt_parse(blk, sizeof blk, 0, &b);
        st_check(r == 0 || b.frames != 7 || b.channels != 2,
                 "  ...read as a length byte the same block shifts and loses those tags");
    }

    {
        Pkt *got = collect(img, pos, 0, &count);

        st_check(count == 2, "collects both SCDl packets and stops at SCEl");
        st_check(got && got[0].frames == 7 && got[0].body_len == 16,
                 "  ...with the first packet's geometry intact");
        st_check(got && got[1].body_len == 12, "  ...and the second packet's shorter body");
        free(got);
    }
    count = -1;
    {
        Pkt *got = collect(img, pos, 5, &count);

        st_check(got == NULL && count == -1, "a stream index past the end is refused, not empty");
        free(got);
    }

    for (int i = 0; i < 4; i++) pcm[i] = (int16_t)(i * 1000 - 1500);
    snprintf(path, sizeof path, "%s/speech_wav_selftest.wav", tmp && *tmp ? tmp : ".");
    st_check(write_wav(path, 22050, 1, pcm, 4), "writes a WAV");
    f = fopen(path, "rb");
    st_check(f != NULL, "  ...which can be read back");
    if (f) {
        size_t rd = fread(hdr, 1, sizeof hdr, f);
        riff = le32(hdr + 4);
        dlen = le32(hdr + 40);
        st_check(rd == sizeof hdr && fread(probe, 1, sizeof probe, f) == sizeof probe,
                 "  ...far enough to check header and samples");
        st_check(memcmp(hdr, "RIFF", 4) == 0 && memcmp(hdr + 8, "WAVEfmt ", 8) == 0 &&
                 memcmp(hdr + 36, "data", 4) == 0, "  ...with the RIFF/WAVE/fmt/data markers");
        st_check(riff == 36 + dlen && dlen == 8, "  ...with sizes that count the 8 header bytes");
        st_check(hdr[20] == 1 && hdr[34] == 16 && hdr[22] == 1,
                 "  ...declared PCM 16-bit mono");
        st_check(le32(hdr + 24) == 22050 && le32(hdr + 28) == 22050 * 2,
                 "  ...with byte rate = rate * channels * 2");
        st_check(probe[0] == -1500 && probe[3] == 1500, "  ...and the samples verbatim");
        fclose(f);
        remove(path);
    }

    printf("speech_wav selftest: %d failure(s)\n", st_fails);
    return st_fails != 0;
}

/* ------------------------------------------------------------------ main */

static unsigned char *load_entry(const char *viv_path, const char *entry, size_t *out_len)
{
    Bigf a;
    int idx;
    unsigned char *buf;

    if (!bigf_open_file(&a, viv_path)) {
        fprintf(stderr, "speech_wav: %s: %s\n", viv_path, a.error);
        return NULL;
    }
    idx = bigf_find(&a, entry);
    if (idx < 0) {
        fprintf(stderr, "speech_wav: %s is not in %s\n", entry, viv_path);
        bigf_close(&a);
        return NULL;
    }
    buf = malloc(a.entries[idx].size);
    if (!buf) { bigf_close(&a); return NULL; }
    if ((size_t)bigf_read_entry(&a, idx, buf, a.entries[idx].size) != a.entries[idx].size) {
        fprintf(stderr, "speech_wav: short read of %s\n", entry);
        free(buf); bigf_close(&a);
        return NULL;
    }
    *out_len = a.entries[idx].size;
    bigf_close(&a);
    return buf;
}

int main(int argc, char **argv)
{
    const char *path, *outdir = ".", *entry = SPEECH_ENTRY;
    char out_path[512];
    int want;
    unsigned char *img = NULL;
    size_t img_len = 0;
    Pkt *pk;
    int16_t *pcm = NULL;
    long n = 0;
    Pt pt;
    size_t produced = 0;
    long i;
    MtalkDecoder decoder;

    if (argc == 2 && strcmp(argv[1], "--selftest") == 0) return selftest();

    if (argc < 3) {
        fprintf(stderr, "usage: %s VIVFILE STREAM [-o OUTDIR] [--nis]\n", argv[0]);
        fprintf(stderr, "       %s --selftest\n", argv[0]);
        return 2;
    }
    path = argv[1];
    want = atoi(argv[2]);
    for (int k = 3; k < argc; k++) {
        if (strcmp(argv[k], "-o") == 0 && k + 1 < argc) { outdir = argv[++k]; continue; }
        if (strcmp(argv[k], "--nis") == 0) { entry = NIS_ENTRY; continue; }
        fprintf(stderr, "speech_wav: unknown argument '%s'\n", argv[k]);
        return 2;
    }
    if (want < 0) { fprintf(stderr, "speech_wav: STREAM must be >= 0\n"); return 2; }

    img = load_entry(path, entry, &img_len);
    if (!img) return 2;

    printf("speech_wav: %s stream %d\n", path, want);
    if (!first_pt(img, img_len, want, &pt)) {
        fprintf(stderr, "speech_wav: stream %d not found in %s, or its PT block will not parse\n",
                want, entry);
        free(img);
        return 2;
    }
    printf("  PT: rate %u Hz%s, channels %u, declared frames %u, codec2 0x%x (%s)\n",
           pt.rate, pt.have_rate ? "" : " [assumed: PT carries no rate tag]",
           pt.channels, pt.frames, pt.codec2, codec_name(pt.codec2));

    pk = collect(img, img_len, want, &n);
    if (n < 0) {
        fprintf(stderr, "speech_wav: stream %d is past the end of %s\n", want, entry);
        free(img);
        return 2;
    }
    printf("\nFrame census for stream %d\n", want);
    census(pk, n);

    if (pt.codec2 != CODEC_MICROTALK) {
        char why[256];
        snprintf(why, sizeof why,
                 "This stream's codec id is 0x%x (%s), not MicroTalk, and this tool has no decoder"
                 " for it.",
                 pt.codec2, codec_name(pt.codec2));
        report_unknown(why, pt.codec2);
        free(pk); free(img);
        return 1;
    }

    printf("\nDecode attempt\n");
    if (pt.channels != 1 || !pt.frames) {
        fprintf(stderr, "speech_wav: unsupported channel count or missing sample count\n");
        free(pk); free(img); return 1;
    }
    pcm = malloc((size_t)pt.frames * sizeof *pcm);
    if (!pcm) { free(pk); free(img); return 2; }
    mtalk_init(&decoder);
    for (i = 0; i < n; i++) {
        if (pk[i].frames > pt.frames - produced ||
            !mtalk_decode(&decoder, pk[i].payload + 9, pk[i].payload_len - 9,
                          pcm + produced, pk[i].frames)) {
            fprintf(stderr, "speech_wav: invalid or truncated packet %ld\n", i);
            free(pcm); free(pk); free(img); return 1;
        }
        produced += pk[i].frames;
    }
    if (produced != pt.frames) {
        fprintf(stderr, "speech_wav: packet sample total does not match PT\n");
        free(pcm); free(pk); free(img); return 1;
    }

    if (!mkdirs(outdir)) {
        fprintf(stderr, "speech_wav: cannot create %s\n", outdir);
        free(pcm); free(pk); free(img);
        return 2;
    }
    snprintf(out_path, sizeof out_path, "%s/speech_%03d.wav", outdir, want);
    if (!write_wav(out_path, pt.rate, pt.channels, pcm, produced)) {
        fprintf(stderr, "speech_wav: cannot write %s\n", out_path);
        free(pcm); free(pk); free(img);
        return 2;
    }
    printf("  wrote %s\n", out_path);
    stats("wav", pcm, produced, pt.channels, pt.rate);
    free(pcm); free(pk); free(img);
    return 0;
}

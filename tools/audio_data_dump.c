/* audio_data_dump.c — dump the structure of the retail audio containers: no decoding to lossy
 * formats, no game data written anywhere except the WAV excerpts under an output dir you pass.
 *
 *   ./build/audio_data_dump VIVFILE [--wav DIR] [-v]
 *
 * Prints the BIG4 entry listing, then walks every audio container END TO END and reports, per
 * container, the number of streams, the total duration, and the bytes accounted for against the
 * entry size (coverage). Then the .csi/.evt/.idx tables. With --wav it also reports what one stream
 * would decode to; no decoder is shipped, so no WAV is written (see docs/parity/M8-MUSIC-SPEECH.md).
 *
 * The walk covers three kinds of region, and the accounting below is what makes the coverage number
 * meaningful: an entry is only "fully read" when every byte is claimed by exactly one of them.
 *   - EACS sections (SCHl / SCCl / SCDl / SCEl), strided by their LE size word.
 *   - Zero padding between regions, claimed 4 bytes at a time.
 *   - In-band non-audio assets (HrIn ... HrSz), which ride between sections inside the .big files.
 * An earlier revision stopped at the first of those three and reported 8.8 % of the bytes and
 * 13.4 s of speech; the census figures that came from that walk are wrong by an order of magnitude.
 *
 * Clean-room facts and every [observed]/[inferred] claim are in docs/parity/M8-MUSIC-SPEECH.md.
 */
#include "bigf.h"
#include "mtalk.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EACS_HDR    8            /* fourcc + LE size that includes those 4 bytes */
#define PT_HDR      4            /* 'PT' + two NULs */
#define DEF_RATE    22050u       /* PT tag 0x84 absent; matches src/audio.c's own default */
#define NO_CODEC    0xffffffffu  /* sentinel: PT carried no tag 0xa0, which is not codec 0 */
#define NO_ID       0xffffffffu  /* sentinel: the block carried no codec-id / version tag at all */
#define NO_BPS      0xffffffffu  /* sentinel: the block carried no tag 0x92 */
#define NO_PT_OFF   (~(size_t)0) /* sentinel: no PT block found -- never 0, because a real block sits
                                 * at offset 0 of an entry, so 0 must not double as "not found". */
#define MAX_STREAMS 4096         /* per-container cap on the per-stream table printed */
#define MAX_ASSETS  64           /* per-container cap on recorded in-band HrIn offsets */
#define HR_HDR      8            /* 'HrIn' + the word that holds the record count at +4 */
#define HRZ_HDR     8            /* 'HrSz' + its BE body length at +4 */

/* ------------------------------------------------------------------ little helpers */

static uint32_t le32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static const char *ext_of(const char *path)
{
    const char *dot = strrchr(path, '.');
    return dot ? dot + 1 : "";
}

static double pct(unsigned long long part, size_t whole)
{
    return whole ? 100.0 * (double)part / (double)whole : 0.0;
}

/* ------------------------------------------------------------------ PT header block */

/* Every tag this reader knows, so a report can answer "absent" about one instead of inventing a
 * value for it. Indices into this table are what Pt.seen bit masks and what pt_items() fills. */
#define PT_TAGS 10
static const unsigned char PT_TAG_IDS[PT_TAGS] = {
    0x06, 0x80, 0x82, 0x83, 0x84, 0x85, 0x88, 0x92, 0x93, 0xa0
};

/* Index of a tag in PT_TAG_IDS, or -1 when this reader does not know it. pt_tag_idx() answers
 * "which slot" and PT_BIT() turns that slot into the bit that indexes Pt.seen -- the two must not be
 * used for each other. An early cut of this change called pt_tag_idx() the bit and used its result to
 * index a PT_TAGS-sized array, which read 512 elements past the end for tag 0xa0 and printed
 * whatever stack garbage was there as a codec id. */
static int pt_tag_idx(unsigned tag)
{
    for (int k = 0; k < PT_TAGS; k++) if (PT_TAG_IDS[k] == tag) return k;
    return -1;
}

#define PT_BIT(tag) (1u << pt_tag_idx(tag))

typedef struct Pt {
    uint32_t rate, channels, frames, codec1, data_off, level;
    uint32_t codec2;                    /* NO_ID when the block carried no tag 0xa0 */
    uint32_t version, bytes_per_sample, bits_per_sample;   /* NO_ID / NO_BPS when absent */
    uint32_t seen;                      /* bit k set when tag PT_TAG_IDS[k] was present */
    int      have_frames, have_rate;
} Pt;

/* One item of a PT TLV list. */
typedef struct PtItem {
    unsigned tag;
    uint32_t value;                     /* the value bytes, big-endian */
    unsigned char raw[4];
    unsigned raw_len;
    int terminate;                      /* 0xFF / 0xFE: the list ends here */
    int subhdr;                         /* 0xFD: a sub-header marker, which carries no length */
} PtItem;

/* Reads one item, advancing *q past it. tag 0xFD carries no length byte -- treating it as a length
 * shifts every later tag by one and the codec fields then read as absent, which is what produced an
 * earlier "codec-less streams" census. 0xFF ends the list; 0xFE ends it after a 4-byte big-endian
 * value. Both readings come from the public EA format notes linked in
 * docs/parity/M8-MUSIC-SPEECH.md; pt_items() reports whether a real block stops on each of them. */
static int pt_item(const unsigned char *d, size_t len, size_t *q, PtItem *it)
{
    size_t p = *q;
    unsigned vlen;

    memset(it, 0, sizeof *it);
    if (p >= len) return 0;
    it->tag = d[p++];
    if (it->tag == 0xfd) { it->subhdr = 1; *q = p; return 1; }
    if (it->tag == 0xff) { it->terminate = 1; *q = p; return 1; }
    if (it->tag == 0xfe) {
        it->terminate = 1;
        if (p + 4 > len) return 0;
        it->value = be32(d + p);
        *q = p + 4;
        return 1;
    }
    if (p >= len) return 0;
    vlen = d[p++];
    if (vlen > 4 || p + vlen > len) return 0;
    it->raw_len = vlen;
    for (unsigned k = 0; k < vlen; k++) {
        it->raw[k] = d[p + k];
        it->value = (it->value << 8) | d[p + k];
    }
    *q = p + vlen;
    return 1;
}

/* Walks a whole block with pt_item(). known[k] says whether tag PT_TAG_IDS[k] is present and vals[k]
 * is the value it carried, so "absent" and "present with value 0" are different answers -- which is
 * the exact distinction the container's PCM-vs-nothing claim turns on. EVERY reader of a PT block
 * goes through here (the census, the per-stream fields, the verbatim print, the self-check) because
 * an intermediate revision of this file had one reader stop at 0xFF and another read 0xFF as a
 * 4-byte escape, and the two disagreed about whether tag 0x83 existed at all. Returns 0 when the
 * block is malformed or its list never terminates; *clean_stop reports the terminator reached. */
static int pt_items(const unsigned char *d, size_t len, size_t p, int *known, uint32_t *vals,
                    int *clean_stop)
{
    size_t q = p + PT_HDR;
    PtItem it;

    for (int k = 0; k < PT_TAGS; k++) { known[k] = 0; vals[k] = 0; }
    if (clean_stop) *clean_stop = 0;
    if (p + PT_HDR > len || memcmp(d + p, "PT\0\0", PT_HDR) != 0) return 0;

    while (q < len) {
        if (!pt_item(d, len, &q, &it)) return 0;
        if (it.terminate) { if (clean_stop) *clean_stop = 1; return 1; }
        if (it.subhdr) continue;
        for (int k = 0; k < PT_TAGS; k++)
            if (PT_TAG_IDS[k] == it.tag) { known[k] = 1; vals[k] = it.value; }
    }
    return 0;
}

/* pt_items() into a Pt. Absent tags keep their NO_* sentinel rather than the 0 that memset leaves. */
static int pt_parse(const unsigned char *d, size_t len, size_t p, Pt *pt)
{
    int known[PT_TAGS];
    uint32_t vals[PT_TAGS];

    memset(pt, 0, sizeof *pt);
    pt->rate = DEF_RATE;
    pt->channels = 1;
    pt->level = 100;
    pt->codec2 = NO_ID;
    pt->codec1 = NO_ID;
    pt->version = NO_ID;
    pt->bytes_per_sample = NO_BPS;
    if (!pt_items(d, len, p, known, vals, 0)) return 0;

    for (int k = 0; k < PT_TAGS; k++) {
        if (!known[k]) continue;
        pt->seen |= 1u << k;
        switch (PT_TAG_IDS[k]) {
            case 0x06: pt->level            = vals[k]; break;
            case 0x80: pt->version          = vals[k]; break;
            case 0x82: pt->channels         = vals[k]; break;
            case 0x83: pt->codec1           = vals[k]; break;
            case 0x84: pt->rate             = vals[k]; pt->have_rate = 1; break;
            case 0x85: pt->frames           = vals[k]; pt->have_frames = 1; break;
            case 0x88: pt->data_off         = vals[k]; break;
            case 0x92: pt->bytes_per_sample = vals[k]; break;
            case 0x93: pt->bits_per_sample  = vals[k]; break;
            case 0xa0: pt->codec2           = vals[k]; break;
            default: break;
        }
    }
    return 1;
}

/* Prints a block's TLV list verbatim through the same pt_item() reader the census uses, and names
 * the terminator it stopped on -- which byte ends a list is itself one of the facts this format has
 * been misread on. -v shows this for the first stream, -vv for every stream the table lists;
 * `lead` starts the block on a fresh line for the prose report and inline in the table. */
static void pt_print_raw(const unsigned char *d, size_t len, size_t p, const char *lead)
{
    size_t q = p + PT_HDR;
    PtItem it;

    int clean = 0;

    printf("%s      PT @0x%zx:", lead, p);
    /* The four bytes after the "PT\0\0" signature are the first TLV to this reader; one other
       published reader calls the same words a u16 platform id, so that reading prints next to the
       tag list rather than being silently picked. It is not a separate field: here the words are
       06 01 65 fd, i.e. tag 0x06 len 1 value 101 and the 0xFD sub-header marker. */
    if (q + 4 <= len)
        printf(" first-tlv=%02x%02x%02x%02x (same 4 bytes as u16le=%u, the 'platform' reading)",
               d[q], d[q + 1], d[q + 2], d[q + 3], (unsigned)(d[q] | (d[q + 1] << 8)));
    printf("\n        tags:");
    while (q < len) {
        if (!pt_item(d, len, &q, &it)) { printf("  <malformed>\n"); return; }
        if (it.terminate) { printf("  end=0x%02x\n", it.tag); clean = 1; break; }
        if (it.subhdr) { printf("  fd(subhdr)"); continue; }
        printf("  %02x:", it.tag);
        for (unsigned k = 0; k < it.raw_len; k++) printf("%02x", it.raw[k]);
    }
    if (!clean) printf("  <no terminator before end of entry>\n");
}

/* The two PT codec slots are DIFFERENT enumerations and the same number means different things in
 * each, so they are tabled apart. Values are the published EA defines quoted in
 * docs/parity/M8-MUSIC-SPEECH.md; two anchors pin this table to our own bytes -- tag 0xa0 = 22
 * (= 0x16, MicroTalk) on the speech container, which this project decodes, and tag 0xa0 = 23
 * (= 0x17, EALayer3) on the music container. An id the table does not name prints as its number with
 * a question mark, never as a name the file did not earn. */
static const char *codec2_name(uint32_t c)
{
    switch (c) {
        case 0x00: return "s16le-interleaved";
        case 0x01: return "s16be-interleaved";
        case 0x02: return "s8-interleaved";
        case 0x03: return "EA-XA-stereo";
        case 0x04: return "MicroTalk-10to1";
        case 0x05: return "PS-ADPCM";
        case 0x06: return "Nintendo-ADPCM";
        case 0x07: return "s16be-split";
        case 0x08: return "s16le-split";
        case 0x09: return "s8-split";
        case 0x0a: return "EA-XA-mono";
        case 0x0d: return "DVI-IMA";
        case 0x0f: return "MPEG-Layer2";
        case 0x10: return "MPEG-Layer3";
        case 0x12: return "GameCube-ADPCM";
        case 0x14: return "XBOX-ADPCM";
        case 0x16: return "MicroTalk-5to1";
        case 0x17: return "EALayer3";
        case 0x1a: return "ATRAC3";
        case 0x1b: return "ATRAC3plus";
        default: return "?";
    }
}

/* codec1 is the older slot ("used early revisions", per the published notes) and its numbering is
 * unrelated to codec2's: 0 is PCM here too, but EA-XA is 0x07 rather than the other slot's 0x0a, and
 * MicroTalk is 0x09 rather than 0x16. Reading a codec1 value through the codec2 table -- or the other
 * way round -- silently names the wrong codec, so callers must say which slot they mean. */
static const char *codec1_name(uint32_t c)
{
    switch (c) {
        case 0x00: return "PCM";
        case 0x02: return "DVI-IMA";
        case 0x05: return "Nintendo-ADPCM";
        case 0x06: return "PS-ADPCM";
        case 0x07: return "EA-XA";
        case 0x09: return "MicroTalk-10to1";
        default: return "?";
    }
}

static const char *codec_name(unsigned tag, uint32_t c)
{
    return tag == 0x83 ? codec1_name(c) : codec2_name(c);
}

/* The per-stream header fields print for the first three streams; -v prints them for every stream
 * the table lists. File-scope so report_big()'s signature and its call sites stay untouched. */
static int pt_verbosity;

/* ------------------------------------------------------------------ one stream (SCHl .. SCEl) */

typedef struct Stream {
    size_t      at, end;                /* [at, end) covers SCHl through SCEl inclusive */
    uint32_t    frames, rate, channels, codec2, level;
    uint32_t    codec1, version, data_off, bytes_per_sample, bits_per_sample;
    uint32_t    pt_seen;                /* Pt.seen of the block this stream was read from */
    size_t      pt_at;                  /* NO_PT_OFF, or where that block actually sits */
    int         pt_in_schl;             /* 0 when it sits in the SCCl that follows instead */
    int         have_frames, have_rate, have_codec;
    uint32_t    packets;
    unsigned long long body_bytes;      /* SCDl frame bodies in this stream */
    int         pt_broken;
} Stream;

typedef struct Eacs {
    int      n_streams, pt_broken, asset_regions, asset_recovered, unparsable;
    int      at_eof;                        /* 1 when the walk consumed the whole entry */
    size_t   asset_bytes, zero_bytes, eacs_bytes, tail_bytes;
    uint32_t stream_frames;             /* SUM of the per-stream PT 0x85 frame counts */
    uint32_t codecs_seen, chans_seen, rates[8];
    uint32_t codec1s_seen, versions_seen, bps_seen;   /* censuses of tags 0x83, 0x80, 0x92 */
    int      n_rates, codec_absent, codec1_absent, version_absent, bps_absent;
    uint32_t pt_streams, pt_in_schl, pt_in_sccl;     /* stream counts, not offsets: pt_in_schl and
                                                      * pt_in_sccl split pt_streams, so a stream that
                                                      * carries no block shows up in neither and the
                                                      * "none" count is n_streams minus the total */
    uint32_t pt_raw83, pt_raw80, pt_rawa0;           /* censuses re-derived from the verbatim walk */
    int      pt_raw83_abs, pt_raw80_abs, pt_rawa0_abs, pt_raw_blocks, pt_raw_malformed;
    Stream   st[MAX_STREAMS];
    unsigned int unit_hist[MTALK_HIST_BINS];
    unsigned long unit_total, unit_frames;
    Stream   first;
    /* Entry-relative offset of every in-band HrIn the walk crossed. report_idx() checks its rows
     * against this list, so an asset row can only be claimed where HrIn really is. */
    size_t   asset_at[MAX_ASSETS];
    uint32_t asset_len[MAX_ASSETS];     /* 0 when the block ran to the end of the entry */
    int      n_assets;
    /* Audio packet census. The frame count of a *stream* is only meaningful if every packet in it
     * declares frames, so the zero-frame and zero-body cases are counted rather than folded in. */
    uint32_t pk_total, pk_zero_frames, pk_zero_body, pk_aligned;
    uint32_t pk_frames, pk_size_min, pk_size_max;
    unsigned long long pk_body;
    unsigned int pk_hist[16];
} Eacs;

/* Re-reads every stream's block through pt_items() and censuses the codec-id slots there, so the
 * per-container tag lines are not backed only by the walk that also fills them. report_big() prints
 * both side by side; a disagreement between the two is printed as one. */
static void pt_recensus(const unsigned char *d, size_t len, const Eacs *e)
{
    Eacs *w = (Eacs *)e;            /* only the census counters below are written */

    w->pt_raw83 = w->pt_raw80 = w->pt_rawa0 = 0;
    w->pt_raw83_abs = w->pt_raw80_abs = w->pt_rawa0_abs = 0;
    w->pt_raw_blocks = w->pt_raw_malformed = 0;
    for (int i = 0; i < e->n_streams; i++) {
        int known[PT_TAGS];
        uint32_t vals[PT_TAGS];
        const Stream *s = &e->st[i];

        if (s->pt_at == NO_PT_OFF) continue;
        if (!pt_items(d, len, s->pt_at, known, vals, 0)) { w->pt_raw_malformed++; continue; }
        w->pt_raw_blocks++;
        /* `known` is the whole authority on presence here. vals[] is zero for a tag the block does
         * not carry, and `0 & 31` is 0 -- the PCM id -- so OR-ing it in on the strength of a stale
         * field would invent a PCM stream out of a tag that is absent. The doc warns about exactly
         * that conflation; a first cut of this line did it, printing "0xa0 = 8" for nisaudio. */
        for (unsigned t = 0; t < 3; t++) {
            unsigned tag = t == 0 ? 0x83u : t == 1 ? 0x80u : 0xa0u;
            int k = pt_tag_idx(tag);
            uint32_t *dst = t == 0 ? &w->pt_raw83 : t == 1 ? &w->pt_raw80 : &w->pt_rawa0;
            int *absent = t == 0 ? &w->pt_raw83_abs : t == 1 ? &w->pt_raw80_abs : &w->pt_rawa0_abs;

            if (k < 0) continue;
            if (known[k] && vals[k] < 32) *dst |= 1u << vals[k];
            else if (!known[k]) *absent = 1;
        }
    }
}
/* One printed field of a stream, addressed by tag -- the self-check compares the verbatim walk with
 * the parsed stream field by field instead of trusting either. */
static uint32_t pt_field(const Stream *s, unsigned tag)
{
    switch (tag) {
        case 0x06: return s->level;
        case 0x80: return s->version == NO_ID ? 0 : s->version;
        case 0x82: return s->channels;
        case 0x83: return s->codec1 == NO_ID ? 0 : s->codec1;
        case 0x84: return s->rate;
        case 0x85: return s->frames;
        case 0x88: return s->data_off;
        case 0x92: return s->bytes_per_sample == NO_BPS ? 0 : s->bytes_per_sample;
        case 0x93: return s->bits_per_sample;
        case 0xa0: return s->codec2 == NO_ID ? 0 : s->codec2;
        default: return 0;
    }
}
/* Prints a stream's header fields. A tag the block does not carry prints as `absent`; an id the
 * public tables do not name prints as its number with a question mark. Neither is ever rendered as
 * 0, and 0 is never rendered as PCM unless the block really carries an id of 0. */
static void codec_attrs(const Stream *s)
{
    printf("0x80=%s", (s->pt_seen & PT_BIT(0x80)) ? "" : "absent");
    if (s->pt_seen & PT_BIT(0x80)) printf("%u", s->version);
    printf(" 0x83=%s", (s->pt_seen & PT_BIT(0x83)) ? "" : "absent");
    if (s->pt_seen & PT_BIT(0x83)) printf("%u/0x%02x/%s", s->codec1, s->codec1, codec_name(0x83, s->codec1));
    printf(" 0xa0=%s", (s->pt_seen & PT_BIT(0xa0)) ? "" : "absent");
    if (s->pt_seen & PT_BIT(0xa0)) printf("%u/0x%02x/%s", s->codec2, s->codec2, codec_name(0xa0, s->codec2));
    printf(" 0x92=%s", (s->pt_seen & PT_BIT(0x92)) ? "" : "absent");
    if (s->pt_seen & PT_BIT(0x92)) printf("%u", s->bytes_per_sample);
    printf(" 0x88=%s", (s->pt_seen & PT_BIT(0x88)) ? "" : "absent");
    if (s->pt_seen & PT_BIT(0x88)) printf("%u", s->data_off);
}


static void note_rate(Eacs *e, uint32_t r)
{
    for (int k = 0; k < e->n_rates; k++) if (e->rates[k] == r) return;
    if (e->n_rates < (int)(sizeof e->rates / sizeof e->rates[0])) e->rates[e->n_rates++] = r;
}

/* Records one stream's PT facts on the stream and in the container's censuses. */
static void pt_apply(Eacs *e, Stream *s, const Pt *pt, size_t pt_at, int in_schl)
{
    s->frames = pt->frames; s->rate = pt->rate; s->channels = pt->channels;
    s->level = pt->level; s->codec2 = pt->codec2;
    s->codec1 = pt->codec1; s->version = pt->version; s->data_off = pt->data_off;
    s->bytes_per_sample = pt->bytes_per_sample; s->bits_per_sample = pt->bits_per_sample;
    s->pt_seen = pt->seen; s->pt_at = pt_at; s->pt_in_schl = in_schl;
    s->have_frames = pt->have_frames; s->have_rate = pt->have_rate;
    s->have_codec = pt->codec2 != NO_ID;
    if (pt->codec2 == NO_ID) e->codec_absent = 1;
    else if (pt->codec2 < 32) e->codecs_seen |= 1u << pt->codec2;
    if (pt->channels < 32) e->chans_seen |= 1u << pt->channels;
    note_rate(e, pt->rate);
    if (pt->have_frames) e->stream_frames += pt->frames;
    for (unsigned t = 0; t < 3; t++) {
        unsigned tag = t == 0 ? 0x83u : t == 1 ? 0x80u : 0x92u;
        uint32_t v = t == 0 ? pt->codec1 : t == 1 ? pt->version : pt->bytes_per_sample;
        uint32_t *mask = t == 0 ? &e->codec1s_seen : t == 1 ? &e->versions_seen : &e->bps_seen;
        int *absent = t == 0 ? &e->codec1_absent : t == 1 ? &e->version_absent : &e->bps_absent;

        if (!(pt->seen & PT_BIT(tag))) *absent = 1;
        else if (v < 32) *mask |= 1u << v;
    }
    e->pt_streams++;
    if (in_schl) e->pt_in_schl++; else e->pt_in_sccl++;
}

/* Finds a stream's PT block inside ONE header region: a SCHl body, or the SCCl that follows it. A
 * search allowed to run past the header regions is not safe here -- the last SCHl of an entry has no
 * closing SCEl, so its span reaches EOF and the next `PT\0\0` such a scan meets is four bytes of
 * compressed audio. That is how an intermediate revision of this lookup reported a phantom
 * `0x83 = 0` for nisaudio while its own verbatim TLV line showed the tag is absent. */
static size_t region_pt(const unsigned char *d, size_t len, size_t at, size_t end)
{
    for (size_t p = at + EACS_HDR; p + PT_HDR <= end && p + PT_HDR <= len; p += 4)
        if (memcmp(d + p, "PT\0\0", PT_HDR) == 0) return p;
    return 0;
}

static double stream_dur(const Stream *s)
{
    return (s->have_frames && s->rate) ? (double)s->frames / (double)s->rate : 0.0;
}

/* ------------------------------------------------------------------ end-to-end walk */

/* An in-band asset header. [observed] on all 18 blocks in the two .big entries:
 *   +4            record count (8-byte records follow the 8-byte header)
 *   +8 + count*8  is the last byte the record array can need; the block pads to a 0x100 boundary
 *                 and the 'HrSz' header sits on that boundary (measured distance 8, 36, 40, 60,
 *                 88, 100, 116, 220, 260, 264, 348, 376, 588, 592, 596, 628, 652, 712 -- not a
 *                 function of the record count, so the array is padded, not tightly packed)
 *   HrSz+4 (BE)   the asset body length; body == (next boundary - HrSz) - 8 in every block measured
 * The extent a census needs is therefore HrSz + 8 + body, which is exactly where the next EACS
 * header starts -- verified for all 18 blocks. The meaning of the records is [unresolved].
 * Where the boundary rule does not reproduce the file, the walk recovers by scanning forward for
 * the next real header and counts the block in `asset_recovered`. */
static int is_eacs_hdr(const unsigned char *p)
{
    return !memcmp(p, "SCHl", 4) || !memcmp(p, "SCEl", 4) ||
           !memcmp(p, "SCDl", 4) || !memcmp(p, "SCCl", 4);
}

static size_t asset_extent(const unsigned char *d, size_t len, size_t at, int *recovered)
{
    size_t body_end, bound, p;
    uint32_t count;

    *recovered = 0;
    if (at + HR_HDR > len) return 0;
    count = d[at + 4];
    body_end = at + HR_HDR + (size_t)count * 8;
    bound = (body_end + 0xff) & ~(size_t)0xff;
    if (bound + HRZ_HDR <= len && memcmp(d + bound, "HrSz", 4) == 0) {
        size_t end = bound + HRZ_HDR + be32(d + bound + 4);
        if (end <= len && (end >= len || is_eacs_hdr(d + end))) return end;
    }
    for (p = at + 4; p + 4 <= len; p += 4) {
        if (is_eacs_hdr(d + p)) {
            *recovered = 1;
            return p;
        }
    }
    return 0;
}

/* Boundary between two regions, rounded outwards: down for a start, up for an end. [observed] every
 * EACS and asset header in these entries sits on a 4-byte boundary and every asset block ends on a
 * 0x100 boundary, so a region boundary is always one of those and the rounding never invents one. */
static size_t round_down_4(size_t x)
{
    return x & ~(size_t)3;
}

static size_t round_up_asset(size_t x)
{
    size_t r = (x + 0xff) & ~(size_t)0xff;
    return r > x ? r : x;
}

/* Streams are opened by SCHl and closed by SCEl. A bare fourcc scan over an entry counts more
 * sections than a stride walk ever reached, so the walk has to cross the asset regions above to
 * see them all; that is what turns 47 "streams" into the real figure. */
static void eacs_walk(const unsigned char *d, size_t len, Eacs *e)
{
    size_t pos = 0;
    int open = -1;                                     /* index into e->st of the open stream, or -1 */

    memset(e, 0, sizeof *e);
    e->pk_size_min = 0xffffffffu;
    while (pos < len) {
        uint32_t size;

        if (pos + 4 <= len && le32(d + pos) == 0) { pos += 4; e->zero_bytes += 4; continue; }
        if (pos + EACS_HDR > len) { e->tail_bytes = len - pos; break; }

        if (memcmp(d + pos, "HrIn", 4) == 0) {
            int rec = 0;
            size_t end = asset_extent(d, len, pos, &rec);
            if (!end) { e->unparsable++; break; }
            if (open >= 0) e->st[open].end = round_down_4(pos);
            e->asset_regions++;
            e->asset_bytes += end - pos;
            if (rec) e->asset_recovered++;
            if (e->n_assets < MAX_ASSETS) {
                e->asset_at[e->n_assets] = pos;
                /* Zero length marks a block the extent rule could not close -- the last HrIn of an
                 * entry runs to EOF and has no following header, so it must not be reported as a
                 * block of `len - pos` bytes as if its extent were known. */
                e->asset_len[e->n_assets] = (end > len) ? 0u : (uint32_t)(end - pos);
                e->n_assets++;
            }
            open = -1;
            pos = end;
            continue;
        }

        if (memcmp(d + pos, "SCHl", 4) == 0) {
            Stream s;
            size = le32(d + pos + 4);
            if (size < EACS_HDR || pos + size > len) { e->unparsable++; break; }
            if (open >= 0) e->st[open].end = round_down_4(pos);   /* an SCEl went missing */
            memset(&s, 0, sizeof s);
            s.at = pos;
            s.rate = DEF_RATE; s.channels = 1; s.level = 100; s.codec2 = NO_ID;
            s.codec1 = NO_ID; s.version = NO_ID; s.bytes_per_sample = NO_BPS;
            s.pt_at = NO_PT_OFF;
            {
                /* SCHl's own body first, then the SCCl that follows it -- nisaudio keeps its block
                 * inside the SCCl, so a lookup limited to the head of SCHl cannot see it at all.
                 * Both searches are bounded by the region they started in (see region_pt). */
                size_t pt_at = region_pt(d, len, pos, pos + size);
                Pt pt;

                if (!pt_at && pos + size + EACS_HDR <= len && memcmp(d + pos + size, "SCCl", 4) == 0) {
                    size_t cs = le32(d + pos + size + 4);
                    if (cs >= EACS_HDR && pos + size + cs <= len)
                        pt_at = region_pt(d, len, pos + size, pos + size + cs);
                }
                if (pt_at && pt_parse(d, len, pt_at, &pt)) {
                    pt_apply(e, &s, &pt, pt_at, pt_at < pos + size);
                } else {
                    e->pt_broken++;
                    s.pt_broken = 1;
                }
            }
            e->eacs_bytes += size;
            if (e->n_streams < MAX_STREAMS) {
                e->st[e->n_streams++] = s;
                open = e->n_streams - 1;
            } else {
                open = -1;
                e->pt_broken++;                          /* cap reached; totals stay honest */
            }
            pos += size;
            continue;
        }

        if (memcmp(d + pos, "SCDl", 4) == 0) {
            uint32_t f2; const unsigned char *bd; size_t bl;
            unsigned int h[MTALK_HIST_BINS];
            int aligned;

            size = le32(d + pos + 4);
            if (size < EACS_HDR + MTALK_SCDL_HDR || pos + size > len) { e->unparsable++; break; }
            e->eacs_bytes += size;
            e->pk_total++;
            if (size < e->pk_size_min) e->pk_size_min = size;
            if (size > e->pk_size_max) e->pk_size_max = size;
            /* The header split (+8 into the payload) and the declared sample count are counted from
             * the record itself, never from mtalk_scdl's verdict: that helper also insists the body
             * is a whole number of MTALK_UNIT words and that the declared count not fall below the
             * word count, and [data] not every packet satisfies them (in a 16 MB window: speech
             * 7 012 of 8 418, music 15 438 of 15 444, nisaudio 1 836 of 1 840). Taking its return
             * value as "is this a packet" silently dropped the rest, which is how the previous
             * census came to report roughly half the audio bytes and frames it was looking at. The
             * word rule is kept as its own counter, because it is a fact about the frame packing,
             * not about the framing. */
            f2 = le32(d + pos + EACS_HDR);
            bl = size - EACS_HDR - MTALK_SCDL_HDR;
            e->pk_frames += f2;
            e->pk_body += bl;
            if (f2 == 0) e->pk_zero_frames++;
            if (bl == 0) e->pk_zero_body++;
            {
                int bin = 0;
                while (bin < 15 && (size >> (bin + 1)) >= 1024) bin++;
                e->pk_hist[bin]++;
            }
            aligned = mtalk_scdl(d + pos + EACS_HDR, size - EACS_HDR, &f2, &bd, &bl);
            if (aligned) {
                unsigned long u;
                e->pk_aligned++;
                e->unit_frames += f2;
                mtalk_unit_hist(bd, bl, h, &u);
                e->unit_total += u;
                for (int k = 0; k < MTALK_HIST_BINS; k++) e->unit_hist[k] += h[k];
            }
            if (e->n_streams) {
                Stream *cur = open >= 0 ? &e->st[open] : &e->st[e->n_streams - 1];
                cur->end = pos + size;
                cur->packets++;
                cur->body_bytes += size - EACS_HDR - MTALK_SCDL_HDR;
            }
            pos += size;
            continue;
        }

        if (memcmp(d + pos, "SCEl", 4) == 0) {
            size = le32(d + pos + 4);
            if (size < EACS_HDR || pos + size > len) { e->unparsable++; break; }
            e->eacs_bytes += size;
            if (open >= 0) { e->st[open].end = pos + size; open = -1; }
            pos += size;
            continue;
        }

        if (memcmp(d + pos, "SCCl", 4) == 0) {
            size = le32(d + pos + 4);
            if (size < EACS_HDR || pos + size > len) { e->unparsable++; break; }
            e->eacs_bytes += size;
            pos += size;
            continue;
        }

        e->unparsable++;                                /* a fourcc that is none of the above */
        break;
    }

    e->at_eof = !e->unparsable && pos >= len;

    /* A stream the walk never saw close: end it at the region boundary, not at the next stream's
     * header, so the padding and any asset region after it are not charged to the stream. */
    if (open >= 0) e->st[open].end = round_up_asset(pos >= len ? len : pos);
    for (int i = 0; i < e->n_streams; i++) {
        if (!e->st[i].end) e->st[i].end = e->st[i].at;
        if (i == 0) e->first = e->st[0];
    }
}

/* ------------------------------------------------------------------ per-container reports */

static void report_big(const char *name, const unsigned char *d, size_t len)
{
    Eacs e;
    double dur = 0;
    unsigned long long body = 0;
    int counted = 0;

    eacs_walk(d, len, &e);
    printf("  %s: %u bytes\n", name, (unsigned)len);
    if (e.n_streams == 0) {
        printf("    no SCHl at offset 0: this container is not a stream -- head %02x%02x%02x%02x\n",
               len > 0 ? d[0] : 0, len > 1 ? d[1] : 0, len > 2 ? d[2] : 0, len > 3 ? d[3] : 0);
        return;
    }

    for (int i = 0; i < e.n_streams; i++) {
        dur += stream_dur(&e.st[i]);
        body += e.st[i].body_bytes;
        if (e.st[i].have_frames) counted++;
    }

    printf("    streams (SCHl..SCEl)=%d  audio packets (SCDl)=%u  in-band asset regions=%d\n",
           e.n_streams, e.pk_total, e.asset_regions);
    printf("    last stream ends at 0x%zx of %u (%s); unparsable regions=%d, PT blocks unread=%d\n",
           e.n_streams ? e.st[e.n_streams - 1].end : 0, (unsigned)len,
           (e.n_streams && e.st[e.n_streams - 1].end >= len) ? "EOF" : "short of EOF",
           e.unparsable, e.pt_broken);
    printf("    walk %s of the entry; asset regions located by forward scan=%d, tail bytes=%zu\n",
           e.at_eof ? "reached EOF" : "STOPPED SHORT", e.asset_recovered, e.tail_bytes);
    printf("    coverage: EACS=%llu (%.3f%%) assets=%llu (%.3f%%) zero-pad=%llu (%.3f%%)"
           "  => %.3f%% of %u bytes\n",
           (unsigned long long)e.eacs_bytes, pct(e.eacs_bytes, len),
           (unsigned long long)e.asset_bytes, pct(e.asset_bytes, len),
           (unsigned long long)e.zero_bytes, pct(e.zero_bytes, len),
           pct((unsigned long long)(e.eacs_bytes + e.asset_bytes + e.zero_bytes + e.tail_bytes), len),
           (unsigned)len);
    printf("    total duration=%.1f s (%.1f min) = SUM(per-stream PT frame counts)/rate;"
           " %d of %d streams declare frames, %d distinct rate%s\n",
           dur, dur / 60.0, counted, e.n_streams, e.n_rates, e.n_rates == 1 ? "" : "s");
    printf("    packets: %u total, SUM(packet frames)=%u, bodies=%llu bytes = %.3f%% of the container"
           "  (record size min %u max %u; %d with no frames, %d with an empty body)\n",
           e.pk_total, e.pk_frames, e.pk_body, pct(e.pk_body, len),
           e.pk_size_min, e.pk_size_max, e.pk_zero_frames, e.pk_zero_body);
    {
        static const char *bin_name[16] = {
            "<2 K","<4 K","<8 K","<16 K","<32 K","<64 K","<128 K","<256 K",
            "<512 K","<1 M","<2 M","<4 M","<8 M","<16 M","<32 M",">=32 M" };
        printf("    packet size histogram:");
        for (int k = 0; k < 16; k++)
            if (e.pk_hist[k]) printf("  %s:%u", bin_name[k], e.pk_hist[k]);
        printf("\n");
    }

    if (e.n_rates) {
        printf("    rates:");
        for (int k = 0; k < e.n_rates; k++) printf(" %u", e.rates[k]);
        printf("  (22050 where PT carries no rate tag)\n");
    }
    pt_recensus(d, len, &e);
    printf("    PT blocks: %u of %d streams carry one (%u found in the SCHl region, %u only in the"
           " following SCCl, %u with none); %d blocks unread\n",
           e.pt_streams, e.n_streams, e.pt_in_schl, e.pt_in_sccl,
           (unsigned)e.n_streams - e.pt_streams, e.pt_broken);
    {
        static const struct { const char *what; unsigned tag; } lines[] = {
            { "codec-id tag 0xa0", 0xa0 }, { "codec-id tag 0x83", 0x83 },
            { "version  tag 0x80", 0x80 }, { "bytes/s  tag 0x92", 0x92 }
        };
        for (int c = 0; c < 4; c++) {
            unsigned tag = lines[c].tag;
            uint32_t mask = tag == 0xa0 ? e.codecs_seen : tag == 0x83 ? e.codec1s_seen
                        : tag == 0x80 ? e.versions_seen : e.bps_seen;
            int absent = tag == 0xa0 ? e.codec_absent : tag == 0x83 ? e.codec1_absent
                       : tag == 0x80 ? e.version_absent : e.bps_absent;
            int none = 1;

            printf("    %s values:", lines[c].what);
            for (uint32_t k = 0; k < 32; k++)
                if (mask & (1u << k)) {
                    printf(" %u", k);
                    if (tag == 0xa0 || tag == 0x83) printf("/0x%02x/%s", k, codec_name(tag, k));
                    none = 0;
                }
            if (none && !absent) printf(" none");
            if (absent) printf(" %sabsent on every stream here", none ? "" : "(and");
            if (absent && !none) printf(")");
            printf("\n");
        }
        /* The same census re-derived from the verbatim walk of each block. */
        printf("    re-derived from the verbatim TLV walks of %d blocks: 0x83 =", e.pt_raw_blocks);
        if (!e.pt_raw_blocks) printf("n/a");
        else {
            if (e.pt_raw83) { for (uint32_t k = 0; k < 32; k++) if (e.pt_raw83 & (1u << k)) printf(" %u", k); }
            else printf(" absent");
            printf(" | 0x80 =");
            if (e.pt_raw80) { for (uint32_t k = 0; k < 32; k++) if (e.pt_raw80 & (1u << k)) printf(" %u", k); }
            else printf(" absent");
            printf(" | 0xa0 =");
            if (e.pt_rawa0) { for (uint32_t k = 0; k < 32; k++) if (e.pt_rawa0 & (1u << k)) printf(" %u", k); }
            else printf(" absent");
            if (e.pt_raw_malformed) printf(" | %d malformed", e.pt_raw_malformed);
        }
        printf("\n");
    }
    if (e.unit_total) {
        unsigned long distinct = 0;
        unsigned int top = 0;
        for (int k = 0; k < MTALK_HIST_BINS; k++) {
            if (e.unit_hist[k]) distinct++;
            if (e.unit_hist[k] > top) top = e.unit_hist[k];
        }
        printf("    %d-byte-word probe on the %u of %u packets whose body is a whole number of words:"
               " %lu words, %lu declared frames (bytes/frame=%.4f)\n",
               MTALK_UNIT, e.pk_aligned, e.pk_total, e.unit_total, e.unit_frames,
               (double)e.unit_total * MTALK_UNIT / (double)(e.unit_frames ? e.unit_frames : 1));
        printf("      alignment probe on those bodies: %lu distinct byte values, busiest %.1f%%"
               "  (uniform would be %.2f%%)\n",
               distinct, 100.0 * top / e.unit_total, 100.0 / MTALK_HIST_BINS);
    }

    printf("    first stream: rate=%u%s ch=%u frames=%u level=%u  [PT %s @0x%zx]\n",
           e.first.rate, e.first.have_rate ? "" : " (default)", e.first.channels,
           e.first.frames, e.first.level,
           e.first.pt_at == NO_PT_OFF ? "none found" :
           (e.first.pt_in_schl ? "inside SCHl" : "inside the SCCl"),
           e.first.pt_at == NO_PT_OFF ? 0 : e.first.pt_at);
    printf("      codec tags: ");
    codec_attrs(&e.first);
    printf("\n");
    if (e.first.pt_at != NO_PT_OFF) {
        int known[PT_TAGS];
        uint32_t vals[PT_TAGS];
        int agree = 1;

        pt_items(d, len, e.first.pt_at, known, vals, 0);
        if (e.first.pt_seen & ~((1u << PT_TAGS) - 1)) agree = 0;   /* a bit with no tag behind it */
        for (int k = 0; k < PT_TAGS; k++) {
            if (known[k] != !!(e.first.pt_seen & (1u << k))) agree = 0;
            else if (known[k] && vals[k] != pt_field(&e.first, PT_TAG_IDS[k])) agree = 0;
        }
        pt_print_raw(d, len, e.first.pt_at, "\n");
        printf("\n      self-check: verbatim list vs parsed fields -- %s\n",
               agree ? "agree on every tag (presence and value)"
                     : "DISAGREE: trust the verbatim list and fix the parser");
    }
    if (e.first.have_frames) printf("      duration=%.1f s\n", stream_dur(&e.first));
    printf("    NOTE the first stream is one stream, not the container: it is %.1f s of the %.1f s"
           " the whole container holds. The %d-stream census is what replaces that figure.\n",
           stream_dur(&e.first), dur, e.n_streams);

    {
        /* -v and -vv exist to answer "what does stream 37 say?", so they lift the cap entirely. */
        int all = pt_verbosity || e.n_streams <= 12;
        int show = all ? e.n_streams : 4;
        printf("    per-stream table (%d of %d shown%s):\n", show, e.n_streams,
               all ? "" : ", first 3 and last");
        for (int i = 0; i < e.n_streams; i++) {
            const Stream *s = &e.st[i];
            if (!all && !(i < 3 || i == e.n_streams - 1)) continue;
            printf("      %4d @0x%-8zx %9u frames  %6u Hz  ch=%u  %-9s  %6.1f s  %4u pkts  %10llu body\n",
                   i, s->at, s->frames, s->rate, s->channels,
                   s->have_codec ? codec_name(0xa0, s->codec2) : "absent",
                   stream_dur(s), s->packets, s->body_bytes);
            if (i < 3 || pt_verbosity) {                 /* the header fields; -v shows them all */
                int raw = pt_verbosity >= 2 && s->pt_at != NO_PT_OFF;
                printf("            ");
                codec_attrs(s);
                if (s->pt_at == NO_PT_OFF) printf("  [no PT block]");
                else if (!s->pt_in_schl) printf("  [PT in SCCl @0x%zx]", s->pt_at);
                printf("\n");
                if (raw) pt_print_raw(d, len, s->pt_at, "");
            }
        }
    }
}

static void report_mpf(const char *name, const unsigned char *d, size_t len)
{
    uint32_t size;

    if (len < 16) { printf("  %s: %zu bytes, too small\n", name, len); return; }
    size = le32(d + 4);
    printf("  %s: %zu bytes  head %c%c%c%c  size@4=%u\n", name, len,
           d[0], d[1], d[2], d[3], size);
    printf("    not EACS (no SCHl/SCDl anywhere): this is the .mus index, %s\n",
           size == len ? "whose declared size is the whole entry" : "declared size differs from the entry");
    printf("    first 32 bytes:");
    for (size_t i = 0; i < 32 && i < len; i++) printf(" %02x", d[i]);
    printf("\n");
}

static void report_csi(const char *name, const unsigned char *d, size_t len)
{
    uint32_t count, pool;
    int n = 0;
    size_t at;

    if (len < 0x30 || memcmp(d, "MOIR", 4) != 0) {
        printf("  %s: %zu bytes, not MOIR (head %02x%02x%02x%02x)\n", name, len,
               len > 3 ? d[0] : 0, len > 2 ? d[1] : 0, len > 1 ? d[2] : 0, d[0]);
        return;
    }
    count = le32(d + 0x0c);
    pool = le32(d + 0x2c);
    printf("  %s: %zu bytes  MOIR  records=%u  name pool at 0x%x\n", name, len, count, pool);
    if (pool >= 0x30 && pool < len) {
        for (at = pool; at < len && n < 6; ) {
            size_t z = at;
            while (z < len && d[z]) z++;
            if (z >= len || z == at) { at++; continue; }
            printf("    name @0x%zx: %.*s\n", at, (int)(z - at), d + at);
            at = z + 1;
            n++;
        }
    }
}

static void report_evt(const char *name, const unsigned char *d, size_t len)
{
    if (len < 16) { printf("  %s: %zu bytes, too small\n", name, len); return; }
    printf("  %s: %zu bytes  head %02x %02x %02x %02x  count@4=%u\n",
           name, len, d[0], d[1], d[2], d[3], le32(d + 4));
    printf("    first 32 bytes:");
    for (size_t i = 0; i < 32 && i < len; i++) printf(" %02x", d[i]);
    printf("\n");
}

/* The .idx holds 16-byte rows from 0x50. [observed] on both files: the header count numbers row 0,
 * and the rows that carry a value have `0x01000000 | i` at +0x08 and, at +0x04, a byte offset into
 * the sibling .big that lands exactly on a SCHl -- 13/13 speech and 3/3 nisaudio. Nothing in either
 * file points at an in-band HrIn: the earlier claim that these rows catalogue the asset regions was
 * produced by the `else if` branch below matching an offset it never verified, so the checks are now
 * separated from the classification and each kind is reported with its own verified count.
 * `e` may be NULL when the sibling .big was not walked. */
static void report_idx(const char *name, const unsigned char *d, size_t len,
                       const unsigned char *big, size_t big_len, const Eacs *e)
{
    uint32_t count;
    unsigned long rows = 0, ord_rows = 0, schl_ok = 0, other = 0, hrin_ref = 0;

    if (len < 0x50) { printf("  %s: %zu bytes, too small\n", name, len); return; }
    count = le32(d + 4);
    printf("  %s: %zu bytes  ver=%u  header count=%u\n", name, len, le32(d), count);

    for (size_t p = 0x50; p + 16 <= len; p += 16) {
        uint32_t off = le32(d + p + 4), ord = le32(d + p + 8);
        rows++;
        if ((ord >> 24) == 0x01 && (ord & 0xffffff) < 65536) {
            ord_rows++;
            if (big && off < big_len && memcmp(big + off, "SCHl", 4) == 0) schl_ok++;
        } else if (big && off < big_len && memcmp(big + off, "HrIn", 4) == 0) {
            hrin_ref++;                       /* counted only because it was verified */
        } else {
            other++;
        }
    }
    printf("    %lu rows of 16 from 0x50 (table ends 0x%zx of %zu): %lu carry a 1-based ordinal,"
           " %lu of those land on a real SCHl, %lu land on a verified HrIn, %lu other\n",
           rows, (size_t)(0x50 + 16 * rows), len, ord_rows, schl_ok, hrin_ref, other);
    if (e) {
        /* Cross-check the other way round: how many of the regions the walk actually crossed are
         * named by a row? A directory would answer "all of them". */
        unsigned long named = 0;
        for (int k = 0; k < e->n_assets; k++) {
            for (size_t p = 0x50; p + 16 <= len; p += 16)
                if (le32(d + p + 4) == (uint32_t)e->asset_at[k]) { named++; break; }
        }
        printf("    of the %d in-band HrIn regions the walk crossed, the table names %lu;"
               " %lu bytes past the table are not 16-byte rows and are [unresolved]\n",
               e->n_assets, named, (unsigned long)(len - (0x50 + 16 * rows)));
    }
    printf("    first row @0x50:");
    for (size_t i = 0; i < 16 && 0x50 + i <= len; i++) printf(" %02x", d[0x50 + i]);
    printf("   second row @0x60:");
    for (size_t i = 0; i < 16 && 0x60 + i <= len; i++) printf(" %02x", d[0x60 + i]);
    printf("\n");
}

/* ------------------------------------------------------------------ main */

int main(int argc, char **argv)
{
    const char *viv_path, *wav_dir = NULL;
    Bigf a;
    int i;
    unsigned long long grand_streams = 0, grand_bytes = 0, grand_size = 0;
    double grand_dur = 0;

    if (argc < 2) {
        fprintf(stderr, "usage: %s VIVFILE [--wav DIR] [-v|-vv]\n", argv[0]);
        fprintf(stderr, "       -v: header fields of every stream; -vv: plus each PT block verbatim\n");
        return 2;
    }
    viv_path = argv[1];
    for (i = 2; i < argc; i++)
        if (strcmp(argv[i], "--wav") == 0 && i + 1 < argc) wav_dir = argv[++i];
        else if (strcmp(argv[i], "-vv") == 0) pt_verbosity = 2;
        else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--verbose") == 0) pt_verbosity = 1;
        else { fprintf(stderr, "unknown option %s\n", argv[i]); return 2; }

    if (!bigf_open_file(&a, viv_path)) {
        fprintf(stderr, "cannot read %s: %s\n", viv_path, a.error);
        return 1;
    }
    printf("%s: BIG4, %zu bytes, %u entries\n", viv_path, a.file_len, a.count);
    for (i = 0; i < (int)a.count; i++) {
        const BigfEntry *e = &a.entries[i];
        const unsigned char *h = a.file + e->off;
        printf("  %2d  %-26s off=%-10u size=%-10u  head=%02x%02x%02x%02x (%s)\n",
               i, e->name, e->off, e->size, h[0], h[1], h[2], h[3], ext_of(e->name));
    }

    printf("\naudio containers\n");
    for (i = 0; i < (int)a.count; i++) {
        const BigfEntry *e = &a.entries[i];
        const unsigned char *d = a.file + e->off;
        const char *x = ext_of(e->name);
        if (strcmp(x, "big") == 0 || strcmp(x, "mus") == 0) {
            report_big(e->name, d, e->size);
        } else if (strcmp(x, "mpf") == 0) report_mpf(e->name, d, e->size);
        else if (strcmp(x, "csi") == 0) report_csi(e->name, d, e->size);
        else if (strcmp(x, "evt") == 0) report_evt(e->name, d, e->size);
        else if (strcmp(x, "idx") == 0) {
            char path[BIGF_NAME_MAX];
            const char *dot = strrchr(e->name, '.');
            size_t stem = dot ? (size_t)(dot - e->name) : strlen(e->name);
            const unsigned char *big = NULL;
            size_t big_len = 0;
            Eacs sib_eacs;
            const Eacs *have = NULL;
            int sib;

            if (stem >= sizeof path) stem = sizeof path - 5;
            memcpy(path, e->name, stem);
            snprintf(path + stem, sizeof path - stem, ".big");
            sib = bigf_find(&a, path);
            if (sib >= 0) {
                big = a.file + a.entries[sib].off;
                big_len = a.entries[sib].size;
                /* The walk is repeated here so the .idx report can check its rows against the asset
                 * regions the container actually contains. report_big() prints its own and does not
                 * hand its state back, and re-walking a 76 MB entry is cheap next to being wrong. */
                eacs_walk(big, big_len, &sib_eacs);
                have = &sib_eacs;
            }
            report_idx(e->name, d, e->size, big, big_len, have);
        }
    }

    printf("\nper-container coverage\n");
    printf("  %-24s %12s %8s %11s %10s %10s  %s\n",
           "container", "bytes", "streams", "duration s", "covered", "audio body", "walk");
    for (i = 0; i < (int)a.count; i++) {
        const BigfEntry *e = &a.entries[i];
        const unsigned char *d = a.file + e->off;
        const char *x = ext_of(e->name);
        Eacs eacs;

        if (strcmp(x, "big") != 0 && strcmp(x, "mus") != 0) continue;
        eacs_walk(d, e->size, &eacs);
        {
            double dur = 0;
            unsigned long long covered = eacs.eacs_bytes + eacs.asset_bytes
                                       + eacs.zero_bytes + eacs.tail_bytes;
            for (int k = 0; k < eacs.n_streams; k++) dur += stream_dur(&eacs.st[k]);
            printf("  %-24s %12u %8d %11.1f %9.3f%% %9.3f%%  %s\n",
                   e->name, e->size, eacs.n_streams, dur, pct(covered, e->size),
                   pct(eacs.pk_body, e->size),
                   eacs.at_eof ? "full walk to EOF" : "STOPPED SHORT");
            grand_streams += eacs.n_streams;
            grand_bytes += covered;
            grand_size += e->size;
            grand_dur += dur;
        }
    }
    printf("  %-24s %12llu %8llu %11.1f %9.3f%%\n", "TOTAL",
           grand_bytes, grand_streams, grand_dur, pct(grand_bytes, grand_size));
    printf("  the three audio containers are %.3f%% of the %zu-byte archive;"
           " the rest is the %u small index/table entries and the archive header\n",
           pct(grand_size, a.file_len), a.file_len, a.count);

    if (wav_dir) {
        /* Goal 3 asked for a decoded 2-second excerpt. It is deliberately not faked: the frame
         * packing is unresolved (see the doc), and a guessed decoder yields a waveform that looks
         * plausible in a dump while being audibly wrong -- an earlier revision measured 64%% of its
         * samples pinned against the int16 rails. What the tool reports per stream is enough to pick
         * the excerpt once the packing is known: rate, channels, frame count, duration. */
        printf("\nWAV excerpts\n");
        printf("  not written: MicroTalk frame packing is [unresolved], so no decoder is shipped.\n");
        (void)wav_dir;
    }

    bigf_close(&a);
    return 0;
}

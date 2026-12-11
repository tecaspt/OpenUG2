/* mtalk_test.c — self-verifying checks for src/mtalk.[ch]: synthetic bytes only, no game data.
 *
 * The three things worth locking down are the ones an earlier revision got wrong in ways that a
 * passing test would not have caught: the SCDl body starts 8 bytes into the payload (not 4), the
 * body granularity is 4-byte words (not 8-byte units, which silently discarded half the packets of
 * every container), and the header's own numbers have to agree with each other — a declared count
 * that contradicts the measured body length is refused rather than decoded.
 *
 * Build and run:  make mtalk-test
 */
#include "mtalk.h"

#include <stdio.h>
#include <string.h>

static int fails;

static void check(int ok, const char *what)
{
    printf("%-62s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

static void put_le32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24);
}

static void test_scdl_split(void)
{
    unsigned char p[MTALK_SCDL_HDR + 16];
    const unsigned char *body = NULL;
    size_t len = 0;
    uint32_t frames = 0;

    put_le32(p, 1728);
    put_le32(p + 4, 0);                  /* the mono channel offset: 0 in every packet measured */
    memset(p + MTALK_SCDL_HDR, 0xab, 16);
    check(mtalk_scdl(p, sizeof p, &frames, &body, &len), "splits a well-formed SCDl payload");
    check(frames == 1728, "  ...reporting the declared sample count");
    check(body == p + MTALK_SCDL_HDR, "  ...with the body starting 8 bytes in, not 4");
    check(len == 16, "  ...and the body length excluding that header");

    /* A caller that only wants the frame count must be able to ask for nothing else. */
    check(mtalk_scdl(p, sizeof p, &frames, NULL, NULL), "outputs may all be NULL");
    check(frames == 1728, "  ...and the count still comes back");
}

static void test_scdl_rejects(void)
{
    unsigned char p[MTALK_SCDL_HDR + 16];
    const unsigned char *body;
    size_t len;
    uint32_t frames;

    put_le32(p, 0); put_le32(p + 4, 0);
    check(!mtalk_scdl(p, sizeof p, &frames, &body, &len), "a zero frame count is refused");

    put_le32(p, 1728); put_le32(p + 4, 1);
    check(!mtalk_scdl(p, sizeof p, &frames, &body, &len),
          "a non-zero channel offset is refused (a shifted walk lands here)");

    put_le32(p, 1728); put_le32(p + 4, 0);
    check(!mtalk_scdl(p, MTALK_SCDL_HDR + 10, &frames, &body, &len),
          "a body that is not a whole number of 4-byte words is refused");
    check(!mtalk_scdl(p, MTALK_SCDL_HDR, &frames, &body, &len),
          "a payload with no body at all is refused");
    check(!mtalk_scdl(p, MTALK_SCDL_HDR - 1, &frames, &body, &len),
          "a payload shorter than the header is refused");
    check(!mtalk_scdl(NULL, sizeof p, &frames, &body, &len), "a null payload is refused");

    /* The stream is variable bitrate, so this helper deliberately asserts nothing about the
     * count-versus-body-length relationship: the tightest retail packet rides at 0.633 bytes per
     * sample, so any floor here would reject real data, and any floor is a packing claim. The pair
     * below pins that down -- both are accepted, and neither can be told from the other by size. */
    put_le32(p, 1728); put_le32(p + 4, 0);
    check(mtalk_scdl(p, sizeof p, &frames, &body, &len),
          "1 728 samples in 16 bytes is accepted (0.07 B/sample, no packing floor)");
    put_le32(p, 4);
    check(mtalk_scdl(p, sizeof p, &frames, &body, &len),
          "  ...and 4 samples in the same 16 bytes is too: the split is geometry, not packing");

    put_le32(p, 1296); put_le32(p + 4, 1168);
    check(!mtalk_scdl(p, sizeof p, &frames, &body, &len),
          "a non-zero channel offset is refused even when it happens to be the body length");
}

/* The 8-byte-unit claim is what halved every retail total. Assert the corrected 4-word granularity
 * on a synthetic body whose length is 4 mod 8: the old geometry rejected it, the new one takes it. */
static void test_four_byte_granularity(void)
{
    unsigned char p[MTALK_SCDL_HDR + 12];
    const unsigned char *body;
    size_t len;
    uint32_t frames;

    put_le32(p, 1296); put_le32(p + 4, 0);
    memset(p + MTALK_SCDL_HDR, 0x77, 12);
    check(mtalk_scdl(p, sizeof p, &frames, &body, &len),
          "a body that is 4 mod 8 is accepted (the old 8-byte unit rejected it)");
    check(len % MTALK_UNIT == 0 && MTALK_UNIT == 4, "  ...and the unit is 4 bytes, not 8");
}

/* Synthetic stand-in for a VBR packet pair: same declared count, two different body lengths. The
 * decoder must accept both, because that is what the retail speech stream does — a helper that
 * derived the body length from the count would reject one of them. */
static void test_variable_bitrate_pair(void)
{
    unsigned char p[MTALK_SCDL_HDR + 12];
    const unsigned char *body;
    size_t len;
    uint32_t frames;
    size_t seen[2];

    for (int i = 0; i < 2; i++) {
        size_t bl = i ? 12u : 8u;
        put_le32(p, 1296); put_le32(p + 4, 0);
        memset(p + MTALK_SCDL_HDR, 0x3c, 12);
        check(mtalk_scdl(p, MTALK_SCDL_HDR + bl, &frames, &body, &len),
              i ? "  ...the longer of a same-count pair is accepted"
                : "one declared count, two body lengths (VBR): both accepted");
        seen[i] = len;
    }
    check(seen[0] == 8 && seen[1] == 12, "  ...each reporting its own body length");
    check(frames == 1296, "  ...with the same count both times");
}

static void test_hist(void)
{
    unsigned char body[MTALK_UNIT * 4];
    unsigned int hist[MTALK_HIST_BINS];
    unsigned long units = 99;

    for (int u = 0; u < 4; u++)
        memset(body + u * MTALK_UNIT, (u & 1) ? 0x5c : 0x00, MTALK_UNIT);
    memset(hist, 0xff, sizeof hist);            /* stats must zero what it fills */
    mtalk_unit_hist(body, sizeof body, hist, &units);
    check(units == 4, "hist counts the 4-byte words");
    check(hist[0x00] == 2, "hist bins word headers by their first byte");
    check(hist[0x5c] == 2, "  ...for both header values");
    check(hist[0x33] == 0, "  ...leaving unused bins zero");

    units = 7;
    mtalk_unit_hist(NULL, 32, NULL, &units);
    check(units == 0, "hist tolerates a null body");
    mtalk_unit_hist(body, sizeof body, NULL, NULL);
    check(1, "hist tolerates null outputs");
}

static void test_decoder(void)
{
    unsigned char packet[134] = {0};
    int16_t output[432];
    MtalkDecoder d;
    mtalk_init(&d);
    memset(output, 0x55, sizeof output);
    check(mtalk_decode(&d, packet, 128, output, 432), "decodes a synthetic zero-excitation frame");
    int zero = 1;
    for (int i = 0; i < 432; ++i) if (output[i]) zero = 0;
    check(zero, "zero excitation and zero predictor produce silence");
    mtalk_init(&d);
    check(!mtalk_decode(&d, packet, 10, output, 432), "rejects truncated compressed data");
    mtalk_init(&d);
    packet[0] = 0xee;
    packet[129] = 1; /* patch starts at sample 1 */
    packet[131] = 1; /* one sample, followed by its value */
    check(!mtalk_decode(&d, packet, 132, output, 432), "rejects a truncated PCM patch");
    packet[132] = 0x12; packet[133] = 0x34;
    mtalk_init(&d);
    check(mtalk_decode(&d, packet, sizeof packet, output, 432), "decodes a PCM replacement patch");
    check(output[0] == 0 && output[1] == 0x1234 && output[2] == 0,
          "PCM patch replaces only its selected sample");
}

int main(void)
{
    printf("mtalk_test: synthetic SCDl packets, no game data\n");
    test_decoder();
    test_scdl_split();
    test_scdl_rejects();
    test_four_byte_granularity();
    test_variable_bitrate_pair();
    test_hist();
    printf("mtalk_test: %d failure(s)\n", fails);
    return fails != 0;
}

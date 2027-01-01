/* Indexed selector and mono decoding checks, with optional installed clips. */
#include "../src/speech.c"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void word(unsigned char *p, uint32_t v) {
    for (int i = 0; i < 4; i++) p[i] = (unsigned char)(v >> (8 * i));
}
static void selector_test(void) {
    unsigned char d[0xa0] = {0}; uint32_t off, end;
    word(d, 1); word(d + 4, 1); word(d + 0x5c, 32); word(d + 0x60, 0x70);
    d[0x70] = 0x0e; d[0x71] = 0x40; d[0x72] = d[0x73] = 255; d[0x74] = 2; d[0x75] = 5;
    for (int i = 0; i < 5; i++) {
        d[0x7d + 4*i] = (unsigned char)(i + 1);
        d[0x7e + 4*i] = 3; d[0x7f + 4*i] = i == 2 ? 5 : 4;
    }
    const uint32_t starts[] = {256, 512, 1024, 1280};
    const uint32_t ends[] = {512, 768, 1280, 2048};
    for (unsigned i = 0; i < 4; i++) {
        assert(blown_offset(d, sizeof d, 2048, i, &off, &end));
        assert(off == starts[i] && end == ends[i]);
    }
    assert(!blown_offset(d, sizeof d, 2048, 4, &off, &end));
    assert(!blown_offset(d, 0x8f, 2048, 0, &off, &end));
    assert(!blown_offset(d, sizeof d, 2048, 0, NULL, &end));
    word(d + 0x64, 2048); assert(!blown_offset(d, sizeof d, 2048, 0, &off, &end));
    word(d + 0x64, 0xffffff80u); assert(!blown_offset(d, sizeof d, 0xffffffffu, 0, &off, &end));
    word(d + 0x64, 0); word(d + 0x60, 0x60); assert(!blown_offset(d, sizeof d, 2048, 0, &off, &end));
    word(d + 0x60, 0x70); d[0x75] = 6; assert(!blown_offset(d, sizeof d, 2048, 0, &off, &end));
    d[0x75] = 5; d[0x74] = 3; assert(!blown_offset(d, sizeof d, 2048, 0, &off, &end));
    d[0x74] = 2; d[0x7e] = 32; assert(!blown_offset(d, sizeof d, 2048, 0, &off, &end));
}
static void decoder_test(void) {
    unsigned char d[67] = {0}; uint32_t rate; int16_t *pcm = NULL;
    memcpy(d, "SCHl", 4); word(d + 4, 28); memcpy(d + 8, "PT\0\0", 4);
    const unsigned char tags[] = {0x85,1,28, 0x82,1,1, 0x84,2,0x7d,0x00, 0xff};
    memcpy(d + 12, tags, sizeof tags);
    memcpy(d + 28, "SCDl", 4); word(d + 32, 31); word(d + 36, 28);
    d[44] = 0x0c; d[45] = 0x11;
    memcpy(d + 59, "SCEl", 4); word(d + 63, 8);
    rate = 0; assert(decode_nis(d, sizeof d, 0, &rate, &pcm) == 28 && rate == 32000);
    free(pcm); pcm = NULL;
    rate = 0; assert(!decode_nis(d, sizeof d, 1, &rate, &pcm));
    rate = 0; assert(!decode_nis(d, sizeof d - 1, 0, &rate, &pcm));
    d[44] = 0x40; rate = 0; assert(!decode_nis(d, sizeof d, 0, &rate, &pcm));
    d[44] = 0x0c; word(d + 36, 29); rate = 0; assert(!decode_nis(d, sizeof d, 0, &rate, &pcm));
}
static void installed(const char *root) {
    const uint32_t expected[] = {0x1e520, 0x14b44, 0x19f48, 0x149a7};
    for (unsigned k = 0; k < 4; k++) {
        Speech *clip = speech_load_blown_engine(root, k); assert(clip);
        assert(speech_rate(clip) == 32000 && speech_samples(clip) == expected[k]);
        assert(speech_play(clip, 1) > 0);
        int heard = 0; int16_t out[2048];
        for (int b = 0; b < 400; b++) {
            memset(out, 0, sizeof out); speech_render_stereo(clip, out, 1024);
            for (int i = 0; i < 1024; i++) { assert(out[2*i] == out[2*i+1]); heard |= out[2*i] != 0; }
        }
        assert(heard && !speech_voice(clip));
        assert(speech_play(clip, 1) > 0); heard = 0;
        for (int b = 0; b < 400; b++) {
            memset(out, 0, sizeof out); speech_render(clip, out, 1024);
            for (int i = 0; i < 1024; i++) heard |= out[i] != 0;
        }
        assert(heard && !speech_voice(clip));
        memset(out, 0, sizeof out); speech_render(clip, out, 1024);
        for (int i = 0; i < 1024; i++) assert(!out[i]);
        assert(speech_play(clip, 1) > 0); speech_stop(clip);
        memset(out, 0, sizeof out); speech_render(clip, out, 1024);
        for (int i = 0; i < 1024; i++) assert(!out[i]);
        assert(!speech_voice(clip)); speech_destroy(clip);
    }
}
int main(int argc, char **argv) {
    selector_test(); decoder_test(); assert(!speech_load_blown_engine(NULL, 0));
    assert(!speech_load_blown_engine(".", 4));
    if (argc > 1) installed(argv[1]);
    puts("blown engine: PASS"); return 0;
}

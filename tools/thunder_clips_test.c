/* Scene bank selection and stereo playback for thunder and the crash camera. */
#undef NDEBUG
#include "../src/speech.c"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void word(unsigned char *p, uint32_t v)
{
    for (int i = 0; i < 4; i++) p[i] = (unsigned char)(v >> (8 * i));
}

/* One final-directory row. Every third entry has another bit pair, leaving
 * nine interleaved (2,0) matches. */
static void make_index(unsigned char *d, size_t size)
{
    enum { ENTRIES = 13 };
    assert(size >= 0x100);
    memset(d, 0, size);
    word(d, 1);
    word(d + 4, 1);             /* one final directory row */
    word(d + 0x5c, 12 + ENTRIES * 4); /* record size */
    word(d + 0x60, 0x80);       /* record starts after the table */
    word(d + 0x64, 0x100);      /* bank base */
    d[0x80] = 0x0e; d[0x81] = 0x40; /* event 0x400e */
    d[0x82] = d[0x83] = 0xff;
    d[0x84] = 2; d[0x85] = ENTRIES;
    for (unsigned i = 0; i < ENTRIES; i++) {
        unsigned char *e = d + 0x8c + i * 4;
        e[0] = 0; e[1] = (unsigned char)(2 * (i + 1));
        e[2] = i % 6 == 2 ? 3 : 2;
        e[3] = i % 6 == 5 ? 2 : 0;
    }
}

static void selector_test(void)
{
    unsigned char d[0x100];
    uint32_t off, end;
    make_index(d, sizeof d);
    for (unsigned take = 0; take < 9; take++) {
        unsigned entry = take + take / 2;
        uint32_t expected_start = 0x100 + (entry + 1) * 0x200;
        uint32_t expected_end = entry == 12 ? 0x2000 : 0x100 + (entry + 2) * 0x200;
        assert(soundfx_offset(d, sizeof d, 0x2000, 2, 0, 9, take, &off, &end));
        assert(off == expected_start && end == expected_end);
    }
    assert(!soundfx_offset(d, sizeof d, 0x2000, 2, 0, 9, 9, &off, &end));
    assert(!soundfx_offset(d, sizeof d, 0x2000, 2, 0, 9, 0, NULL, &end));
    assert(!soundfx_offset(NULL, sizeof d, 0x2000, 2, 0, 9, 0, &off, &end));
    assert(!soundfx_offset(d, 0x8f, 0x2000, 2, 0, 9, 0, &off, &end));
    assert(!soundfx_offset(d, sizeof d, 0x2000, 2, 1, 1, 0, &off, &end));
    assert(!soundfx_offset(d, sizeof d, 0x2000, 2, 0, 8, 0, &off, &end));
    assert(soundfx_offset(d, sizeof d, 0x2000, 2, 2, 2, 1, &off, &end));
    assert(off == 0x1900 && end == 0x1b00);

    /* A malformed count/record length cannot authorize a short read. */
    d[0x85] = 14;
    assert(!soundfx_offset(d, sizeof d, 0x2000, 2, 0, 9, 0, &off, &end));
    make_index(d, sizeof d);
    word(d + 0x5c, 63); /* truncated payload relative to declared entry count */
    assert(!soundfx_offset(d, sizeof d, 0x2000, 2, 0, 9, 0, &off, &end));
    make_index(d, sizeof d);
    word(d + 0x60, 0x60); /* record overlaps the directory table */
    assert(!soundfx_offset(d, sizeof d, 0x2000, 2, 0, 9, 0, &off, &end));

    make_index(d, sizeof d);
    d[0x8c + 4 + 1] = 2; /* duplicate/non-increasing offset */
    assert(!soundfx_offset(d, sizeof d, 0x2000, 2, 0, 9, 0, &off, &end));
    make_index(d, sizeof d);
    d[0x8c + 2] = 32; /* invalid first bit index */
    assert(!soundfx_offset(d, sizeof d, 0x2000, 2, 0, 9, 0, &off, &end));
    make_index(d, sizeof d);
    d[0x8c + 3] = 32; /* invalid second bit index */
    assert(!soundfx_offset(d, sizeof d, 0x2000, 2, 0, 9, 0, &off, &end));

    make_index(d, sizeof d);
    d[0x85] = 11; /* record truncated before the final matching entries */
    assert(!soundfx_offset(d, sizeof d, 0x2000, 2, 0, 9, 0, &off, &end));
    make_index(d, sizeof d);
    word(d + 0x64, UINT32_MAX - 0x100u); /* base plus entry offset overflows bank */
    assert(!soundfx_offset(d, sizeof d, UINT32_MAX, 2, 0, 9, 0, &off, &end));
    make_index(d, sizeof d);
    assert(!soundfx_offset(d, sizeof d, 0x100, 2, 0, 9, 0, &off, &end));
    assert(!soundfx_offset(d, sizeof d, 0x2000, 2, 0, 9, 0, &off, NULL));
}

static int render_to_end(Speech *clip, int *different)
{
    int16_t out[2048];
    int heard = 0;
    for (int b = 0; b < 600 && speech_voice(clip); b++) {
        memset(out, 0, sizeof out);
        speech_render_stereo(clip, out, 1024);
        for (int i = 0; i < 1024; i++) {
            heard |= out[2 * i] != 0 || out[2 * i + 1] != 0;
            if (out[2 * i] != out[2 * i + 1]) *different = 1;
        }
    }
    return heard && !speech_voice(clip);
}

static void camera_selector_test(void)
{
    unsigned char d[0x100];
    uint32_t off, end;
    make_index(d, sizeof d);
    /* Six distinct (1,3) entries, separate from the existing (2,0) set. */
    const unsigned selected[] = {0, 1, 3, 4, 6, 7};
    assert(sizeof selected / sizeof selected[0] == SPEECH_CRASH_TAKES);
    for (unsigned i = 0; i < sizeof selected / sizeof selected[0]; i++) {
        unsigned char *e = d + 0x8c + selected[i] * 4;
        e[2] = 1; e[3] = 3;
    }
    /* The other entries mix the ordinary storm and Drag selectors. */
    d[0x8c + 8 * 4 + 2] = 3;
    d[0x8c + 8 * 4 + 3] = 4;
    for (unsigned take = 0; take < SPEECH_CRASH_TAKES; take++) {
        assert(soundfx_offset(d, sizeof d, 0x2000, 1, 3, 6, take, &off, &end));
        assert(off == 0x100 + (selected[take] + 1) * 0x200 && end == off + 0x200);
    }
    assert(soundfx_offset(d, sizeof d, 0x2000, 3, 4, 1, 0, &off, &end));
    assert(off == 0x1300 && end == 0x1500);
    assert(!soundfx_offset(d, sizeof d, 0x2000, 1, 3, 6, 6, &off, &end));
}

static void installed(const char *root, int camera)
{
    uint32_t lengths[SPEECH_THUNDER_TAKES];
    assert(SPEECH_THUNDER_TAKES == 9 && SPEECH_CRASH_TAKES == 6);
    unsigned count = camera ? SPEECH_CRASH_TAKES : SPEECH_THUNDER_TAKES;
    for (unsigned take = 0; take < count; take++) {
        Speech *clip = camera ? speech_load_crash_camera(root, take) : speech_load_thunder(root, 0, take);
        assert(clip && speech_rate(clip) == 32000);
        uint32_t samples = speech_samples(clip);
        if (camera) {
            assert(samples >= 75227 && samples <= 150778);
            /* Circuit selected the third matching take in the interleaved record. */
            if (take == 2) assert(samples == 150778);
        } else {
            assert(samples >= 190080 && samples <= 303680); /* 5.94..9.49 seconds */
        }
        for (unsigned j = 0; j < take; j++) assert(samples != lengths[j]);
        lengths[take] = samples;
        assert(speech_play(clip, 1.0f) > 0);
        int different = 0;
        assert(render_to_end(clip, &different));
        if (!different) fprintf(stderr, "%s take %u has identical rendered channels\n",
                                camera ? "crash" : "thunder", take);
        assert(different);

        assert(speech_play(clip, 1.0f) > 0);
        int16_t out[2048] = {0};
        speech_render_stereo(clip, out, 1024);
        assert(speech_voice(clip));
        speech_stop(clip);
        assert(!speech_voice(clip));
        memset(out, 0, sizeof out);
        speech_render_stereo(clip, out, 1024);
        for (unsigned i = 0; i < sizeof out / sizeof out[0]; i++) assert(out[i] == 0);

        assert(speech_play(clip, 1.0f) > 0);
        different = 0;
        assert(render_to_end(clip, &different));
        assert(different);
        speech_destroy(clip);
    }
}

int main(int argc, char **argv)
{
    selector_test();
    camera_selector_test();
    assert(!speech_load_crash_camera(NULL, 0));
    assert(!speech_load_crash_camera(".", SPEECH_CRASH_TAKES));
    assert(!speech_load_thunder(NULL, 0, 0));
    assert(!speech_load_thunder(".", 0, 9));
    assert(!speech_load_thunder(".", 1, 0));
    if (argc > 1) {
        const char *root = argv[1];
        assert(!speech_load_crash_camera(root, SPEECH_CRASH_TAKES));
        assert(!speech_load_thunder(root, 0, 9));
        assert(!speech_load_thunder(root, 1, 0));
        assert(!speech_load_thunder(root, 1, 8));
        installed(root, 0);
        installed(root, 1);
    }
    puts("thunder and crash-camera clips: PASS");
    return 0;
}

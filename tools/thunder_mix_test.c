#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/thunder_mix.h"

enum { CAP = 0x3000, MAP0 = 0x100, MAP1 = 0x1000 };
static unsigned char data[CAP];

static void u32(size_t p, uint32_t v)
{
    data[p] = (unsigned char)v;
    data[p + 1] = (unsigned char)(v >> 8);
    data[p + 2] = (unsigned char)(v >> 16);
    data[p + 3] = (unsigned char)(v >> 24);
}

static size_t section(unsigned map, unsigned slot)
{
    return (map ? MAP1 : MAP0) + 0x100 + slot * 0x100;
}

static uint32_t output_id(unsigned map, unsigned out, unsigned refs)
{
    return 0xc0000000u | (refs << 16) | (map << 8) | out;
}

static void output(size_t p, unsigned map, unsigned out, int amount,
                   const uint32_t *refs, unsigned count)
{
    u32(p, output_id(map, out, count));
    /* MAPOUTPUT stores a positive attenuation in the high half. */
    u32(p + 4, (uint32_t)(uint16_t)(-amount) << 16);
    u32(p + 8, 0);
    for (unsigned i = 0; i < count; i++) u32(p + 12 + 4 * i, refs[i]);
}

static void modifier(unsigned row, uint32_t id, int amount)
{
    size_t p = section(0, 1) + 16 + 12 * row;
    u32(p, id);
    u32(p + 4, (uint16_t)amount);
    u32(p + 8, 0);
}

static void speech_row(uint32_t gate, uint32_t attack, uint32_t release)
{
    size_t p = section(0, 6) + 16 + 2 * 28;
    u32(p, 0xa2003000);
    u32(p + 4, (uint16_t)-900);
    u32(p + 8, 0x6000000a);
    u32(p + 12, gate);
    u32(p + 16, attack);
    u32(p + 20, 0);
    u32(p + 24, release);
}

static void fixture(int reordered)
{
    memset(data, 0, sizeof data);
    memcpy(data, "MIXS", 4);
    u32(0x10, MAP0);
    u32(0x14, MAP1);
    for (unsigned map = 0; map < 2; map++) {
        size_t base = map ? MAP1 : MAP0;
        u32(base, map);
        for (unsigned slot = 1; slot <= 6; slot++)
            u32(base + 4 * slot, (uint32_t)(0x100 + slot * 0x100));
    }

    /* Global output 8 and engine output 0. */
    u32(section(0, 4), 1);
    u32(section(1, 4), 1);
    output(section(1, 4) + 16, 1, 0, -300, NULL, 0);
    u32(section(0, 3), 1);
    u32(section(0, 3) + 16, 0xd0000000);
    u32(section(0, 3) + 20, 0);
    const uint32_t refs_a[] = {0x30000000, 0x08006003, 0xb2003002};
    const uint32_t refs_b[] = {0xb2003002, 0x30000000, 0x08006003};
    output(section(0, 4) + 16, 0, 8, -350,
           reordered ? refs_b : refs_a, 3);

    /* Voice tags are deliberately out of destination order. */
    size_t voices = section(0, 5);
    u32(voices, 0xe0000803);
    u32(voices + 4, 0xe1010000u | (uint16_t)-200);
    u32(voices + 8, 0xe4040000u | (uint16_t)-300);
    u32(voices + 12, 0xe3030000u | (uint16_t)-400);

    u32(section(0, 1), 4);
    modifier(3, 0x68000003, -500);
    u32(section(0, 6), 3);
    speech_row(0x40000011, 0x2005, 0x2011);
}

static ThunderMix parsed(void)
{
    ThunderMix mix;
    assert(thunder_mix_parse(data, sizeof data, &mix));
    return mix;
}

static void success(void)
{
    ThunderMix mix;
    fixture(0);
    mix = parsed();
    assert(mix.output == -350 && mix.trim == -300 && mix.master == -500);
    assert(fabsf(mix.engine_gain - powf(10.0f, -3.0f / 20.0f)) < 0.00001f);
    assert(mix.speech.amount == -900);
    assert(mix.speech.attack == 5 && mix.speech.release == 17);
    assert(mix.speech.attack_kind == 2 && mix.speech.release_kind == 2);

    fixture(1);
    mix = parsed();
    assert(mix.output == -350 && mix.trim == -300);
}

static void reject_unchanged(size_t n)
{
    ThunderMix result, before;
    memset(&result, 0x5a, sizeof result);
    before = result;
    assert(!thunder_mix_parse(data, n, &result));
    assert(!memcmp(&result, &before, sizeof result));
}

static void rejected(void)
{
    fixture(0);
    u32(section(0, 5) + 4, 0xe4040000u);
    reject_unchanged(sizeof data);
    fixture(0);
    u32(section(0, 6) + 16 + 2 * 28 + 8, 0);
    reject_unchanged(sizeof data);
    fixture(0);
    u32(section(0, 5) + 8, 0xe5050000u | (uint16_t)-300); /* destination 4 absent */
    reject_unchanged(sizeof data);

    fixture(0);
    u32(section(0, 4) + 16 + 12 + 4, 0x30000000); /* duplicate bus reference */
    reject_unchanged(sizeof data);

    fixture(0);
    reject_unchanged(section(0, 6) + 16 + 3 * 28 - 1); /* truncated final speech row */

    fixture(0);
    speech_row(0x40000010, 0x2005, 0x2011); /* wrong speech gate */
    reject_unchanged(sizeof data);

    fixture(0);
    speech_row(0x40000011, 0x0000, 0x2011); /* invalid zero attack scale */
    reject_unchanged(sizeof data);

    fixture(0);
    ThunderMix result = parsed(), before = result;
    assert(!thunder_mix_parse(NULL, sizeof data, &result));
    assert(!memcmp(&result, &before, sizeof result));
}

static ThunderMix installed(const char *root, const char *suffix)
{
    char path[1024];
    int k = snprintf(path, sizeof path, "%s/SOUND/MIXMAPS/MAPOUTPUT%s.mxb", root, suffix);
    assert(k > 0 && (size_t)k < sizeof path);
    FILE *fp = fopen(path, "rb");
    assert(fp);
    assert(fseek(fp, 0, SEEK_END) == 0);
    long length = ftell(fp);
    assert(length > 0 && fseek(fp, 0, SEEK_SET) == 0);
    unsigned char *bytes = (unsigned char *)malloc((size_t)length);
    assert(bytes && fread(bytes, 1, (size_t)length, fp) == (size_t)length);
    fclose(fp);
    ThunderMix mix;
    assert(thunder_mix_parse(bytes, (size_t)length, &mix));
    free(bytes);
    return mix;
}

static void controls(const ThunderMix *mix)
{
    CityEnvelope voice={0};
    ThunderLevel full=thunder_mix_tick(mix,&voice,.02f,1,1,1,0);
    assert(full.slot==15467 && full.volume==47);
    assert(fabsf(full.gain-47.f/(127.f*mix->engine_gain))<1e-6f);
    ThunderLevel reduced=thunder_mix_tick(mix,&voice,.02f,1,.5f,1,0);
    assert(reduced.slot>0 && reduced.slot<full.slot);
    assert(!thunder_mix_tick(mix,&voice,.02f,0,1,1,0).slot);
    assert(!thunder_mix_tick(mix,&voice,.02f,1,0,1,0).gain);
    assert(!thunder_mix_tick(mix,&voice,.02f,NAN,1,1,0).gain);
    assert(!thunder_mix_tick(NULL,&voice,.02f,1,1,1,0).gain);
    assert(!thunder_mix_tick(mix,NULL,.02f,1,1,1,0).gain);
    ThunderLevel first=thunder_mix_tick(mix,&voice,1.f/60,1,1,1,1);
    ThunderLevel last=thunder_mix_tick(mix,&voice,4.f/60,1,1,1,1);
    assert(full.slot>first.slot && first.slot>last.slot && last.slot>0);
    assert(thunder_mix_tick(mix,&voice,0,1,1,1,1).slot==last.slot);
    assert(thunder_mix_tick(mix,&voice,.02f,1,1,0,1).slot==full.slot);
    assert(thunder_mix_tick(mix,&voice,.02f,1,1,1,0).slot==last.slot);
    assert(thunder_mix_tick(mix,&voice,.3f,1,1,1,0).slot==full.slot);
}

static void profiles(const char *root)
{
    static const struct { const char *suffix; int output, trim; } expected[] = {
        {"", -350, -300}, {"DRG", -50, -300},
        {"DFT", -250, -300}, {"URL", -350, -300}
    };
    for (unsigned i = 0; i < sizeof expected / sizeof expected[0]; i++) {
        ThunderMix mix = installed(root, expected[i].suffix);
        if (i==0 || i==3) controls(&mix);
        assert(mix.output == expected[i].output && mix.trim == expected[i].trim);
        assert(mix.speech.amount == -900);
        assert(mix.speech.attack == 5 && mix.speech.release == 17);
        assert(mix.speech.attack_kind == 2 && mix.speech.release_kind == 2);
    }
}

int main(void)
{
    success();
    fixture(0);
    ThunderMix synthetic = parsed();
    controls(&synthetic);
    rejected();
    const char *root = getenv("OPENUG2_DATA");
    if (root && *root) profiles(root);
    puts("thunder mix checks passed");
    return 0;
}

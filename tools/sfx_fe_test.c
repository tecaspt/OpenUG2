/* Default frontend action-to-bank mapping and mixer regression. */
#include "sfx_fe.h"
#include "sfx_bank.h"
#include "sfx_play.h"
#include "sfx_fe_curve.h"
#include "gui_view.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define RATE 44100
#define BLOCK 1024
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); failures++; } } while (0)

static int synthetic_curve_test(void) {
    unsigned char fixture[144]={0}; int8_t values[31];
    memcpy(fixture,"ABKC",4); fixture[0x34]=0x40; fixture[0x40]=4;
    fixture[0x44]=0x58; fixture[0x58]=0x60;
    fixture[0x60]=1; fixture[0x62]=31; fixture[0x68]=30;
    fixture[0x6e]=0x80; fixture[0x6f]=0x3f;
    for(int k=0;k<31;k++)fixture[0x70+k]=(unsigned char)(k-15);
    if(!sfx_fe_curve(fixture,sizeof fixture,values) || values[0]!=-15 || values[30]!=15)return 0;
    if(sfx_fe_curve(fixture,142,values))return 0;
    fixture[0x62]=30;if(sfx_fe_curve(fixture,sizeof fixture,values))return 0;fixture[0x62]=31;
    fixture[0x44]=255;if(sfx_fe_curve(fixture,sizeof fixture,values))return 0;fixture[0x44]=0x58;
    fixture[0x34]=130;if(sfx_fe_curve(fixture,sizeof fixture,values))return 0;
    return 1;
}

int main(int argc, char **argv)
{
    if (!synthetic_curve_test()) { fprintf(stderr,"synthetic curve test failed\n"); return 1; }
    if (argc != 2 && !(argc==3 && !strcmp(argv[2],"--invalid-curve"))) return 2;
    int invalid=argc==3;
    int failures = 0;
    SfxFe *m = sfx_fe_create(argv[1], RATE);
    if (!m) return 77;
    const struct { int event, index; } cases[] = {
        {SFX_FE_UP, 0}, {SFX_FE_DOWN, 1}, {SFX_FE_LEFT, 2}, {SFX_FE_RIGHT, 3},
        {SFX_FE_ACCEPT, 6}, {SFX_FE_BACK, 5}, {SFX_FE_ERROR, 10},
        {SFX_FE_SCREEN_IN, -1}, {SFX_FE_SCREEN_OUT, -1},
        {SFX_FE_DIALOG_OPEN, -1}, {SFX_FE_DIALOG_CLOSE, -1}
    };
    CHECK((int)SFX_FE_UP == (int)GV_NAV_UP && (int)SFX_FE_DOWN == (int)GV_NAV_DOWN &&
          (int)SFX_FE_LEFT == (int)GV_NAV_LEFT && (int)SFX_FE_RIGHT == (int)GV_NAV_RIGHT);
    char path[1024];
    snprintf(path, sizeof path, "%s/SOUND/GLOBAL/FE_COMMON_MB.abk", argv[1]);
    SfxBank bank;
    if (!sfx_bank_open_file(&bank, path)) { sfx_fe_destroy(m); return 77; }
    /* Independent first seven outputs from the six-word audio generator:
     * 0, 1, 7, 28, 84, 210, 462; reduced through the 31-entry graph table. */
    const unsigned reference_index[] = {0, 1, 7, 28, 22, 24, 28};
    int8_t parsed[31];
    int valid=sfx_fe_curve(bank.file,bank.file_len,parsed);
    if (valid==invalid) { sfx_bank_close(&bank); sfx_fe_destroy(m); return 1; }
    size_t curve=0;
    if(valid) {
        size_t refs=sfx_fe_u32(bank.file+0x34);
        size_t slot=sfx_fe_u32(bank.file+refs+4);
        curve=sfx_fe_u32(bank.file+slot);
    }
    unsigned draw = 0;
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        CHECK(sfx_fe_event_voice(m, cases[i].event) == cases[i].index);
        if (cases[i].index < 0) {
            CHECK(!sfx_fe_event(m, cases[i].event));
            continue;
        }
        SfxClip clip;
        CHECK(sfx_clip_from_bank(&clip, &bank, cases[i].index));
        SfxPlayer *reference = sfx_player_create(RATE);
        CHECK(reference != NULL);
        int16_t actual[BLOCK] = {0}, expected[BLOCK] = {0};
        int j = valid ? (int8_t)bank.file[curve+16+reference_index[draw]] : 0;
        draw++;
        CHECK(sfx_play(reference, &clip, 31.0f / 127.0f, (4096.0f + 60 + j) / 4096.0f, 0) != 0);
        CHECK(sfx_play(reference, &clip, 31.0f / 127.0f, (4096.0f - 70 + j) / 4096.0f, 0) != 0);
        CHECK(sfx_play(reference, &clip, 1.0f, (4096.0f + j) / 4096.0f, 0) != 0);
        CHECK(sfx_fe_event(m, cases[i].event));
        sfx_fe_render(m, actual, BLOCK);
        sfx_mix_s16(reference, expected, BLOCK);
        CHECK(!memcmp(actual, expected, sizeof actual));
        sfx_player_destroy(reference);
        sfx_clip_free(&clip);
        /* Let the previous one-shot finish before comparing the next. */
        for (int j = 0; j < 100; j++) {
            memset(actual, 0, sizeof actual);
            sfx_fe_render(m, actual, BLOCK);
        }
    }
    unsigned dropped = sfx_fe_dropped(m);
    CHECK(sfx_fe_event(m, SFX_FE_UP));
    CHECK(sfx_fe_event(m, SFX_FE_DOWN));
    int16_t out[BLOCK] = {0};
    sfx_fe_render(m, out, BLOCK);
    CHECK(sfx_fe_dropped(m) == dropped);
    CHECK(sfx_fe_voices(m) == 6);
    sfx_fe_destroy(m);
    m = sfx_fe_create(argv[1], RATE);
    CHECK(m != NULL);
    sfx_fe_set_volume(m, 0.5f);
    SfxClip half_clip;
    CHECK(sfx_clip_from_bank(&half_clip, &bank, 0));
    SfxPlayer *half_ref = sfx_player_create(RATE);
    CHECK(half_ref != NULL);
    int first=valid?(int8_t)bank.file[curve+16]:0;
    CHECK(sfx_play(half_ref, &half_clip, 15.0f / 127.0f, (4096.0f + 60 + first) / 4096.0f, 0));
    CHECK(sfx_play(half_ref, &half_clip, 15.0f / 127.0f, (4096.0f - 70 + first) / 4096.0f, 0));
    CHECK(sfx_play(half_ref, &half_clip, 64.0f / 127.0f, (4096.0f + first) / 4096.0f, 0));
    CHECK(sfx_fe_event(m, SFX_FE_UP));
    int16_t half_actual[BLOCK] = {0}, half_expected[BLOCK] = {0};
    sfx_fe_render(m, half_actual, BLOCK);
    sfx_mix_s16(half_ref, half_expected, BLOCK);
    CHECK(!memcmp(half_actual, half_expected, sizeof half_actual));
    sfx_player_destroy(half_ref);
    sfx_clip_free(&half_clip);
    sfx_fe_destroy(m);
    m = sfx_fe_create(argv[1], RATE);
    CHECK(m != NULL);
    CHECK(sfx_fe_event_voice(m, SFX_FE_GPS_CONNECTED) == 17);
    CHECK(sfx_fe_event(m, SFX_FE_GPS_CONNECTED));
    int gps_audible = 0;
    for (int j = 0; j < 100; j++) {
        int16_t gps_audio[BLOCK] = {0};
        sfx_fe_render(m, gps_audio, BLOCK);
        for (int k = 0; k < BLOCK; k++) if (gps_audio[k]) gps_audible = 1;
    }
    CHECK(gps_audible);
    sfx_fe_destroy(m);
    m = sfx_fe_create(argv[1], RATE);
    CHECK(m != NULL);
    CHECK(!sfx_fe_event(NULL, SFX_FE_UP));
    CHECK(!sfx_fe_event(m, -1) && !sfx_fe_event(m, SFX_FE_EVENT_COUNT));
    CHECK(sfx_fe_event_voice(NULL, SFX_FE_UP) == -1);
    sfx_fe_set_volume(m, 0);
    CHECK(sfx_fe_event(m, SFX_FE_UP));
    int16_t muted[BLOCK] = {0}, silence[BLOCK] = {0};
    sfx_fe_render(m, muted, BLOCK);
    CHECK(!memcmp(muted, silence, sizeof muted) && sfx_fe_voices(m) == 0);
    sfx_fe_set_volume(m, NAN);
    dropped = sfx_fe_dropped(m);
    int queued = 0;
    while (sfx_fe_event(m, SFX_FE_UP)) queued++;
    CHECK(queued == SFX_FE_QUEUE - 1);
    CHECK(sfx_fe_dropped(m) == dropped + 1);
    sfx_fe_render(m, muted, BLOCK);
    CHECK(!memcmp(muted, silence, sizeof muted) && sfx_fe_voices(m) == 0);
    CHECK(sfx_fe_dropped(m) == dropped + 1 + (unsigned)queued);
    sfx_bank_close(&bank);
    sfx_fe_destroy(m);
    printf("sfx_fe_test: %d failures\n", failures);
    return failures != 0;
}

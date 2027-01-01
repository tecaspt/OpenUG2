/* Tyre sound rules (src/tyre_sound.h) on the player's own banks. argv[2]: write a scripted clip (wav). */
#include "sfx_game.h"
#include "mix_levels.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define RATE 44100
#define BLOCK 735

static float level[TYS_SAMPLES];
static int run(const TysBank *b, TysSide *s, TyreControls c, float mps, int loose, int second, int ticks) {
    TysOut out[TYS_LAYERS]; int on = 0;
    memset(level, 0, sizeof level);
    for (int i = 0; i < ticks; i++) tys_step(b, s, &c, mps, loose, second, 1 / 60.f, out);
    for (int k = 0; k < TYS_LAYERS; k++) if (out[k].on) {
        assert(isfinite(out[k].gain) && out[k].gain >= 0 && out[k].gain <= 1 && out[k].pitch >= .25f && out[k].pitch < 3);
        level[b->r->layer[k].sample] += out[k].gain; on++;
    }
    return on;
}
static void put(FILE *f, uint32_t v, int n) { while (n--) { fputc((int)(v & 255), f); v >>= 8; } }

int main(int argc, char **argv) {
    assert(argc > 1);
    static TysBank bank[TYS_BANKS];
    assert(tys_select(0, 0) == TYS_ROAD && tys_select(2, 0) == TYS_ROAD_HEAVY && tys_select(1, 1) == TYS_DRIFT && tys_select(2, 1) == TYS_DRIFT_HEAVY);
    for (int i = 0; i < TYS_BANKS; i++) {
        char path[1024]; snprintf(path, sizeof path, "%s/%s", argv[1], tys_file[i]);
        FILE *f = fopen(path, "rb"); if (!f) { puts("SKIP: no tyre banks"); return 77; }
        static unsigned char d[300 * 1024]; size_t n = fread(d, 1, sizeof d, f); fclose(f);
        TysBank *b = &bank[i];
        assert(tys_parse(d, n, i, b) && !tys_parse(d, n, (i + 1) % TYS_BANKS, &bank[(i + 1) % TYS_BANKS]));   /* never read as another bank */
        for (size_t cut = 0; cut < 0x3000; cut += 61) {
            unsigned char *copy = malloc(cut + 1); static TysBank t; memcpy(copy, d, cut); tys_parse(copy, cut, i, &t); free(copy);
        }
        TysSide s = {0};
        assert(run(b, &s, (TyreControls){0, 0, 0}, 30, 0, 0, 120) == 0);                       /* rolling along: silent */
        assert(run(b, &s, (TyreControls){NAN, NAN, -1}, NAN, 0, 0, 10) == 0);
        s = (TysSide){0}; run(b, &s, (TyreControls){0, 1, 0}, 0, 0, 0, 120); assert(level[3] < .02f);   /* standing */
        s = (TysSide){0}; assert(run(b, &s, (TyreControls){1, 0, 0}, 3, 0, 0, 120) == 1 && level[0] > .4f);   /* wheelspin */
        float spin = level[0]; run(b, &s, (TyreControls){1, 1, 0}, 30, 0, 0, 120); assert(level[0] < spin * .5f);   /* the limit sound covers it */
        s = (TysSide){0}; run(b, &s, (TyreControls){0, i < TYS_DRIFT ? .3f : .2f, 0}, 30, 0, 0, 120); float soft_low = level[2], soft_high = level[3] + level[4];
        run(b, &s, (TyreControls){0, 1, 0}, 30, 0, 0, 120); float full_low = level[2], full_high = level[3] + level[4];
        assert(soft_low > .1f && soft_high < soft_low && full_high > .6f && full_low < .1f);   /* one recording hands over to the next */
        s = (TysSide){0}; run(b, &s, (TyreControls){0, 0, 1}, 30, 0, 0, 120); assert(level[1] > .4f);
        if (i < TYS_DRIFT) { run(b, &s, (TyreControls){0, 0, 1}, 30, 1, 0, 60); assert(level[1] == 0 && level[4] > .4f); }   /* loose ground */
        s = (TysSide){0}; assert(run(b, &s, (TyreControls){1, 0, 0}, 3, 0, 1, 5) == 0 && run(b, &s, (TyreControls){1, 0, 0}, 3, 0, 1, 5) == 1);
        assert(run(b, &s, (TyreControls){0, 0, 0}, 3, 0, 1, 180) == 0);                        /* and it ends */
        int seen = 0; s = (TysSide){.seed = 5}; for (int k = 0; k < 8; k++) seen |= 1 << tys_deal(&s); assert(seen == 255);
        printf("%s: wheelspin %.2f; light limit %.2f/%.2f, 1.0 %.2f/%.2f\n", tys_file[i], spin, soft_low, soft_high, full_low, full_high);
        assert(tys_parse(d, n, i, b));
    }
    /* At 15 m/s and 0.4 rad the former ribbon test was silent. Exercise
     * only the independently audible body-angle term through both banks. */
    for (int heavy = 0; heavy <= 1; heavy++) {
        SfxGame *drift = sfg_create(argv[1], RATE); assert(drift);
        SfgInput in = {.master=1, .skid_gain=.6f, .tyre_level={.7f,1,.75f},
            .tyre_sides=2, .tyre_bank={tys_select(heavy?2:0,1),TYS_ROAD}, .gear=1};
        int peak[3] = {0};
        in.tyre_mps[0]=15;
        for(int tick=0;tick<240;tick++) {
            TyreNoise noise;
            float angle=tick>=60 && tick<180?.4f:0;
            tyre_drift_body(&noise,15*cosf(angle),angle,heavy);
            for(int side=0;side<2;side++)in.tyre[0][side].limit=noise.control[side][1];
            int16_t block[BLOCK]={0};
            sfg_render(drift,&in,block,BLOCK);
            int window=tick<60?0:tick<180?1:2;
            if(tick<180 || tick>=225)
                for(int i=0;i<BLOCK;i++)if(abs(block[i])>peak[window])peak[window]=abs(block[i]);
        }
        printf("Drift class %d straight / slide / straight peaks %d %d %d\n",
               heavy?2:0,peak[0],peak[1],peak[2]);
        assert(!peak[0] && peak[1]>0 && peak[1]<32767 && !peak[2]);
        assert(!sfg_tyre_voices(drift));
        sfg_destroy(drift);
    }
    SfxGame *g = sfg_create(argv[1], RATE); assert(g);
    int16_t *pcm = calloc(12 * 60 * BLOCK, sizeof *pcm); assert(pcm);
    for (int t = 0; t < 12 * 60; t++) {
        SfgInput in = {.master = 1, .skid_gain = .6f, .tyre_level = {.7f, 1, .75f}, .tyre_sides = 2, .tyre_bank = {t < 600 ? TYS_ROAD : TYS_DRIFT, TYS_ROAD_HEAVY}, .gear = 1};
        float x = (float)(t % 120) / 60; TyreControls c = {0};
        in.tyre_mps[0] = t < 120 ? 4 : 28;
        if (t < 100) c.spin = .8f;                                    /* 0-2 s wheelspin off the line */
        else if (t >= 120 && t < 215) c.limit = x / 2;                /* 2-4 s a bend taken harder and harder */
        else if (t >= 240 && t < 340) c.side = .65f;                  /* 4-6 s full braking */
        else if (t >= 360 && t < 580) { c.limit = 1; c.side = .35f; } /* 6-10 s a slide */
        else if (t >= 600 && t < 700) { c.limit = .9f; c.side = .35f; }   /* 10-12 s the drift bank */
        in.tyre[0][0] = in.tyre[0][1] = c; in.tyre[0][1].limit *= .5f;
        sfg_render(g, &in, pcm + t * BLOCK, BLOCK);
        if (t == 80) assert(sfg_tyre_voices(g) == 2);
        if (t == 119 || t == 239 || t == 599 || t == 719) assert(sfg_tyre_voices(g) == 0);
        if (t == 500) { in.tyre_sides = 1; assert(sfg_tyre_voices(g) >= 4); }
    }
    long rail = 0; int peak = 0;
    for (int i = 0; i < 12 * 60 * BLOCK; i++) { rail += pcm[i] == 32767 || pcm[i] == -32768; if (abs(pcm[i]) > peak) peak = abs(pcm[i]); }
    printf("peak %d, on a rail %ld\n", peak, rail); assert(peak > 3000);
    assert(sfg_replay(g, 1) && sfg_tyre_voices(g) == 0); sfg_replay(g, 0);
    if (argc > 2) {
        FILE *f = fopen(argv[2], "wb"); assert(f); uint32_t bytes = 12 * 60 * BLOCK * 2;
        fwrite("RIFF", 1, 4, f); put(f, 36 + bytes, 4); fwrite("WAVEfmt ", 1, 8, f); put(f, 16, 4); put(f, 1, 2); put(f, 1, 2);
        put(f, RATE, 4); put(f, RATE * 2, 4); put(f, 2, 2); put(f, 16, 2); fwrite("data", 1, 4, f); put(f, bytes, 4);
        fwrite(pcm, 2, bytes / 2, f); fclose(f);
    }
    free(pcm); sfg_destroy(g);
    puts("tyre sound: ok");
    return 0;
}

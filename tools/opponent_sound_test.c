/* Opponent engine voices: the mix-map reader, the distance law, record sharing and the callback.
 *   opponent_sound_test [DATAROOT]   adds the installed MAPOUTPUT.mxb and engine banks */
#include <SDL.h>
#undef NDEBUG
#include <assert.h>
#include "../src/audio.c"
#include "../src/sfx_game.c"
#include "audio_capture_mono.h"
#include "opponent_audio.h"

static void w32(unsigned char *p, uint32_t v) { for (int k = 0; k < 4; k++) p[k] = (unsigned char)(v >> 8 * k); }
/* A made-up map file with this test's own numbers. */
static size_t mock_mix(unsigned char *d) {
    memset(d, 0, 0x400);
    w32(d + 0x14, 0x40); w32(d + 0x18, 0x140);
    for (int m = 1; m < 3; m++) {
        unsigned char *b = d + (m == 1 ? 0x40 : 0x140), *p;
        w32(b, 0x10000u | (unsigned)m); w32(b + 8, 0x20); w32(b + 16, 0x60);
        p = b + 0x20; w32(p, 1);
        static const uint32_t law[7] = {0x81020000, 0x90021000, 0x88880000, 100 << 16 | 10, 50 << 16, 80 << 16 | 20, 50 << 16};
        for (int k = 0; k < 7; k++) w32(p + 16 + 4 * k, law[k]);
        p = b + 0x60; w32(p, 2);
        w32(p + 16, 0xc0010001); w32(p + 20, 900u << 16); w32(p + 24, 0x40000020); w32(p + 28, 0);
        w32(p + 32, 0xc0010002); w32(p + 36, (m == 1 ? 200u : 800u) << 16); w32(p + 40, 0x40000000); w32(p + 44, 0);
    }
    return 0x240;
}
static void mix_test(void) {
    unsigned char d[0x400]; OpsMix m;
    size_t n = mock_mix(d);
    assert(ops_mix_parse(d, n, 2, &m) && m.from_player && fabsf(m.level_db + 6) < 1e-4f);
    assert(ops_distance_gain(&m, 5, 0) == 1 && fabsf(ops_distance_gain(&m, 55, 0) - .5f) < 1e-4f);
    float side = ops_distance_gain(&m, 25, 1.57079633f), half = ops_distance_gain(&m, 25, .785398f);
    assert(fabsf(side - .5f) < 1e-3f && half > side && half < ops_distance_gain(&m, 25, 0));
    assert(ops_distance_gain(&m, 101, 0) == 0 && ops_distance_gain(&m, 90, .1f) > 0);
    for (size_t cut = 0; cut < n; cut++) {   /* never reads past the end; exact-size blocks for the sanitizer */
        unsigned char *q = malloc(cut ? cut : 1); assert(q);
        memcpy(q, d, cut); OpsMix t; (void)ops_mix_parse(q, cut, 2, &t); free(q);
    }
    for (int at = 0x40; at < 0x240; at++) {
        unsigned char x[0x400]; memcpy(x, d, sizeof x); x[at] ^= 0xff; OpsMix t; (void)ops_mix_parse(x, n, 2, &t);
    }
    for (int k = 0; k < 10; k++) {
        int up = k & 1;   /* even kinds fall from 1 to 0, odd ones rise */
        assert(fabsf(ops_curve(k, 0) - !up) < 1e-5f && fabsf(ops_curve(k, 1) - up) < 1e-5f);
        for (int i = 1; i <= 20; i++) {
            float step = ops_curve(k, i / 20.f) - ops_curve(k, (i - 1) / 20.f);
            assert(up ? step >= -1e-5f : step <= 1e-5f);
        }
    }
}
/* The list rule with this test's own lists. */
static void list_test(void) {
    static const int words[3][6] = {{1, 2, 3, -1}, {4, 5, 6, 7, -1}, {8, 9, -1}};
    unsigned char raw[3][4 * (OPS_LIST_MAX + 1)]; const unsigned char *at[3]; OpsLists l;
    memset(raw, 0xff, sizeof raw);
    for (int c = 0; c < 3; c++) { at[c] = raw[c]; for (int i = 0; i < 6 && words[c][i] >= 0; i++) w32(raw[c] + 4 * i, (uint32_t)words[c][i]); }
    assert(ops_lists_parse(at, 10, &l) && l.loaded && l.count[0] == 3 && l.count[1] == 4 && l.count[2] == 2);
    OpsLists bad;
    assert(!ops_lists_parse(at, 9, &bad));                      /* record number out of range */
    w32(raw[2], 9); assert(!ops_lists_parse(at, 10, &bad)); w32(raw[2], 8);   /* twice the same */
    for (int i = 0; i <= OPS_LIST_MAX; i++) w32(raw[2] + 4 * i, (uint32_t)i);
    assert(!ops_lists_parse(at, 99, &bad));                     /* no end mark */
    at[1] = NULL; assert(!ops_lists_parse(at, 10, &bad));
    int rec[3], use[8];
    for (uint32_t seed = 0; seed < 500; seed++) {
        int own[5] = {1, 5, 20, 2, 3}, cls[5] = {0, 1, 2, 0, 0};
        assert(ops_assign_listed(&l, own, cls, 5, seed, rec, use) == 3);
        assert(rec[0] == 1 && rec[1] == 5 && (rec[2] == 8 || rec[2] == 9));      /* own, own, drawn */
        assert(use[0] == 0 && use[1] == 1 && use[2] == 2 && use[3] == 0 && use[4] == 0);   /* only record 1 suits class 0 */
        int same[5] = {2, 2, 20, 21, 3}, zero[5] = {0};         /* one class: a free place prefers an own, new record */
        assert(ops_assign_listed(&l, same, zero, 5, seed, rec, use) == 3 && rec[0] == 2);
        assert(rec[1] != rec[0] && rec[2] != rec[1] && rec[2] != rec[0]);
        assert(use[0] == 0 && use[1] == 1 && use[2] == 2 && use[3] == 0 && use[4] == 1);
        int late[3] = {30, 4, 31}, one[3] = {1, 1, 1};          /* the first listed car comes before the drawn ones */
        assert(ops_assign_listed(&l, late, one, 3, seed, rec, use) == 3 && rec[0] == 4 && use[1] == 0 && use[0] == 1 && use[2] == 2);
        int mixed[8], kind[8], n = 1 + (int)(seed % 8); uint32_t r = seed * 7919 + 1;
        for (int k = 0; k < n; k++) { r = r * 1103515245 + 12345; mixed[k] = (int)(r >> 16) % 12 - 1; kind[k] = (int)(r >> 24) % 3; }
        int count = ops_assign_listed(&l, mixed, kind, n, seed, rec, use), heard = 0;
        for (int k = 0; k < n; k++) {
            heard += mixed[k] >= 0;
            assert(mixed[k] < 0 ? use[k] == -1 : use[k] >= 0 && use[k] < count && ops_listed(&l, kind[k], rec[use[k]]));
        }
        assert(count == (heard < 3 ? heard : 3));
    }
}
static void rule_test(void) {
    int own[6] = {5, 5, 7, 9, 11, -1}, rec[3], use[6];
    assert(ops_assign(own, 6, rec, use) == 3 && rec[0] == 5 && rec[1] == 7 && rec[2] == 9);
    assert(use[0] == 0 && use[1] == 0 && use[2] == 1 && use[3] == 2 && use[4] == 0 && use[5] == 1);
    int none[2] = {-1, -1};
    assert(ops_assign(none, 2, rec, use) == 0 && use[0] == -1 && use[1] == -1);
    assert(ops_cutoff(3) == OPS_CUTOFF_OPEN && ops_cutoff(40) < 726 && ops_cutoff(10) < ops_cutoff(8));
    assert(ops_doppler(0) == 1 && ops_doppler(-30) > 1.05f && ops_doppler(30) < .96f);
    assert(ops_doppler(-1e6f) <= 1.2f && ops_doppler(1e6f) >= .8f);
    float lo = 2, hi = 0;
    for (int k = 0; k < 6; k++) { lo = fminf(lo, ops_detune(k)); hi = fmaxf(hi, ops_detune(k)); }
    assert(fabsf(lo - 15700 / 16000.f) < 1e-6f && fabsf(hi - 16200 / 16000.f) < 1e-6f);
    AiCar c = {0}; OpsDrive d = {0}; int gear = 0, shifts = 0;
    assert(opponent_revs(&d, &c, 1 / 60.f) == 0 && d.load == 0);
    for (int k = 0; k < 600; k++) {
        c.spd = 60.f * (float)k / 600 / PHYS_TICKRATE;
        float r = opponent_revs(&d, &c, 1 / 60.f);
        assert(r >= 0 && r <= 1 && d.gear >= gear); shifts += d.gear != gear; gear = d.gear;
    }
    assert(shifts == 4 && d.load == 1);
    float held = c.spd; opponent_revs(&d, &c, 1 / 120.f); assert(d.load == 1);   /* frame without a tick */
    c.spd = held * .98f; c.braking = 1; opponent_revs(&d, &c, 1 / 60.f); assert(d.load == 0);
}
/* A made-up traffic bank: three curves behind the reference list, then two short loops. */
static size_t mock_traffic(unsigned char *d) {
    memset(d, 0, 0x400); memcpy(d, "ABKC", 4); w32(d + 0x18, 0x200); w32(d + 0x34, 0x80);
    static const uint32_t slot[6] = {5, 0xa0, 0xa4, 0xa8, 0xac, 0xb0}, at[4] = {0xc0, 0xe0, 0x100, 0x120};
    for (int k = 0; k < 6; k++) w32(d + 0x80 + 4 * k, slot[k]);
    for (int k = 0; k < 4; k++) w32(d + 0xa0 + 4 * k, at[k]);
    float step = 2 / 1023.f, one = 1; uint32_t bits;
    memcpy(&bits, &step, 4);
    w32(d + 0xc0, 2 | 3 << 16); w32(d + 0xc8, 1023); w32(d + 0xcc, bits); w32(d + 0xd0, 0xf800 | 0x0000u << 16); w32(d + 0xd4, 0x400);
    w32(d + 0x120, 4 | 3 << 16); w32(d + 0x128, 1023); w32(d + 0x12c, bits); w32(d + 0x134, 16384); w32(d + 0x138, 32767);
    memcpy(&bits, &one, 4);
    w32(d + 0xe0, 2 | 2 << 16); w32(d + 0xe8, 1); w32(d + 0xec, bits); w32(d + 0xf0, 0x100);
    memcpy(d + 0x200, "BNKl", 4);
    for (int k = 0; k < 2; k++) {
        static const unsigned char pt[] = {'P', 'T', 0, 0, 0x85, 1, 56, 0x88, 2, 1, 0, 0xff};
        memcpy(d + 0x220 + 16 * k, pt, sizeof pt); d[0x220 + 16 * k + 10] = (unsigned char)(30 * k);
    }
    return 0x400;
}
static void traffic_test(void) {
    unsigned char d[0x400]; TrsBank b;
    size_t n = mock_traffic(d);
    assert(trs_parse(d, n, &b) && b.loop[0].at == 0x300 && b.loop[1].at == 0x31e && b.loop[1].frames == 56 && b.loop[0].rate == 22050);
    assert(trs_volume(&b, 0) == 0 && trs_volume(&b, 100) > .999f && trs_volume(&b, -20) == trs_volume(&b, 20));
    assert(fabsf(trs_volume(&b, 140 / 2.237f / 4) - .25f) < .002f);
    assert(fabsf(trs_rate(&b, 0, 0, 0) - (4096 - 2048 + 256) / 4096.f) < 1e-5f);
    assert(fabsf(trs_rate(&b, 1, 100, 0) - 1.25f) < 1e-5f);
    assert(trs_rate(&b, 0, 20, -20) > trs_rate(&b, 0, 20, 0) && trs_rate(&b, 0, 20, 20) < trs_rate(&b, 0, 20, 0));
    for (size_t cut = 0; cut < n; cut++) {
        unsigned char *q = malloc(cut ? cut : 1); assert(q);
        memcpy(q, d, cut); TrsBank t; (void)trs_parse(q, cut, &t); free(q);
    }
    for (size_t at = 0; at < n; at++) for (int bit = 0; bit < 8; bit++) {
        unsigned char *q = malloc(n); assert(q);
        memcpy(q, d, n); q[at] ^= (unsigned char)(1 << bit); TrsBank t;
        if (trs_parse(q, n, &t)) { (void)trs_volume(&t, 15); (void)trs_rate(&t, 1, 15, 3); }
        free(q);
    }
    int voice[TRS_VOICES] = {-1, -1, -1, -1, -1, -1}, fresh[TRS_VOICES]; float m[9] = {10, 80, -1, 20, 30, 40, 50, 60, 69};
    trs_assign(voice, fresh, m, 9);
    assert(voice[0] == 0 && voice[1] == 3 && voice[5] == 7 && fresh[5]);     /* six of seven, in order */
    m[3] = 71; trs_assign(voice, fresh, m, 9);
    assert(voice[0] == 0 && !fresh[0] && voice[1] == 8 && fresh[1] && voice[5] == 7);
    trs_assign(voice, fresh, m, 0);
    for (int v = 0; v < TRS_VOICES; v++) assert(voice[v] == -1);
}
static double render_traffic(const TrsBank *b, float mps, int calls) {
    static int16_t out[2048]; double e = 0;
    for (int k = 0; k < calls; k++) {
        audio_traffic_set(0, 1, trs_rate(b, 0, mps, 0), trs_volume(b, mps), 1);
        audio_cb(NULL, (Uint8 *)out, sizeof out);
        if (k >= calls / 2) for (int i = 0; i < 2048; i++) e += (double)out[i] * out[i];
    }
    return sqrt(e / (2048.0 * (calls - calls / 2)));
}
static double render(float gain, float pitch, float cutoff, int calls) {
    static int16_t out[2048]; double e = 0;
    for (int k = 0; k < calls; k++) {
        audio_opponent_set(0, .6f, 1, gain, pitch, cutoff);
        audio_cb(NULL, (Uint8 *)out, sizeof out);
        if (k >= calls / 2) for (int i = 0; i < 2048; i++) e += (double)out[i] * out[i];
    }
    return sqrt(e / (2048.0 * (calls - calls / 2)));
}
static void installed_test(const char *root) {
    const OpsMix *m = audio_opponent_mix(root);
    assert(m->loaded);
    printf("installed map: level %.2f dB, ahead %.0f m, side %.0f m, behind %.0f m, from the %s\n", m->level_db,
           m->far_m[0], m->far_m[1], m->far_m[2], m->from_player ? "player's car" : "camera");
    const char *cars[5] = {"SUPRA", "GOLF", "CIVIC", "HUMMER", "SKYLINE"};
    assert(audio_opponents_select(0, root, cars, 5) == 5);
    int banks = 0;
    for (int k = 0; k < OPS_RECORDS; k++) banks += opp_bank[k].idle.samples != NULL;
    assert(banks == 3);
    for (int k = 0; k < 5; k++) assert(opp_voice[k].bands.sample_mode);
    const OpsLists *lists = opponent_lists(root);
    printf("opponent record lists: %s\n", lists->loaded ? "from the executable" : "protected, each car keeps its own record");
    if (!lists->loaded) assert(opp_voice[3].bands.idle_band.samples == opp_voice[0].bands.idle_band.samples);
    const int16_t *kept = opp_bank[0].idle.samples;
    assert(audio_opponents_select(0, root, cars, 5) == 5 && opp_bank[0].idle.samples == kept);
    /* Remote drivetrain targets keep the opponent distance/level, while player two keeps its local level. */
    AiCar pose[5]; OpponentCar field[5];
    memset(pose,0,sizeof pose);
    const float cam[3]={0,0,0},look[3]={1,0,0};
    for(int k=0;k<5;k++) {
        pose[k].pos[0]=m->far_m[0]*.5f;
        field[k]=(OpponentCar){cars[k],&pose[k],1,1,.8f,.3f};
    }
    TyreNoise second_tyres={.control={{0,.5f,0},{0,.25f,0}}};
    OpponentLocal second={1,.4f,.6f,.2f,&second_tyres,12};
    opponent_audio_frame(0,root,field,5,cam,look,cam,1/60.0f,&second);
    float expected=powf(10,m->level_db/20)*ops_distance_gain(m,pose[0].pos[0],0);
    assert(opp_voice[0].revs==.8f && opp_voice[0].load==.3f && fabsf(opp_voice[0].gain-expected)<1e-6f);
    assert(opp_voice[1].revs==.4f && opp_voice[1].load==.6f && opp_voice[1].gain==1 && g_skid2==.2f && g_tyre[1][0][1]==.5f && g_tyre_mps[1]==12 && g_tyre_sides==1);
    pose[0].pos[0]=m->far_m[0]*2;
    opponent_audio_frame(0,root,field,5,cam,look,cam,1/60.0f,&second);
    assert(opp_voice[0].gain==0 && opp_voice[0].revs==.8f);
    field[0].present=0;
    opponent_audio_frame(0,root,field,5,cam,look,cam,1/60.0f,NULL);
    assert(opp_voice[0].gain==0 && g_skid2==0 && g_tyre[1][0][1]==0 && g_tyre_sides==2);
    g_engine.master_volume = 1; g_engine.sample_mode = 0; g_engine.hybrid = 0;
    /* the synthesized player engine stays below the opponent with its gain at zero */
    double quiet = render(0, 1, OPS_CUTOFF_OPEN, 40), near_ = render(1, 1, OPS_CUTOFF_OPEN, 40);
    double muffled = render(1, 1, 725, 40), off = render(0, 1, OPS_CUTOFF_OPEN, 40);
    printf("callback rms: silent %.0f, near %.0f, muffled %.0f, silent again %.0f\n", quiet, near_, muffled, off);
    assert(near_ > quiet * 1.2 && muffled < near_ && fabs(off - quiet) < quiet * .2 + 20);
    audio_opponent_set(0, .6f, 1, 1, 1, OPS_CUTOFF_OPEN);
    static int16_t out[2048];
    for (int k = 0; k < 60; k++) audio_cb(NULL, (Uint8 *)out, sizeof out);
    assert(opp_fresh == 0 && opp_voice[0].cur_gain < 1e-3f);   /* a host that stops updating fades out */
    Uint64 t = SDL_GetPerformanceCounter();
    for (int k = 0; k < 43; k++) {
        for (int v = 0; v < 5; v++) audio_opponent_set(v, .6f, 1, .5f, 1, 5000);
        opponents_render(g_mix, 1024, 1);
    }
    printf("five voices: %.1f%% of one core\n", 100.0 * (double)(SDL_GetPerformanceCounter() - t) / (double)SDL_GetPerformanceFrequency());
    const TrsBank *b = audio_traffic_open(0, root); const OpsMix *tm = audio_traffic_mix(root);
    assert(b->loaded && tm->loaded && !tm->from_player);
    printf("traffic: level %.2f dB, ahead %.0f m, loops %u and %u frames; rate %.2f standing, %.2f at 50 km/h, %.2f at 100 km/h; volume %.2f, %.2f, %.2f\n",
           tm->level_db, tm->far_m[0], b->loop[0].frames, b->loop[1].frames, trs_rate(b, 0, 0, 0), trs_rate(b, 0, 50 / 3.6f, 0),
           trs_rate(b, 0, 100 / 3.6f, 0), trs_volume(b, 0), trs_volume(b, 50 / 3.6f), trs_volume(b, 100 / 3.6f));
    double still = render_traffic(b, 0, 40), driving = render_traffic(b, 15, 40);
    printf("traffic callback rms: standing %.0f, 54 km/h %.0f\n", still, driving);
    assert(fabs(still - quiet) < quiet * .2 + 20 && driving > quiet * 1.5);
    for (int k = 0; k < 60; k++) audio_cb(NULL, (Uint8 *)out, sizeof out);
    assert(trf_voice[0].cur_gain < 1e-3f);
    assert(audio_opponents_select(0, root, NULL, 0) == 0 && !opp_bank[0].idle.samples);
}
int main(int argc, char **argv) {
    mix_test(); rule_test(); list_test(); traffic_test();
    if (argc > 1) installed_test(argv[1]);
    puts("opponent sound: map reader, distance law, sharing, revs, traffic passed");
    return 0;
}

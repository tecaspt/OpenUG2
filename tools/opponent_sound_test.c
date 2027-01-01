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
    /* The low-index arrival cannot claim a later departure in the same scan. */
    int occupied[TRS_VOICES]={1,2,3,4,5,6};
    float order[7]={10,10,10,10,10,10,70};
    trs_assign(occupied,fresh,order,7);
    assert(occupied[0]==1 && occupied[5]==-1 && !fresh[5]);
    trs_assign(occupied,fresh,order,7);
    assert(occupied[5]==0 && fresh[5]);
    /* Release the old car before an arrival, including an explicit respawn. */
    trs_assign_begin(occupied,fresh,7);
    assert(trs_assign_visit(occupied,fresh,1,-1)==-1 && occupied[0]==-1);
    assert(trs_assign_visit(occupied,fresh,1,1)==0 && fresh[0]);
    assert(trs_assign_visit(occupied,fresh,1,1)==0 && fresh[0]);
    assert(trs_assign_visit(occupied,fresh,1,NAN)==-1 && !fresh[0]);
    assert(trs_assign_visit(occupied,fresh,6,69)==0 && fresh[0]);
    assert(trs_assign_visit(occupied,fresh,6,70)==-1 && !fresh[0]);
    trs_assign_begin(occupied,fresh,0);
    for(int v=0;v<TRS_VOICES;v++) assert(occupied[v]==-1 && !fresh[v]);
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
        field[k]=(OpponentCar){cars[k],&pose[k],1,1,.8f,.3f,NULL,OPP_BOTTLE_OFF};
    }
    TyreNoise second_tyres={.control={{0,.5f,0},{0,.25f,0}}};
    OpponentLocal second={1,.4f,.6f,.2f,&second_tyres,12};
    opponent_audio_frame(0,root,field,5,cam,look,cam,1/60.0f,&second,-1,0);
    float expected=powf(10,m->level_db/20)*ops_distance_gain(m,pose[0].pos[0],0);
    assert(opp_voice[0].revs==.8f && opp_voice[0].load==.3f && fabsf(opp_voice[0].gain-expected)<1e-6f);
    assert(opp_voice[1].revs==.4f && opp_voice[1].load==.6f && opp_voice[1].gain==1 && g_skid2==.2f && g_tyre[1][0][1]==.5f && g_tyre_mps[1]==12 && g_tyre_sides==1);
    /* At 70 m straight ahead the engine remains audible but the bottle falls outside its own map range. */
    float saved_x=pose[2].pos[0];
    field[2].transmitted=0; pose[2].nos.active=1;
    for (int profile=0; profile<AUDIO_MIX_COUNT; profile++) {
        audio_mix_select(0,(AudioMixProfile)profile);
        const OpsMix *nos=audio_opponent_nitrous_mix();
        assert(nos->loaded && nos->far_m[0]==50);
        pose[2].pos[0]=70;
        opponent_audio_frame(0,root,field,5,cam,look,cam,1/60.0f,&second,-1,0);
        assert(opp_voice[2].burning && opp_voice[2].near_==0 && opp_voice[2].gain>0);
        pose[2].pos[0]=25;
        opponent_audio_frame(0,root,field,5,cam,look,cam,1/60.0f,&second,-1,0);
        assert(fabsf(opp_voice[2].near_-ops_distance_gain(nos,25,0))<1e-6f && opp_voice[2].near_>0);
        /* Network bottle uses the same range and the transmitted bank. */
        field[2].transmitted=1;
        for(int bank=OPP_BOTTLE_NORMAL;bank<=OPP_BOTTLE_STRONG;bank++) {
            field[2].remote_bottle=bank;
            pose[2].pos[0]=25;
            opponent_audio_frame(0,root,field,5,cam,look,cam,1/60.0f,&second,RIVAL_ROAD,0);
            assert(opp_voice[2].burning && opp_voice[2].strong==(bank==OPP_BOTTLE_STRONG));
            assert(fabsf(opp_voice[2].near_-ops_distance_gain(nos,25,0))<1e-6f && opp_voice[2].near_>0);
            pose[2].pos[0]=70;
            opponent_audio_frame(0,root,field,5,cam,look,cam,1/60.0f,&second,RIVAL_ROAD,0);
            assert(opp_voice[2].burning && opp_voice[2].near_==0 && opp_voice[2].gain>0);
        }
        field[2].transmitted=0;
    }
    audio_mix_select(0,AUDIO_MIX_ROAD);
    field[1].remote_bottle=OPP_BOTTLE_STRONG;
    opponent_audio_frame(0,root,field,5,cam,look,cam,1/60.0f,&second,RIVAL_ROAD,0);
    assert(!opp_voice[1].burning && opp_voice[1].gain==1); /* player two remains local */
    field[1].remote_bottle=OPP_BOTTLE_OFF;
    field[2].transmitted=1; pose[2].pos[0]=25;
    field[2].remote_bottle=OPP_BOTTLE_OFF;
    opponent_audio_frame(0,root,field,5,cam,look,cam,1/60.0f,&second,RIVAL_ROAD,0);
    assert(!opp_voice[2].burning); /* simulated nitrous must not leak into remote state */
    field[2].remote_bottle=OPP_BOTTLE_STRONG;
    opponent_audio_frame(0,root,field,5,cam,look,cam,1/60.0f,&second,RIVAL_ROAD,1);
    assert(!opp_voice[2].burning);
    opponent_audio_frame(0,root,field,5,cam,look,cam,1/60.0f,&second,-1,0);
    assert(!opp_voice[2].burning);
    field[2].remote_bottle=OPP_BOTTLE_STRONG+1;
    opponent_audio_frame(0,root,field,5,cam,look,cam,1/60.0f,&second,RIVAL_ROAD,0);
    assert(!opp_voice[2].burning);
    field[2].remote_bottle=OPP_BOTTLE_NORMAL;
    opponent_audio_frame(0,root,field,5,cam,look,cam,1/60.0f,&second,RIVAL_ROAD,0);
    assert(opp_voice[2].burning);
    field[2].remote_bottle=OPP_BOTTLE_OFF;
    opponent_audio_frame(0,root,field,5,cam,look,cam,0,&second,RIVAL_ROAD,0);
    assert(opp_voice[2].burning); /* pause retains the voice state */
    opponent_audio_frame(0,root,field,5,cam,look,cam,1/60.0f,&second,RIVAL_ROAD,0);
    assert(!opp_voice[2].burning);
    field[2].remote_bottle=OPP_BOTTLE_STRONG;field[2].present=0;
    opponent_audio_frame(0,root,field,5,cam,look,cam,1/60.0f,&second,RIVAL_ROAD,0);
    assert(!opp_voice[2].burning && !opp_voice[2].gain);
    field[2].present=1;field[2].remote_bottle=OPP_BOTTLE_OFF;
    opponent_audio_frame(0,root,field,5,cam,look,cam,1/60.0f,&second,RIVAL_ROAD,0);
    assert(!opp_voice[2].burning && opp_voice[2].gain>0);
    field[2].transmitted=0;pose[2].nos.active=1;pose[2].nos.strong=1;
    opponent_audio_frame(0,root,field,5,cam,look,cam,1/60.0f,&second,-1,1);
    assert(opp_voice[2].burning && opp_voice[2].strong); /* simulated path unchanged */
    field[2].transmitted=1; pose[2].nos.active=0; pose[2].pos[0]=saved_x;
    pose[0].pos[0]=m->far_m[0]*2;
    opponent_audio_frame(0,root,field,5,cam,look,cam,1/60.0f,&second,-1,0);
    assert(opp_voice[0].gain==0 && opp_voice[0].revs==.8f);
    field[0].present=0;
    opponent_audio_frame(0,root,field,5,cam,look,cam,1/60.0f,NULL,-1,0);
    assert(opp_voice[0].gain==0 && g_skid2==0 && g_tyre[1][0][1]==0 && g_tyre_sides==2);
    /* Measure one voice against the same background as the traffic check. */
    for (int k=1; k<5; k++) field[k].present=0;
    opponent_audio_frame(0,root,field,5,cam,look,cam,1/60.0f,NULL,-1,0);
    for (int k=0; k<5; k++) assert(!opp_voice[k].gain && !opp_voice[k].burning);
    g_engine.master_volume = 1; g_engine.sample_mode = 0; g_engine.hybrid = 0;
    /* the synthesized player engine stays below the opponent with its gain at zero */
    double quiet = render(0, 1, OPS_CUTOFF_OPEN, 40), near_ = render(1, 1, OPS_CUTOFF_OPEN, 40);
    /* the same moment twice: two recordings of one engine drift in and out of step */
    OpponentVoice moment = opp_voice[0]; struct EngineRules rules; assert(moment.bands.rules); rules = *moment.bands.rules;
    double open = render(.3f, 1, OPS_CUTOFF_OPEN, 40);
    opp_voice[0] = moment; *moment.bands.rules = rules;
    double muffled = render(.3f, 1, 725, 40), off = render(0, 1, OPS_CUTOFF_OPEN, 40);
    printf("callback rms: silent %.0f, near %.0f, a moment open %.0f and muffled %.0f, silent again %.0f\n", quiet, near_, open, muffled, off);
    assert(near_ > quiet * 1.2 && muffled < open && fabs(off - quiet) < quiet * .2 + 20);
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
/* CPU eligibility and the spatial callback use installed turbo banks and mix maps. */
static void rival_turbo_host_test(const char *root) {
    SfxGame *game=sfg_create_builtin(root,44100); assert(game);
    g_sfx_game=game; g_engine.master_volume=1; g_audio_spatial_enabled=1; output_channels=2;
    audio_mix_select(0,AUDIO_MIX_ROAD);
    AiCar car={0}; car.has_powertrain=1; car.powertrain.has_secondary_torque=1;
    car.powertrain.gearbox[0].gear_count=5; car.sound_reference_mps=70;
    car.pos[1]=8; car.spd=car.vel[0]=10.f/PHYS_TICKRATE; car.previous_mps[0]=8;
    car.support.ax[0]=1.25f; car.support.ax[2]=-1.25f;
    car.turn_rate=car.spd/2.5f;
    RivalMotion sample=opponent_motion(&car,RIVAL_DRIFT,0);
    assert(fabsf(sample.steering-45)<.001f && fabsf(sample.change-2)<.001f && sample.mode==RIVAL_DRIFT);
    car.turn_rate=0;
    OpponentCar field={"LANCEREVO8",&car,1,0,0,0,NULL,OPP_BOTTLE_OFF};
    const float cam[3]={0,0,0},look[3]={1,0,0};
    for (int i=0;i<120;i++) opponent_audio_frame(0,root,&field,1,cam,look,cam,1/60.f,NULL,RIVAL_ROAD,0);
    assert(game->rival_turbo[0].enabled && opp_voice[0].motor.gear>=2);
    double left=0,right=0;
    memset(g_mix,0,2048*sizeof *g_mix); mix_rival_effects(game,1024);
    for (int i=0;i<1024;i++) { left+=fabsf(g_mix[2*i]); right+=fabsf(g_mix[2*i+1]); }
    assert(left>0 && right==0);
    car.pos[1]=1000;
    for (int i=0;i<8;i++) opponent_audio_frame(0,root,&field,1,cam,look,cam,1/60.f,NULL,RIVAL_ROAD,0);
    /* A gain change ramps over the first 5 ms of actual samples. */
    memset(g_mix,0,2048*sizeof *g_mix); mix_rival_effects(game,1024);
    for (int i=2*(44100*SFX_GAIN_RAMP_MS/1000);i<2048;i++) assert(g_mix[i]==0);
    car.pos[1]=8; car.powertrain.has_secondary_torque=0;
    opponent_audio_frame(0,root,&field,1,cam,look,cam,1/60.f,NULL,RIVAL_ROAD,0);
    assert(!game->rival_turbo[0].enabled);
    car.powertrain.has_secondary_torque=1; field.transmitted=1;
    opponent_audio_frame(0,root,&field,1,cam,look,cam,1/60.f,NULL,RIVAL_ROAD,0);
    assert(!game->rival_turbo[0].enabled);
    field.transmitted=0; OpponentLocal local={.index=0};
    opponent_audio_frame(0,root,&field,1,cam,look,cam,1/60.f,&local,RIVAL_ROAD,0);
    assert(!game->rival_turbo[0].enabled);
    field.present=0;
    opponent_audio_frame(0,root,&field,1,cam,look,cam,1/60.f,NULL,RIVAL_ROAD,0);
    assert(!game->rival_turbo[0].enabled);
    field.present=1; car.sound_reference_mps=0;
    opponent_audio_frame(0,root,&field,1,cam,look,cam,1/60.f,NULL,RIVAL_ROAD,0);
    assert(!game->rival_turbo[0].enabled);
    car.sound_reference_mps=70;
    opponent_audio_frame(0,root,&field,1,cam,look,cam,1/60.f,NULL,-1,0);
    assert(!game->rival_turbo[0].enabled);
    opponent_audio_frame(0,root,&field,1,cam,look,cam,1/60.f,NULL,RIVAL_ROAD,1);
    assert(opp_voice[0].motor.demand.state==1);
    opp_fresh=80; memset(g_mix,0,2048*sizeof *g_mix); mix_rival_effects(game,1024);
    assert(!game->rival_turbo[0].enabled && !opp_voice[0].motor.gear);
    for (int i=0;i<2048;i++) assert(g_mix[i]==0);
    audio_opponents_select(0,root,NULL,0); g_sfx_game=NULL; sfg_destroy(game);
    output_channels=1; g_audio_spatial_enabled=0;
}
static void rival_tyre_host_test(const char *root) {
    SfxGame *game=sfg_create_builtin(root,44100); assert(game);
    g_sfx_game=game; g_audio_spatial_enabled=1; output_channels=2;
    g_sfx_master=g_tire_gain=1;
    const float cam[3]={0,0,0},look[3]={1,0,0};
    AiCar car={0}; car.pos[1]=-5;
    RivalTyrePose pose={.speed=20,.forward=18,.angle=.6f,.contact_mask=15,.ground={1,1,1,1}};
    OpponentCar field={"240SX",&car,1,0,0,0,&pose,OPP_BOTTLE_OFF};
    for (int mode=RIVAL_ROAD;mode<=RIVAL_DRIFT;mode++) {
        audio_mix_select(0,mode==RIVAL_DRIFT?AUDIO_MIX_DRIFT:AUDIO_MIX_ROAD);
        pose.contact_mask=15;
        for (int i=0;i<4;i++) pose.ground[i]=1;
        double left=0,right=0;
        for (int j=0;j<90;j++) {
            opponent_audio_frame(0,root,&field,1,cam,look,cam,1/60.f,NULL,mode,0);
            memset(g_mix,0,1470*sizeof *g_mix); mix_rival_effects(game,735);
            for (int i=0;i<735;i++) { left+=fabsf(g_mix[2*i]); right+=fabsf(g_mix[2*i+1]); }
        }
        assert(!game->rival_turbo[0].enabled && game->rival_tyre[0].enabled);
        const SfgRivalTyreInput *in=&game->rival_tyre[0].input;
        assert(in->bank==(mode==RIVAL_DRIFT?TYS_DRIFT:TYS_ROAD));
        assert(in->limit==(mode==RIVAL_DRIFT?445.f:306.f)/1024 && !in->spin && !in->side);
        assert(in->gain[1]>0 && in->loose==0 && fabsf(in->speed*2.237f-44)<.001f);
        printf("rival tyre bank %d, absolute stereo sums %.6g %.6g\n",in->bank,left,right);
        assert(right>0 && left<right*1e-6);
        float road=in->gain[1];
        pose.contact_mask=10;   /* only the right wheels */
        opponent_audio_frame(0,root,&field,1,cam,look,cam,1/60.f,NULL,mode,0);
        assert(in->gain[1]==0 && in->limit>0);
        pose.contact_mask=4;
        for (int i=0;i<4;i++) pose.ground[i]=14;
        opponent_audio_frame(0,root,&field,1,cam,look,cam,1/60.f,NULL,mode,0);
        assert(fabsf(in->gain[1]/road-11579.f/32767)<1e-6f);
        pose.ground[0]=pose.ground[2]=8;
        opponent_audio_frame(0,root,&field,1,cam,look,cam,1/60.f,NULL,mode,0);
        assert(in->loose && fabsf(in->gain[1]/road-11579.f/32767)<1e-6f);
        car.pos[1]=-200;
        opponent_audio_frame(0,root,&field,1,cam,look,cam,1/60.f,NULL,mode,0);
        assert(!in->gain[1]);
        car.pos[1]=-5; field.transmitted=1;
        opponent_audio_frame(0,root,&field,1,cam,look,cam,1/60.f,NULL,mode,0);
        assert(!game->rival_tyre[0].enabled && !opp_voice[0].surface.started);
        field.transmitted=0;
    }
    audio_mix_select(0,AUDIO_MIX_ROAD);
    audio_opponents_select(0,root,NULL,0); g_sfx_game=NULL; sfg_destroy(game);
    output_channels=1; g_audio_spatial_enabled=0;
}
/* Wheel-driven controls keep history per rival and clear it with the slot. */
static void rival_wheel_host_test(const char *root) {
    SfxGame *game=sfg_create_builtin(root,44100); assert(game);
    g_sfx_game=game; g_sfx_master=g_tire_gain=1;
    const float cam[3]={0,0,0},look[3]={1,0,0};
    AiCar car[2]={0}; car[0].pos[0]=car[1].pos[0]=5;
    RivalSkidInput wheels={0};
    for (int i=0;i<4;i++) wheels.wheel[i].spin=8;
    RivalTyrePose pose[2]={{.speed=20,.forward=18,.contact_mask=15,.ground={1,1,1,1},.wheels=&wheels},
                           {.speed=20,.forward=18,.contact_mask=15,.ground={1,1,1,1}}};
    OpponentCar field[2]={{"CIVIC",&car[0],1,0,0,0,&pose[0],OPP_BOTTLE_OFF}, {"CIVIC",&car[1],1,0,0,0,&pose[1],OPP_BOTTLE_OFF}};
    for(int i=0;i<20;i++) opponent_audio_frame(0,root,field,2,cam,look,cam,1/60.f,NULL,RIVAL_ROAD,0);
    assert(game->rival_tyre[0].enabled && game->rival_tyre[0].input.spin>0);
    assert(game->rival_tyre[1].enabled && game->rival_tyre[1].input.spin==0);
    pose[0].wheels=NULL;
    for(int i=0;i<8;i++) opponent_audio_frame(0,root,field,2,cam,look,cam,1/60.f,NULL,RIVAL_ROAD,0);
    assert(game->rival_tyre[0].input.spin==0);
    pose[0].wheels=&wheels;
    for(int i=0;i<8;i++) opponent_audio_frame(0,root,field,2,cam,look,cam,1/60.f,NULL,RIVAL_ROAD,0);
    assert(game->rival_tyre[0].input.spin>0);
    field[0].present=0;
    opponent_audio_frame(0,root,field,2,cam,look,cam,1/60.f,NULL,RIVAL_ROAD,0);
    assert(!game->rival_tyre[0].enabled && opp_voice[0].skid.next==0);
    field[0].present=1; pose[0].wheels=NULL;
    opponent_audio_frame(0,root,field,2,cam,look,cam,1/60.f,NULL,RIVAL_ROAD,0);
    assert(game->rival_tyre[0].input.spin==0);
    pose[0].wheels=&wheels;
    for(int i=0;i<5;i++) opponent_audio_frame(0,root,field,2,cam,look,cam,1/60.f,NULL,RIVAL_ROAD,0);
    float spin=game->rival_tyre[0].input.spin; assert(spin>0);
    pose[0].wheels=NULL;
    opponent_audio_frame(0,root,field,2,cam,look,cam,0,NULL,RIVAL_ROAD,0);
    assert(game->rival_tyre[0].input.spin==spin);
    field[0].name="LANCEREVO8";
    opponent_audio_frame(0,root,field,2,cam,look,cam,1/60.f,NULL,RIVAL_ROAD,0);
    assert(game->rival_tyre[0].enabled && game->rival_tyre[0].input.spin==0);
    /* A large V8 and an SUV both use class 2. The same 2 m/s side sum
     * clears the road threshold and stays below the Drift threshold. */
    for(int i=0;i<4;i++)wheels.wheel[i].spin=1;
    pose[0].angle=.6f; pose[0].wheels=&wheels;
    const char *heavy[]={"GTO","NAVIGATOR"};
    for(int j=0;j<2;j++) {
        field[0].name=heavy[j];
        for(int i=0;i<5;i++)opponent_audio_frame(0,root,field,2,cam,look,cam,1/60.f,NULL,RIVAL_ROAD,0);
        const SfgRivalTyreInput *in=&game->rival_tyre[0].input;
        assert(opp_voice[0].sound_class==2 && in->bank==TYS_ROAD_HEAVY);
        assert(in->spin==104.f/1024 && in->limit==rival_tyre_body(18,.6f,0,1));
        for(int i=0;i<5;i++)opponent_audio_frame(0,root,field,2,cam,look,cam,1/60.f,NULL,RIVAL_DRIFT,0);
        assert(in->bank==TYS_DRIFT_HEAVY && in->spin==0 && in->limit==rival_tyre_body(18,.6f,1,1));
        assert(game->rival_tyre[1].input.bank==TYS_DRIFT && !game->rival_tyre[1].input.spin);
    }
    reset_rival_effects(); assert(!opp_voice[0].skid.next && !opp_voice[1].skid.next);
    audio_opponents_select(0,root,NULL,0); g_sfx_game=NULL; sfg_destroy(game);
}
static void spatial_test(void) {
    /* Cold Free Run, solo grid, split race, then return to Free Run. */
    assert(opponent_spatial(0,18,0,0));
    assert(opponent_spatial(1,3,-1,0));
    assert(!opponent_spatial(1,3,0,0));
    assert(!opponent_spatial(1,3,2,0));
    assert(opponent_spatial(0,18,2,0));
    assert(opponent_spatial(1,0,0,0));
    assert(opponent_spatial(1,3,3,0));
    assert(!opponent_spatial(0,18,0,1));
    assert(!opponent_spatial(1,3,-1,1));
}
int main(int argc, char **argv) {
    spatial_test();
    mix_test(); rule_test(); list_test(); traffic_test();
    if (argc > 1) { installed_test(argv[1]); rival_turbo_host_test(argv[1]); rival_tyre_host_test(argv[1]); rival_wheel_host_test(argv[1]); }
    puts("opponent sound: map reader, distance law, sharing, revs, traffic passed");
    return 0;
}

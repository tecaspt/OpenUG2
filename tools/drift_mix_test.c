/* Offline gameplay mix selection and map parsing checks. */
#include <SDL.h>
#include <assert.h>
#ifdef NDEBUG
#error assertions required
#endif
static int locked, locks, unlocks;
static void lock_device(SDL_AudioDeviceID device) { assert(device && !locked); locked = 1; locks++; }
static void unlock_device(SDL_AudioDeviceID device) { assert(device && locked); locked = 0; unlocks++; }
#define SDL_LockAudioDevice lock_device
#define SDL_UnlockAudioDevice unlock_device
#include "../src/audio.c"
#include "../src/sfx_game.c"

static unsigned char data[4096];
static size_t pos;
static void word(uint32_t v) {
    assert(pos + 4 <= sizeof data);
    for (int i = 0; i < 4; i++) data[pos++] = (unsigned char)(v >> (8 * i));
}
static void set(size_t at, uint32_t v) { size_t save = pos; pos = at; word(v); pos = save; }
static uint32_t cb(unsigned v) { return v << 16 | 0xd8f0; }
static void header(unsigned id) {
    size_t base = pos; set(0x10 + 4 * id, (uint32_t)base);
    for (int i = 0; i < 8; i++) word(i ? ~0u : id);
}
static void section(size_t base, unsigned slot, unsigned count) {
    set(base + 4 * slot, (uint32_t)(pos - base));
    word(count); word(0); word(0); word(0);
}
static void synthetic(void) {
    memset(data, 0, sizeof data); pos = 0;
    for (int i = 0; i < 16; i++) word(~0u);
    size_t base = pos; header(0);
    section(base, 3, 1); word(0xd0000002); word(cb(0));
    section(base, 4, 1); word(0xc0010001); word(cb(1000)); word(0x40000010);
    size_t ref = pos; word(0x30000002);
    base = pos; header(1);
    section(base, 4, 3);
    word(0xc0000100); word(cb(600)); word(0x40010000);
    word(0xc0000106); word(cb(900)); word(0x40010060);
    word(0xc0000107); word(cb(1600)); word(0x40010070);
    set(base + 20, (uint32_t)(pos - base));
    word(0xe0010603); word(0xe000ff38); word(0xe101ff38); word(0xe002ff38);
    word(0xe0010702); word(0xe0000000); word(0xe1010000);
    for (unsigned id = 2; id <= 3; id++) {
        base = pos; header(id);
        section(base, 2, 1); word(0x80000000); word(0x90001000); word(0);
        for (int i = 0; i < 4; i++) word(100u << 16 | 1);
        section(base, 4, 1); word(0xc0000000 | id << 8); word(cb(800)); word(0x40000000 | id << 16);
    }
    GameplayMix mix = {0};
    assert(parse_game_mix(&mix, data, pos));
    assert(mix.levels.loaded && mix.car[2].loaded && mix.car[3].loaded);
    assert(!mix.rival_turbo.distance.loaded && !mix.rival_tyres.distance.loaded);
    set(ref, 0x30000003);  /* valid section, missing bus */
    mix_available[AUDIO_MIX_DRIFT] = parse_game_mix(&game_profiles[AUDIO_MIX_DRIFT], data, pos);
    assert(!mix_available[AUDIO_MIX_DRIFT]);
    audio_mix_select(1, AUDIO_MIX_DRIFT);
    assert(game_mix == &game_profiles[AUDIO_MIX_ROAD]);
    set(ref, 0x30000002);
    assert(!parse_game_mix(&mix, data, 0));
    assert(!parse_game_mix(&mix, data, 32));
    assert(!parse_game_mix(&mix, data, pos - 4));
    unsigned char save = data[0x10]; data[0x10] = 0xff;
    assert(!parse_game_mix(&mix, data, pos)); data[0x10] = save;
}
static void selection(void) {
    assert(game_mix == &game_profiles[AUDIO_MIX_ROAD]);
    audio_mix_select(1, AUDIO_MIX_DRIFT);
    assert(game_mix == &game_profiles[AUDIO_MIX_ROAD] && locks == 0);
    for (int p = AUDIO_MIX_DRIFT; p < AUDIO_MIX_COUNT; p++) mix_available[p] = 1;
    mix_available[AUDIO_MIX_DRAG] = 0;
    audio_mix_select(1, AUDIO_MIX_DRAG);
    assert(game_mix == &game_profiles[AUDIO_MIX_ROAD] && locks == 0);
    for (int p = AUDIO_MIX_DRIFT; p < AUDIO_MIX_COUNT; p++) {
        if (p == AUDIO_MIX_DRAG) continue;
        int before = locks;
        audio_mix_select(1, p);
        assert(game_mix == &game_profiles[p] && locks == before + 1 && unlocks == locks);
        assert(audio_opponent_mix(NULL) == &game_profiles[p].car[2]);
        assert(audio_traffic_mix(NULL) == &game_profiles[p].car[3]);
        audio_mix_select(1, p); assert(locks == before + 1);
        audio_mix_select(1, AUDIO_MIX_DRAG);
        assert(game_mix == &game_profiles[AUDIO_MIX_ROAD] && locks == before + 2 && unlocks == locks);
        audio_mix_select(1, AUDIO_MIX_ROAD); assert(locks == before + 2);
    }
    mix_available[AUDIO_MIX_DRAG] = 1;
    int before = locks;
    audio_mix_select(0, AUDIO_MIX_DRAG);
    assert(game_mix == &game_profiles[AUDIO_MIX_DRAG] && locks == before);
    audio_mix_select(0, AUDIO_MIX_COUNT);
    assert(game_mix == &game_profiles[AUDIO_MIX_ROAD] && locks == before && !locked);
    audio_mix_select(1, -1);
    assert(game_mix == &game_profiles[AUDIO_MIX_ROAD] && locks == before);
    for (int p = AUDIO_MIX_DRIFT; p < AUDIO_MIX_COUNT; p++) mix_available[p] = 0;
}
static float db_ratio(float a, float b) { assert(a > 0 && b > 0); return 20 * log10f(a / b); }
static void assert_db(float actual, float expected) { assert(fabsf(actual - expected) < .02f); }
/* Run the same slide through the gameplay mixer on two fresh sets of
 * voices. Measure only the tyre signal before the output peak guard. */
static double slide_energy(const char *root, int heavy, int profile) {
    audio_mix_select(0, profile);
    g_sfx_game = sfg_create_builtin(root, 44100);
    assert(g_sfx_game && (sfg_groups(g_sfx_game) & SFG_HAS_SKID));
    g_engine.master_volume = 0;
    g_tyre_bank[0] = tys_select(heavy ? 2 : 0, 1);
    output_channels = 2;
    double sum = 0;
    int peak = 0;
    for (int tick = 0; tick < 240; tick++) {
        TyreNoise n;
        float angle = tick >= 60 && tick < 180 ? .4f : 0;
        tyre_drift_body(&n, 15 * cosf(angle), angle, heavy);
        audio_tyres(0, &n, 15);
        audio_game_mix(735);
        for (int k = 0; k < 735; k++) {
            double sample = g_mix[2*k];
            assert(isfinite(sample) && sample == g_mix[2*k+1]);
            if (tick < 60 || tick >= 225) assert(sample == 0);
            sum += sample * sample;
            if (fabs(sample) > peak) peak = (int)fabs(sample);
        }
    }
    assert(peak > 0 && peak < 32767 && !sfg_tyre_voices(g_sfx_game));
    sfg_destroy(g_sfx_game);
    g_sfx_game = NULL;
    return sum;
}
static void installed(const char *root) {
    static const float delta[AUDIO_MIX_COUNT][6] = {
        {0, 0, 0, 0, 0, 0}, {3, 0, -1, 1, 1, 4},
        {-3, -6, 3, -3, -3, 0}, {0, -6, 0, 0, 0, 0}
    };
    audio_mix_levels_load(root);
    const GameplayMix *road = &game_profiles[AUDIO_MIX_ROAD];
    assert(game_mix == road && road->levels.loaded && road->car[2].loaded && road->car[3].loaded);
    for (int p = AUDIO_MIX_ROAD; p < AUDIO_MIX_COUNT; p++) {
        const GameplayMix *mix = &game_profiles[p];
        assert((p == AUDIO_MIX_ROAD || mix_available[p]) && mix->levels.loaded &&
               mix->car[2].loaded && mix->car[3].loaded);
        assert(mix->rival_turbo.distance.loaded && mix->rival_tyres.distance.loaded);
        for (int k = 0; k < 3; k++) {
            assert(mix->rival_turbo.gain[k] > 0);
            assert(mix->rival_tyres.gain[k] > 0);
        }
        assert_db(db_ratio(mix->levels.skid, road->levels.skid), delta[p][0]);
        assert_db(db_ratio(mix->levels.road, road->levels.road), delta[p][1]);
        assert_db(db_ratio(mix->levels.engine, road->levels.engine), delta[p][2]);
        assert_db(db_ratio(mix->levels.music, road->levels.music), delta[p][3]);
        assert_db(mix->car[2].level_db - road->car[2].level_db, delta[p][4]);
        assert_db(mix->car[3].level_db - road->car[3].level_db, delta[p][5]);
        audio_mix_select(0, p);
        assert(game_mix == mix && audio_opponent_mix(NULL) == &mix->car[2]);
        assert(audio_traffic_mix(NULL) == &mix->car[3]);
    }
    for (int heavy = 0; heavy <= 1; heavy++) {
        double base = slide_energy(root, heavy, AUDIO_MIX_ROAD);
        for (int p = AUDIO_MIX_DRIFT; p < AUDIO_MIX_COUNT; p++) {
            double scaled = slide_energy(root, heavy, p);
            assert_db((float)(10 * log10(scaled / base)), delta[p][0]);
            assert(slide_energy(root, heavy, AUDIO_MIX_ROAD) == base);
        }
    }
}
int main(int argc, char **argv) {
    selection(); synthetic();
    if (argc > 1) installed(argv[1]);
    else puts("drift mix: installed checks skipped");
    puts("drift mix: PASS"); return 0;
}

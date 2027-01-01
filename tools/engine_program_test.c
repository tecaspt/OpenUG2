/* The mixing rules of an engine bank (src/engine_program.h). A made-up bank checks every step and that
 * damaged files are refused; argv[1], the game folder, checks the player's own banks. */
#include <assert.h>
#include <stdio.h>
#include "engine_program.h"

enum { CODE = 0x100, VALUES = 0x200, SIZE = 0x140, CURVE = VALUES + SIZE, PART = 0x400, NODE = 0xc0 };
static unsigned char bank[PART + 64];
static void put(int a, int32_t v) { memcpy(bank + a, &v, 4); }
static int at;
static void code(const unsigned char *b, int n) { memcpy(bank + at, b, (size_t)n); at += n; }
#define CODE_(...) do { static const unsigned char b[] = { __VA_ARGS__ }; code(b, sizeof b); } while (0)

/* pitch = revs; volume = the curve of revs, or 9 when load is above 500 */
static void build(void) {
    memset(bank, 0, sizeof bank);
    memcpy(bank, "ABKC", 4); put(0x18, PART); put(0x1c, 0x5c);
    bank[0x5c + 0x24] = 1; put(0x5c + 0x28, CODE); put(0x5c + 0x2c, VALUES); put(0x5c + 0x30, SIZE); put(0x5c + 0x3c, NODE);
    at = CODE;
    CODE_(0x56);                                        /* values start at +0x18 */
    CODE_(0x8b, 0x74, 0x24, 0x08);
    CODE_(0x8b, 0x46, 0x2c);                            /* revs: 0x44 - 0x18 */
    CODE_(0x89, 0x86, NODE + 0x24 - 0x18, 0, 0, 0);
    CODE_(0x89, 0x46, 0x68 + 12);                       /* the curve's input, block at 0x80 */
    CODE_(0x83, 0xc6, 0x68, 0x56);
    CODE_(0xe8, 15, 0, 0, 0);
    CODE_(0x89, 0x46, 0x20, 0x83, 0xc6, 0x20);          /* 0xa0: two numbers to compare */
    CODE_(0x8b, 0x4e, 0x04, 0x8b, 0x06);
    CODE_(0x89, 0x46, NODE + 0x30 - 0xa0);
    CODE_(0x8b, 0x46, 0x4c - 0xa0 + 0x00);              /* load */
    CODE_(0x3b, 0xc1, 0x7c, 0x06);
    CODE_(0x8b, 0x46, 0x08, 0x89, 0x46, NODE + 0x30 - 0xa0);
    CODE_(0x83, 0xc4, 0x04, 0x5e, 0xc3);
    put(VALUES + 0x80, CURVE); put(VALUES + 0x84, -1);
    put(VALUES + 0xa4, 500); put(VALUES + 0xa8, 9);
    put(VALUES + NODE + 20, 4); put(VALUES + NODE + 24, 1);
    bank[CURVE] = 2; bank[CURVE + 2] = 3; put(CURVE + 4, 1000); put(CURVE + 8, 3000);
    float f = 1 / 1000.0f; memcpy(bank + CURVE + 12, &f, 4);
    int16_t v[3] = { 0, 8000, 32000 }; memcpy(bank + CURVE + 16, v, sizeof v);
}

static void made_up(void) {
    build();
    EngineProgram *p = ep_load(bank, sizeof bank); assert(p);
    static EngineProgramState s;
    static const int want[][3] = { {500, 0, 0}, {1500, 0, 4000}, {2500, 0, 20000}, {9000, 0, 32000}, {2500, 600, 9} };
    ep_reset(&s, p);
    for (unsigned k = 0; k < sizeof want / sizeof *want; k++) {
        ep_input(&s, p, EP_IN_REVS, want[k][0]); ep_input(&s, p, EP_IN_LOAD, want[k][1]); ep_tick(&s, p);
        EpVoice v = ep_voice(&s, p, 0);
        assert(!s.bad && v.recording == 4 && v.on);
        assert(fabsf(v.pitch - (float)want[k][0] / 4096) < 1e-5f && fabsf(v.volume - (float)want[k][2] / 32767) < 1e-5f);
    }
    ep_free(p);
    /* every single damaged byte is refused or runs without leaving its memory */
    int refused = 0;
    for (int k = 0; k < PART; k++) for (int x = 1; x < 256; x += 42) {
        build(); bank[k] ^= (unsigned char)x;
        p = ep_load(bank, sizeof bank);
        if (!p) { refused++; continue; }
        ep_reset(&s, p); for (int t = 0; t < 4; t++) ep_tick(&s, p);
        ep_free(p);
    }
    build(); assert(refused > 100 && !ep_load(bank, 0x200) && !ep_load(bank, 3));
}

/* the building blocks with memory */
static void blocks(void) {
    build();
    EngineProgram *p = ep_load(bank, sizeof bank); assert(p);
    static EngineProgramState s; ep_reset(&s, p);
    int a = 0x100;
    ep_put(&s, p, a + 16, 100); ep_put(&s, p, a + 20, 4096); ep_put(&s, p, a + 24, 1000);   /* 1000 in 100 ms */
    int seen[6]; for (int k = 0; k < 6; k++) seen[k] = ep_call(&s, p, 29, a);
    assert(seen[0] == 200 && seen[1] == 400 && seen[4] == 1000 && seen[5] == 1000);
    memset(s.mem + a, 0, 32);
    ep_put(&s, p, a, 10); ep_put(&s, p, a + 4, 20); ep_put(&s, p, a + 8, 0); ep_put(&s, p, a + 12, 5);
    static const int in[] = { 7, 12, 8, 3, 8 }, out[] = { 0, 1, 1, 0, 0 };
    for (int k = 0; k < 5; k++) { ep_put(&s, p, a + 20, in[k]); assert(ep_call(&s, p, 10, a) == out[k]); }
    memset(s.mem + a, 0, 32);
    ep_put(&s, p, a, 2); assert(!ep_call(&s, p, 13, a)); ep_put(&s, p, a + 8, -1); assert(ep_call(&s, p, 13, a) == 1);
    memset(s.mem + a, 0, 32);
    ep_put(&s, p, a, 7); assert(ep_call(&s, p, 25, a) == 0); ep_put(&s, p, a, INT32_MIN); ep_put(&s, p, a + 4, -1); (void)ep_call(&s, p, 25, a);
    ep_free(p);
}

static int installed(const char *root) {
    int have = 0;
    for (int n = 0; n < 41; n++) for (int kind = 0; kind < 2; kind++) {
        static unsigned char d[2 << 20]; char path[1024];
        snprintf(path, sizeof path, "%s/SOUND/ENGINE/CAR_%02d_ENG_MB_%s.abk", root, n, kind ? "SPU" : "EE");
        FILE *f = fopen(path, "rb"); if (!f) continue;
        long len = (long)fread(d, 1, sizeof d, f); fclose(f);
        EngineProgram *p = ep_load(d, len); static EngineProgramState s;
        if (!p) { printf("%s: rules refused\n", path); assert(0); }
        have++;
        for (int load = 0; load <= 1024; load += 1024) for (int revs = 1000; revs <= 5000; revs += 500) {
            ep_reset(&s, p); ep_input(&s, p, EP_IN_REVS, revs); ep_input(&s, p, EP_IN_LOAD, load);
            for (int t = 0; t < 50; t++) ep_tick(&s, p);
            float open = 0, closed = 0;
            for (int k = 0; k < p->voices; k++) {
                EpVoice v = ep_voice(&s, p, k);
                if (!v.on || v.recording > 6) continue;
                if (v.recording > 3) open += v.volume; else closed += v.volume;
                assert(v.volume < 0.01f || v.pitch > 0.05f);
            }
            assert(!s.bad && (load ? open > 0.1f && closed < 0.05f : closed > 0.1f && open < 0.05f));
        }
        ep_free(p);
    }
    return have;
}

int main(int argc, char **argv) {
    made_up(); blocks();
    int n = argc > 1 ? installed(argv[1]) : 0;
    printf(n ? "engine-program-test: ok, %d installed banks\n" : "engine-program-test: ok, installed banks NOT RUN\n", n);
    return 0;
}

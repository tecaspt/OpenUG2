#include "fe_cover_setup.h"
#include "fe_cover_clock.h"
#include <stdio.h>
#include <string.h>

static int checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x); } } while (0)
static void put(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
int main(void) {
    CHECK(fe_cover_seed(0x100000000ull,10000000ull)==0x12345678u);
    CHECK(fe_cover_seed(0x100000000ull,1000000000ull)==0x1a345678u);
    CHECK(fe_cover_seed(0x100000000ull,35791394ull)==0x12345678u);
    CHECK(fe_cover_seed(0x100000000ull,35791395ull)==0x92345678u);
    CHECK(fe_cover_seed(0x100000000ull,0)==0x12345678u);
    uint8_t data[0x110c + 2 * 0x68] = {0};
    uint8_t *first = data + 0x110c, *selected = first + 0x68;
    put(data + 8, 2); put(first, 111); put(first + 0x20, 0xabcdef01u);
    put(selected, 222);
    const unsigned counts[] = {3, 2, 3, 0, 2, 1};
    for (unsigned i = 0; i < 6; i++) put(selected + 8 + 4*i, counts[i]);
    put(selected + 0x20, 100); put(selected + 0x24, 101); put(selected + 0x28, 102);
    put(selected + 0x2c, 200); put(selected + 0x30, 201);
    put(selected + 0x34, 300); put(selected + 0x38, 301); put(selected + 0x3c, 302);
    put(selected + 0x48, 400);
    put(selected + 0x54, 500); put(selected + 0x58, 501);
    put(selected + 0x60, 600);
    uint32_t state = 7, out[4] = {0};
    CHECK(fe_cover_layers(data, sizeof data, 222, &state, out));
    CHECK(out[0] == 101 && out[1] == 200 && out[2] == 301 && out[3] == 400);
    CHECK(state == 0x7eb5dc48u);
    uint32_t choices[6], same_state = 7;
    CHECK(fe_cover_choices(data, sizeof data, 222, &same_state, choices));
    CHECK(!memcmp(choices, out, sizeof out));
    CHECK(choices[4] == 500 && choices[5] == 600);
    CHECK(same_state == state);
    /* A single camera and scene alternative still consume two random words;
     * a single art alternative does not. This affects subsequent awards. */
    for (unsigned i = 0; i < 6; i++) put(selected + 8 + 4*i, 1);
    state = 7; same_state = 7;
    (void)fe_cover_random(&same_state, 1);
    (void)fe_cover_random(&same_state, 1);
    CHECK(fe_cover_choices(data, sizeof data, 222, &state, choices));
    CHECK(state == same_state && choices[0] == 100 && choices[3] == 400 &&
          choices[4] == 500 && choices[5] == 600);
    for (unsigned i = 0; i < 6; i++) put(selected + 8 + 4*i, counts[i]);
    /* Reconstructing the same missing capture must not depend on the shared
     * award RNG or on earlier fallback requests. */
    uint32_t fallback_a[6], fallback_b[6];
    uint32_t seed_a = fe_cover_fallback_seed(222), seed_b = fe_cover_fallback_seed(222);
    CHECK(fe_cover_choices(data, sizeof data, 222, &seed_a, fallback_a));
    CHECK(fe_cover_choices(data, sizeof data, 222, &seed_b, fallback_b));
    CHECK(seed_a == seed_b && !memcmp(fallback_a, fallback_b, sizeof fallback_a));
    state = 7; memset(out, 0, sizeof out);
    CHECK(fe_cover_layers(data, sizeof data, 999, &state, out));
    CHECK(out[0] == 0xabcdef01u && state == 7);
    CHECK(fe_cover_layers(data, sizeof data, 0, &state, out));
    CHECK(out[0] == 0xabcdef01u && state == 7);
    CHECK(!fe_cover_layers(data, sizeof data - 1, 222, &state, out));
    put(selected + 8, 4);
    CHECK(!fe_cover_layers(data, sizeof data, 222, &state, out));
    CHECK(state == 7);
    uint8_t camera_data[12 + 2 * 0x38] = {0};
    put(camera_data, 2);
    put(camera_data + 12, 123);
    put(camera_data + 12 + 0x38, 500);
    put(camera_data + 12 + 0x38 + 4, 9);
    for (unsigned i = 0; i < 12; i++) put(camera_data + 12 + 0x38 + 8 + i*4, i + 10);
    uint32_t flags = 0, words[12] = {0};
    CHECK(fe_cover_camera(camera_data, sizeof camera_data, choices[4], &flags, words));
    CHECK(flags == 9 && words[0] == 10 && words[11] == 21);
    CHECK(!fe_cover_camera(camera_data, sizeof camera_data - 1, 500, &flags, words));
    CHECK(!fe_cover_camera(camera_data, sizeof camera_data, 999, &flags, words));
    printf("fe_cover_setup_test: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}

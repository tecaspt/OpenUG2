#include "fe_cover_art.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void put32(unsigned char *p, unsigned v) {
    p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24);
}
/* A setup-only installation can still use textures already in the library. */
static int resident_test(void) {
    unsigned char chunk[8 + 0x110c + 0x68] = {0};
    put32(chunk, 0x30230); put32(chunk + 4, sizeof chunk - 8);
    unsigned char *p = chunk + 8, *rec = p + 0x110c;
    put32(p + 8, 1); put32(rec, 123); put32(rec + 8, 1); put32(rec + 0x20, 456);
    (void)mkdir("build/scratch", 0777);
    (void)mkdir("build/scratch/cover-art-fixture", 0777);
    (void)mkdir("build/scratch/cover-art-fixture/FRONTEND", 0777);
    FILE *f = fopen("build/scratch/cover-art-fixture/FRONTEND/MAGAZINES_FRONTEND.BIN", "wb");
    if (!f) return 0;
    int ok = fwrite(chunk, 1, sizeof chunk, f) == sizeof chunk;
    if (fclose(f)) ok = 0;
    UgAssets *a = calloc(1, sizeof *a);
    if (!a) return 0;
    snprintf(a->dir, sizeof a->dir, "build/scratch/cover-art-fixture");
    ug_texlib_init(&a->tex);
    a->tex.t = calloc(1, sizeof *a->tex.t);
    if (!a->tex.t) { free(a); return 0; }
    a->tex.n = a->tex.cap = 1;
    a->tex.t[0].key = 456; a->tex.t[0].w = a->tex.t[0].h = 1;
    a->tex.t[0].rgba = calloc(4, 1);
    uint32_t state = 7; int layers[4];
    ok = ok && a->tex.t[0].rgba && fe_cover_art_load(a, 123, &state, layers) &&
         layers[0] == 1 && !layers[1] && !layers[2] && !layers[3] && state == 7;
    /* A late resident image must fill the existing selection without consuming
     * another random word or changing the selected keys. */
    FeCoverArtSelection selection = {0};
    a->tex.t[0].key = 999;
    ug_texlib_index(&a->tex);
    state = 7;
    ok = ok && fe_cover_art_select(a, 123, &state, &selection) &&
         !fe_cover_art_complete(&selection) && selection.choices[0] == 456;
    uint32_t saved_state = state;
    a->tex.t[0].key = 456;
    ug_texlib_index(&a->tex);
    ok = ok && fe_cover_art_select(a, 123, &state, &selection) &&
         fe_cover_art_complete(&selection) && selection.layers[0] == 1 && state == saved_state;
    ug_texlib_free(&a->tex); free(a);
    return ok;
}
int main(void) {
    if (!resident_test()) { fprintf(stderr, "resident cover artwork failed\n"); return 1; }
    const char *root = getenv("OPENUG2_DATA");
    if (!root || !*root) { puts("fe_cover_art_test: skipped (OPENUG2_DATA unset)"); return 0; }
    UgAssets *a = calloc(1, sizeof *a);
    if (!a) return 1;
    snprintf(a->dir, sizeof a->dir, "%s", root);
    ug_texlib_init(&a->tex);
    uint32_t state = 7; int layers[4];
    int ok = fe_cover_art_load(a, 0x601417c3u, &state, layers);
    const uint32_t expected[] = {0x171d5db1u, 0x03506e0eu, 0x8f1a734au, 0x18b299b3u};
    for (int i = 0; i < 4; i++) {
        if (layers[i] <= 0 || layers[i] > a->tex.n) { ok = 0; continue; }
        UgTexture *t = &a->tex.t[layers[i]-1];
        if (t->key != expected[i] || t->w != 512 || t->h != 512 || !t->rgba) ok = 0;
    }
    if (state != 0x8b1997b8u) ok = 0;
    int count = a->tex.n, again[4]; state = 7;
    if (!fe_cover_art_load(a, 0x601417c3u, &state, again) || a->tex.n != count ||
        memcmp(layers, again, sizeof layers)) ok = 0;
    FeCoverArtSelection selection = {0}; state = 7;
    if (!fe_cover_art_select(a, 0x601417c3u, &state, &selection) ||
        memcmp(layers, selection.layers, sizeof layers)) ok = 0;
    if (memcmp(expected, selection.choices, sizeof expected)) ok = 0;
    uint32_t choices[6]; memcpy(choices, selection.choices, sizeof choices);
    uint32_t selected_state = state;
    if (!fe_cover_art_select(a, 0x601417c3u, &state, &selection) ||
        state != selected_state || memcmp(layers, selection.layers, sizeof layers) ||
        memcmp(choices, selection.choices, sizeof choices)) ok = 0;
    memset(&selection, 0, sizeof selection);
    if (!fe_cover_art_select(a, 0x601417c3u, &state, &selection) || state == selected_state) ok = 0;
    UgFngObject objects[3] = {{0}};
    UgNode nodes[3] = {{0}};
    objects[0].name_hash = 0x824fa72fu; objects[1].name_hash = 0xb6638240u;
    objects[2].name_hash = 0x82227f6du;
    for (int i = 0; i < 3; i++) nodes[i].obj = &objects[i];
    UgScene scene = {.nodes = nodes, .n = 3};
    fe_cover_art_bind(&scene, layers + 1);
    if (nodes[0].tex_override != layers[3] || nodes[1].tex_override != layers[1] ||
        nodes[2].tex_override != layers[2]) ok = 0;
    int empty[3] = {layers[1], 0, layers[3]};
    fe_cover_art_bind(&scene, empty);
    if (!nodes[2].app_hidden || nodes[1].app_hidden || nodes[0].app_hidden) ok = 0;
    ug_texlib_free(&a->tex); free(a);
    printf("fe_cover_art_test: %s\n", ok ? "PASS" : "FAIL");
    return !ok;
}

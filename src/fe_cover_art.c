#include "fe_cover_art.h"
#include "fe_cover_setup.h"
#include "ugui/ugui_bundle.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t title, *state, keys[6]; const uint8_t *payload; size_t payload_size; int found; } Setup;
static int setup_chunk(void *ctx, const UgChunkRef *c) {
    Setup *s = ctx;
    if (c->id != 0x30230u) return 0;
    s->payload = c->payload; s->payload_size = c->size;
    s->found = fe_cover_choices(c->payload, c->size, s->title, s->state, s->keys);
    return 1;
}
typedef struct { UgTexLib lib; int failed; } Pack;
static int pack_chunk(void *ctx, const UgChunkRef *c) {
    Pack *p = ctx; char err[160];
    if (c->id != 0xb3300000u) return 0;
    if (!ug_texpack_parse(&p->lib, c, err, sizeof err)) p->failed = 1;
    return 1;
}
static int read_frontend(UgAssets *a, const char *name, UgBuf *buf) {
    char path[768], err[160];
    const char *ext[] = {"BIN", "bin"};
    for (unsigned i = 0; i < 2; i++) {
        snprintf(path, sizeof path, "%s/FRONTEND/%s.%s", a->dir, name, ext[i]);
        if (ug_bundle_read(path, buf, err, sizeof err)) return 1;
    }
    return 0;
}
static void resolve_pack(UgAssets *a, const char *name, const uint32_t keys[4], int layers[4]) {
    UgBuf buf = {0}; char err[160];
    if (!read_frontend(a, name, &buf)) return;
    Pack p = {0}; ug_texlib_init(&p.lib);
    if (ug_chunks_walk(buf.data, buf.len, pack_chunk, &p, err, sizeof err) && !p.failed) {
        ug_texlib_index(&p.lib);
        for (int i = 0; i < 4; i++) {
            if (!keys[i] || layers[i]) continue;
            int existing = ug_texlib_find(&a->tex, keys[i]);
            if (existing >= 0 && ug_texlib_pixels(&a->tex, existing)) {
                layers[i] = existing + 1;
                continue;
            }
            int at = ug_texlib_find(&p.lib, keys[i]);
            if (at < 0 || !ug_texlib_pixels(&p.lib, at)) continue;
            UgTexture *src = &p.lib.t[at];
            UgTexture *grown = realloc(a->tex.t, (size_t)(a->tex.n + 1) * sizeof *grown);
            if (!grown) continue;
            a->tex.t = grown; a->tex.cap = a->tex.n + 1;
            UgTexture *dst = &a->tex.t[a->tex.n];
            *dst = (UgTexture){.key = src->key, .w = src->w, .h = src->h,
                               .fmt = UG_PF_BGRA8, .levels = 1, .rgba = src->rgba};
            src->rgba = NULL; /* detached pixels outlive the pack buffer */
            snprintf(dst->source, sizeof dst->source, "%s/FRONTEND/%s", a->dir, name);
            layers[i] = ++a->tex.n;
            ug_texlib_index(&a->tex);
        }
    }
    ug_texlib_free(&p.lib); ug_buf_free(&buf);
}
static void resolve_layers(UgAssets *a, const uint32_t keys[4], int layers[4]) {
    ug_texlib_index(&a->tex);
    for (int i = 0; i < 4; i++) {
        if (layers[i] || !keys[i]) continue;
        int at = ug_texlib_find(&a->tex, keys[i]);
        if (at >= 0 && ug_texlib_pixels(&a->tex, at)) layers[i] = at + 1;
    }
    resolve_pack(a, "MAGAZINES_STREAMING_LOW", keys, layers);
    resolve_pack(a, "MAGAZINES_STREAMING_HIGH", keys, layers);
}
static int cover_art_load(UgAssets *a, uint32_t title, uint32_t *state, int layers[4],
                          uint32_t choices[6], FeCoverArtSelection *selection) {
    if (!a || !state || !layers) return 0;
    memset(layers, 0, 4 * sizeof *layers);
    UgBuf buf = {0}; char err[160]; Setup setup = {.title = title, .state = state};
    if (!read_frontend(a, "MAGAZINES_FRONTEND", &buf)) return 0;
    int ok = ug_chunks_walk(buf.data, buf.len, setup_chunk, &setup, err, sizeof err) && setup.found;
    if (ok && selection) selection->camera_found = fe_cover_camera(
        setup.payload, setup.payload_size, setup.keys[4],
        &selection->camera_flags, selection->camera_words);
    ug_buf_free(&buf);
    if (!ok) return 0;
    if (choices) memcpy(choices, setup.keys, sizeof setup.keys);
    resolve_layers(a, setup.keys, layers);
    return 1;
}
int fe_cover_art_load(UgAssets *a, uint32_t title, uint32_t *state, int layers[4]) {
    return cover_art_load(a, title, state, layers, NULL, NULL);
}
int fe_cover_art_select(UgAssets *a, uint32_t title, uint32_t *state, FeCoverArtSelection *s) {
    if (!s || !a || !state) return 0;
    if (s->ready && s->key == title) {
        /* Retry unavailable streams without choosing a different variant. */
        if (!fe_cover_art_complete(s)) resolve_layers(a, s->choices, s->layers);
        return 1;
    }
    memset(s, 0, sizeof *s);
    if (!cover_art_load(a, title, state, s->layers, s->choices, s)) return 0;
    s->key = title;
    s->ready = 1;
    return 1;
}
void fe_cover_art_bind(UgScene *scene, const int layers[3]) {
    static const uint32_t names[] = {0xb6638240u, 0x82227f6du, 0x824fa72fu};
    if (!scene || !layers) return;
    for (int i = 0; i < 3; i++) {
        int at = ug_scene_find_name(scene, names[i]);
        if (at < 0) continue;
        scene->nodes[at].tex_override = layers[i];
        scene->nodes[at].app_hidden = layers[i] <= 0;
    }
}

void fe_cover_art_bind_back(UgScene *scene, int texture) {
    if (!scene) return;
    int image = ug_scene_find_name(scene, 0xb65d77fcu);
    for (int i = 0; i < scene->n; i++) scene->nodes[i].app_hidden = i != image || texture <= 0;
    if (image >= 0) scene->nodes[image].tex_override = texture;
}

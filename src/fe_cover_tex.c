#include "fe_cover_tex.h"
#include <stdlib.h>
#include <string.h>

int fe_cover_texture(UgAssets *a, const char *root, const char *profile, CrAward award) {
    char path[sizeof a->tex.t[0].source];
    if (!a || !fe_cover_path(root, profile, award, path, sizeof path)) return 0;
    for (int i = 0; i < a->tex.n; i++)
        if (a->tex.t[i].rgba && !strcmp(a->tex.t[i].source, path)) return i + 1;
    uint8_t *rgb = malloc(FE_COVER_BYTES), *rgba = malloc((size_t)FE_COVER_SIZE * FE_COVER_SIZE * 4);
    if (!rgb || !rgba || !fe_cover_read(root, profile, award, rgb)) { free(rgb); free(rgba); return 0; }
    for (size_t i = 0; i < (size_t)FE_COVER_SIZE * FE_COVER_SIZE; i++) {
        memcpy(rgba + i*4, rgb + i*3, 3); rgba[i*4+3] = 255;
    }
    free(rgb);
    UgTexture *grown = realloc(a->tex.t, (size_t)(a->tex.n + 1) * sizeof *grown);
    if (!grown) { free(rgba); return 0; }
    a->tex.t = grown; a->tex.cap = a->tex.n + 1;
    UgTexture *t = &a->tex.t[a->tex.n];
    *t = (UgTexture){.w = FE_COVER_SIZE, .h = FE_COVER_SIZE, .fmt = UG_PF_BGRA8,
                     .levels = 1, .rgba = rgba};
    memcpy(t->source, path, strlen(path) + 1);
    int result = ++a->tex.n;
    ug_texlib_index(&a->tex);
    return result;
}
void fe_cover_texture_invalidate(UgAssets *a, const char *root, const char *profile, CrAward award,
                                 void (*forget)(void *, int), void *context) {
    char path[sizeof a->tex.t[0].source];
    if (!a || !fe_cover_path(root, profile, award, path, sizeof path)) return;
    for (int i = 0; i < a->tex.n; i++) {
        UgTexture *t = &a->tex.t[i];
        if (strcmp(t->source, path)) continue;
        if (forget) forget(context, i);
        free(t->rgba);
        *t = (UgTexture){0};
    }
    ug_texlib_index(&a->tex);
}

#ifndef FE_COVER_ART_H
#define FE_COVER_ART_H
#include "ugui/ugui_assets.h"
#include "ugui/ugui_scene.h"
#include <stdint.h>

/* TODO(0x523d73-0x523ecb): interpret the camera words and flags, and resolve
 * choice 5 and its effect on composition. The capture does not retain RNG state. */
typedef struct { uint32_t key, choices[6]; int ready, layers[4], camera_found; uint32_t camera_flags, camera_words[12]; } FeCoverArtSelection;
/* A selected nonzero artwork key must resolve before a reconstruction is cached. */
static inline int fe_cover_art_complete(const FeCoverArtSelection *s) {
    if (!s || !s->ready) return 0;
    for (int i = 0; i < 4; i++) if (s->choices[i] && s->layers[i] <= 0) return 0;
    return 1;
}
/* Resolve the award's backdrop, masthead, model and extra images to texture indices + 1.
 * The caller owns the gameplay random state. Missing images return index 0. */
int fe_cover_art_load(UgAssets *assets, uint32_t title_key, uint32_t *state, int layers[4]);
int fe_cover_art_select(UgAssets *assets, uint32_t title_key, uint32_t *state, FeCoverArtSelection *selection);
void fe_cover_art_bind(UgScene *scene, const int layers[3]);
void fe_cover_art_bind_back(UgScene *scene, int texture);
#endif

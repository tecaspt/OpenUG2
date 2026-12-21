#ifndef FE_COVER_TEX_H
#define FE_COVER_TEX_H
#include "fe_cover_store.h"
#include "ugui/ugui_assets.h"
/* Appends a decoded saved cover to the texture library, or returns 0. */
int fe_cover_texture(UgAssets *assets, const char *root, const char *profile, CrAward award);
void fe_cover_texture_invalidate(UgAssets *assets, const char *root, const char *profile, CrAward award,
                                 void (*forget)(void *, int), void *context);
#endif

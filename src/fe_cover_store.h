#ifndef FE_COVER_STORE_H
#define FE_COVER_STORE_H
#include "career.h"
#include <stddef.h>
#include <stdint.h>
#define FE_COVER_SIZE 512
#define FE_COVER_BYTES ((size_t)FE_COVER_SIZE * FE_COVER_SIZE * 3)
/* Host cover images are raw top-down RGB, stored separately per profile and award. */
int fe_cover_path(const char *root, const char *profile, CrAward award, char *out, size_t cap);
int fe_cover_write(const char *root, const char *profile, CrAward award, const uint8_t *rgb);
int fe_cover_read(const char *root, const char *profile, CrAward award, uint8_t *rgb);
int fe_cover_scale(const uint8_t *source, int width, int height, uint8_t *output);
#endif

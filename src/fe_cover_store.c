#include "fe_cover_store.h"
#include "settings.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

static const uint8_t signature[8] = {'U','G','C','O','V','0','1',0};
int fe_cover_path(const char *root, const char *profile, CrAward award, char *out, size_t cap) {
    if (!root || !profile || !out || !cap || !st_profile_name_valid(profile)) return 0;
    int limit = award.kind == CR_AWARD_MAGAZINE ? CR_MAG_COVERS :
                award.kind == CR_AWARD_DVD ? CR_DVD_COVERS : 0;
    if (award.index < 0 || award.index >= limit) return 0;
    int n = snprintf(out, cap, "%s/%s/cover_%s_%02d.rgb", root, profile,
                     award.kind == CR_AWARD_MAGAZINE ? "mag" : "dvd", award.index);
    return n >= 0 && (size_t)n < cap;
}
int fe_cover_write(const char *root, const char *profile, CrAward award, const uint8_t *rgb) {
    char path[1024], tmp[1032];
    if (!rgb || !fe_cover_path(root, profile, award, path, sizeof path)) return 0;
    int n = snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (n < 0 || (size_t)n >= sizeof tmp) return 0;
    FILE *f = fopen(tmp, "wb");
    if (!f) return 0;
    int ok = fwrite(signature, 1, sizeof signature, f) == sizeof signature &&
             fwrite(rgb, 1, FE_COVER_BYTES, f) == FE_COVER_BYTES;
    if (fflush(f) != 0) ok = 0;
    if (fclose(f) != 0) ok = 0;
    if (ok) {
#ifdef _WIN32
        ok = MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
        ok = rename(tmp, path) == 0;
#endif
    }
    if (!ok) remove(tmp);
    return ok;
}
int fe_cover_read(const char *root, const char *profile, CrAward award, uint8_t *rgb) {
    char path[1024]; uint8_t header[sizeof signature];
    if (!rgb || !fe_cover_path(root, profile, award, path, sizeof path)) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    int ok = fread(header, 1, sizeof header, f) == sizeof header &&
             !memcmp(header, signature, sizeof header) &&
             fread(rgb, 1, FE_COVER_BYTES, f) == FE_COVER_BYTES && fgetc(f) == EOF && !ferror(f);
    if (fclose(f) != 0) ok = 0;
    return ok;
}
int fe_cover_scale(const uint8_t *source, int width, int height, uint8_t *out) {
    if (!source || !out || width <= 0 || height <= 0 || width > 1048576 || height > 1048576 ||
        (size_t)width > (size_t)PTRDIFF_MAX / 3 / (size_t)height) return 0;
    for (int y = 0; y < FE_COVER_SIZE; y++) {
        size_t sy = (size_t)y * (size_t)height / FE_COVER_SIZE;
        for (int x = 0; x < FE_COVER_SIZE; x++) {
            size_t sx = (size_t)x * (size_t)width / FE_COVER_SIZE;
            memcpy(out + ((size_t)y * FE_COVER_SIZE + x) * 3,
                   source + (sy * (size_t)width + sx) * 3, 3);
        }
    }
    return 1;
}

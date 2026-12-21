#ifndef FE_MC_LOCALE_H
#define FE_MC_LOCALE_H
#include <stddef.h>
#include <stdint.h>
/* Decode one numbered string from a PC memory-card locale file into UTF-8. */
int fe_mc_locale_get(const uint8_t *data, size_t size, unsigned id, char *out, size_t capacity);
int fe_mc_locale_file(const char *root, const char *language, unsigned id, char *out, size_t capacity);
int fe_mc_format(const char *format, const char *name, char *out, size_t capacity);
#endif

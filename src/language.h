/* Startup language choice, independent of SDL and the asset loader. */
#ifndef N2_LANGUAGE_H
#define N2_LANGUAGE_H
#include <stddef.h>
typedef int (*LanguageAvailable)(void *context, const char *name);
/* Explicit or saved names take precedence even when unavailable: the loader
 * then falls back to English as a whole table. Locale candidates are checked. */
void language_choose(char *out, size_t cap, const char *explicit_name,
                     const char *saved_name, const char *const *locales,
                     LanguageAvailable available, void *context);
#endif

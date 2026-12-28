#include "language.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static int available(void *ctx, const char *name) { return !strcmp((const char *)ctx, name); }
static void check(const char *want, const char *cli, const char *saved, const char *const *locales, const char *installed) {
    char got[32]; language_choose(got, sizeof got, cli, saved, locales, available, (void *)installed);
    if (strcmp(got, want)) { fprintf(stderr, "expected %s, got %s\n", want, got); assert(0); }
}
int main(void) {
    const char *locales[] = {"fr-CA", "de_DE", "en-US", NULL};
    check("German", "German", "French", locales, "French");
    check("French", NULL, "French", locales, "German");
    check("French", NULL, NULL, locales, "French");
    check("German", NULL, NULL, locales, "German");
    check("English", NULL, NULL, locales, "Italian");
    check("English", "../French", "German", locales, "French");
    check("unknown", NULL, "unknown", locales, "French");
    check("Chinese", NULL, "Chinese (Traditional)", locales, "French");
    check("Thailand", "Thai", NULL, NULL, "French");
    check("English", NULL, NULL, NULL, "French");
    puts("language selection: PASS"); return 0;
}

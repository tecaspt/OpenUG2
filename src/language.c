#include "language.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

static int same(const char *a, const char *b) {
    while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b)) { ++a; ++b; }
    return !*a && !*b;
}
static const char *canonical(const char *s) {
    static const char *const names[] = {"English", "French", "German", "Italian", "Spanish", "Dutch", "Swedish", "Danish", "Korean", "Chinese", "Japanese", "Thailand"};
    if (same(s, "English US") || same(s, "English UK") || same(s, "English China")) return "English";
    if (same(s, "Chinese (Traditional)")) return "Chinese";
    if (same(s, "Thai")) return "Thailand";
    for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i)
        if (same(s, names[i])) return names[i];
    size_t n = strlen(s);
    if (!n || n >= 32) return NULL;
    for (size_t i = 0; i < n; ++i)
        if (!((s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= 'a' && s[i] <= 'z'))) return NULL;
    return s;
}
static const char *locale_name(const char *s) {
    static const struct { const char *code, *name; } map[] = {
        {"en", "English"}, {"fr", "French"}, {"de", "German"}, {"it", "Italian"},
        {"es", "Spanish"}, {"nl", "Dutch"}, {"sv", "Swedish"}, {"da", "Danish"},
        {"ko", "Korean"}, {"zh", "Chinese"}, {"ja", "Japanese"}, {"th", "Thailand"}
    };
    if (!s || !s[0] || !s[1] || (s[2] && s[2] != '-' && s[2] != '_')) return NULL;
    for (size_t i = 0; i < sizeof map / sizeof map[0]; ++i)
        if (tolower((unsigned char)s[0]) == map[i].code[0] && tolower((unsigned char)s[1]) == map[i].code[1]) return map[i].name;
    return NULL;
}
void language_choose(char *out, size_t cap, const char *explicit_name,
                     const char *saved_name, const char *const *locales,
                     LanguageAvailable available, void *context) {
    const char *chosen = "English", *requested = explicit_name && *explicit_name ? explicit_name : saved_name;
    if (requested && *requested) {
        const char *name = canonical(requested);
        if (name) chosen = name;
    } else if (locales) {
        for (size_t i = 0; locales[i]; ++i) {
            const char *name = locale_name(locales[i]);
            if (name && (same(name, "English") || (available && available(context, name)))) { chosen = name; break; }
        }
    }
    if (out && cap) snprintf(out, cap, "%s", chosen);
}

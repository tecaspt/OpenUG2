#include "fe_mc_locale.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | (uint16_t)p[1] << 8); }
static uint32_t u32(const uint8_t *p) { return (uint32_t)u16(p) | (uint32_t)u16(p+2) << 16; }
static int range(size_t at, size_t n, size_t end) { return at <= end && n <= end - at; }

int fe_mc_locale_get(const uint8_t *data, size_t size, unsigned id, char *out, size_t capacity) {
    if (!out || !capacity) return 0;
    out[0] = 0;
    if (!data || size < 20 || memcmp(data, "LOCH", 4)) return 0;
    unsigned lang_count = u16(data + 12), lang = u16(data + 14);
    if (lang >= lang_count || !range(16, 4u * lang_count, size)) return 0;
    size_t index = u32(data + 4), locale = u32(data + 16 + 4u * lang);
    if (!range(locale, 16, size) || memcmp(data + locale, "LOCL", 4)) return 0;
    size_t locale_len = u32(data + locale + 4);
    if (locale_len < 16 || !range(locale, locale_len, size)) return 0;
    size_t end = locale + locale_len;
    uint32_t count = u32(data + locale + 12), ordinal = id;
    if (count > (end - (locale + 16)) / 4) return 0;
    if (u32(data + 8) & 1u) {
        if (!range(index, 16, size) || memcmp(data + index, "LOCI", 4)) return 0;
        size_t index_len = u32(data + index + 4);
        if (index_len < 16 || !range(index, index_len, size)) return 0;
        uint32_t n = u32(data + index + 8);
        if (n > (index_len - 16) / 4 || id > 0xffffu) return 0;
        ordinal = UINT32_MAX;
        for (uint32_t i = 0; i < n; i++) {
            const uint8_t *entry = data + index + 16 + (size_t)i * 4;
            if (u16(entry) == id) { ordinal = u16(entry + 2); break; }
        }
    }
    if (ordinal >= count) return 0;
    size_t off = u32(data + locale + 16 + (size_t)ordinal * 4);
    if (!range(locale, off, end)) return 0;
    size_t pos = locale + off, used = 0;
    while (range(pos, 2, end)) {
        uint32_t cp = u16(data + pos); pos += 2;
        if (!cp) { out[used] = 0; return 1; }
        if (cp >= 0xd800 && cp <= 0xdbff) {
            if (!range(pos, 2, end)) break;
            uint32_t low = u16(data + pos); pos += 2;
            if (low < 0xdc00 || low > 0xdfff) break;
            cp = 0x10000 + ((cp - 0xd800) << 10) + low - 0xdc00;
        } else if (cp >= 0xdc00 && cp <= 0xdfff) break;
        unsigned n = cp < 0x80 ? 1 : cp < 0x800 ? 2 : cp < 0x10000 ? 3 : 4;
        if (n >= capacity - used) break;
        if (n == 1) out[used++] = (char)cp;
        else {
            if (n == 2) out[used++] = (char)(0xc0 | (cp >> 6));
            else if (n == 3) out[used++] = (char)(0xe0 | (cp >> 12));
            else out[used++] = (char)(0xf0 | (cp >> 18));
            if (n == 4) out[used++] = (char)(0x80 | ((cp >> 12) & 0x3f));
            if (n >= 3) out[used++] = (char)(0x80 | ((cp >> 6) & 0x3f));
            out[used++] = (char)(0x80 | (cp & 0x3f));
        }
    }
    out[0] = 0;
    return 0;
}
int fe_mc_locale_file(const char *root, const char *language, unsigned id, char *out, size_t capacity) {
    char lang[32], path[1024]; size_t n = 0;
    if (!root || !language || !*language || !out || !capacity) return 0;
    while (language[n] && n < sizeof lang - 1) {
        unsigned char c = (unsigned char)language[n];
        if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
        if (!((c >= 'A' && c <= 'Z') || c == '_')) return 0;
        lang[n++] = (char)c;
    }
    if (language[n]) return 0;
    lang[n] = 0;
    int len = snprintf(path, sizeof path, "%s/memcard/LOCALE_%s.loc", root, lang);
    if (len < 0 || (size_t)len >= sizeof path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    uint8_t *buf = malloc(65536);
    if (!buf) { fclose(f); return 0; }
    size_t size = fread(buf, 1, 65536, f);
    int ok = !ferror(f) && (size < 65536 || fgetc(f) == EOF) &&
             fe_mc_locale_get(buf, size, id, out, capacity);
    free(buf); fclose(f);
    return ok;
}
int fe_mc_format(const char *format, const char *name, char *out, size_t capacity) {
    if (!format || !name || !out || !capacity) return 0;
    size_t n = 0;
    while (*format) {
        const char *source = format; size_t length = 1;
        if (format[0] == '%' && (format[1] == 's' || format[1] == '1')) {
            source = name; length = strlen(name); format += 2;
        } else ++format;
        if (length >= capacity - n) { out[0] = 0; return 0; }
        memcpy(out+n, source, length); n += length;
    }
    out[n] = 0;
    return 1;
}

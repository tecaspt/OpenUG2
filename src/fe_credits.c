#include "fe_credits.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Script RollCredit of the line object 0xe6093486: 5200 ms long, y 169 to -168, faded in and out over
 * 100 ms; its message at 300 ms brings the next line (0x4b88b8). The list starts over
 * after the last line (0x4b88d5). Lines are cut at 45 characters (0x4b8860). */
#define LINE_MS 5200.0f
#define STEP_MS 300.0f
#define LINE_CHARS 45

int fcr_place(float age, float *y, float *alpha) {
    if (age < 0 || age > LINE_MS) return 0;
    *y = 169.0f - 337.0f * age / LINE_MS;
    float a = age < 100 ? 2.55f * age : age > LINE_MS - 100 ? 2.55f * (LINE_MS - age) : 255.0f;
    *alpha = a < 0 ? 0 : a;
    return 1;
}
static char *put_utf8(char *o, unsigned c) {
    if (c < 0x80) *o++ = (char)c;
    else if (c < 0x800) { *o++ = (char)(0xc0 | c >> 6); *o++ = (char)(0x80 | (c & 63)); }
    else { *o++ = (char)(0xe0 | c >> 12); *o++ = (char)(0x80 | (c >> 6 & 63)); *o++ = (char)(0x80 | (c & 63)); }
    return o;
}
static int parse(FeCredits *c, const unsigned char *b, size_t len) {
    size_t n = len / 2, units = 0, lines = 0, cap = n + 2;
    c->text = malloc(n * 4 + 8);
    c->line = malloc(cap * sizeof *c->line);
    if (!c->text || !c->line) return 0;
    char *o = c->text, *space = NULL;
    c->line[lines++] = o;
    for (size_t i = 0; i < n; i++) {
        unsigned ch = b[i * 2] | (unsigned)b[i * 2 + 1] << 8;
        if (ch == 0xfeff || ch == '\r') continue;
        if (!ch) break;
        if (ch == '\n') { *o++ = 0; c->line[lines++] = o; units = 0; space = NULL; continue; }
        if (ch == ' ') space = o;
        o = put_utf8(o, ch);
        if (++units > LINE_CHARS && space) {
            *space = 0;
            c->line[lines++] = space + 1;
            units = (size_t)(o - space - 1);
            space = NULL;
        }
    }
    *o = 0;
    c->nlines = (int)lines;
    return 1;
}
int fcr_open(FeCredits *c, const char *dataroot, const char *language) {
    char path[1024], name[40], err[160];
    fcr_close(c);
    /* 0x4b8800: the language name, with NA_ or UK_ in front of ENGLISH. */
    int k = 0;
    for (; language && language[k] && k < 31; k++)
        name[k] = (char)(language[k] >= 'a' && language[k] <= 'z' ? language[k] - 32 : language[k]);
    name[k] = 0;
    UgBuf file = {0};
    snprintf(path, sizeof path, "%s/CREDITS/%s.TXT", dataroot, name);
    if (!k || !strcmp(name, "ENGLISH") || !ug_file_read(path, &file, err, sizeof err)) {
        snprintf(path, sizeof path, "%s/CREDITS/NA_ENGLISH.TXT", dataroot);
        if (!ug_file_read(path, &file, err, sizeof err)) return 0;
    }
    int ok = parse(c, file.data, file.len);
    ug_buf_free(&file);
    if (!ok) fcr_close(c);
    return ok;
}
void fcr_close(FeCredits *c) {
    free(c->text);
    free(c->line);
    memset(c, 0, sizeof *c);
}
void fcr_update(FeCredits *c, float ms) { if (c->nlines && ms > 0) c->ms += ms; }
void fcr_draw(const FeCredits *c, const UgAssets *a, UgCanvas *cv) {
    const UgFace *face = ug_assets_face(a, "conduitmditc_tt21i");
    if (!c->nlines || !face) return;
    ug_text_set_face(face);
    int newest = (int)(c->ms / STEP_MS);
    for (int i = newest; i >= 0; i--) {
        float y, alpha;
        if (!fcr_place(c->ms - (float)i * STEP_MS, &y, &alpha)) break;
        const char *line = c->line[i % c->nlines];
        if (*line) ug_text_draw(cv, line, 0, y, 0.8f, UG_RGBA(50, 50, 50, (unsigned char)alpha), UG_J_CENTER | UG_J_VCENTER, 0, 0, UG_GLYPHS_MOUSE);
    }
    ug_text_set_face(ug_assets_main_face(a));
}

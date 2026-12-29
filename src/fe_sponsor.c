#include "fe_sponsor.h"
#include "fe_binding.h"
#include "fe_screen.h"
#include "ugui/ugui_core.h"
#include "ugui/ugui_face.h"
#include "ugui/ugui_controller.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The paragraph scanner recognizes both line feed and caret as separators
 * (0x50dc70-0x50dc9e); preserve consecutive separators as empty lines
 * (0x544740-0x544750). Wrapping and paging remain separate. */
void fsp_detail_text(char *dst, size_t cap, const char *src)
{
    if (!dst || !cap) return;
    if (!src) src = "";
    size_t i = 0;
    while (i + 1 < cap && src[i]) {
        dst[i] = src[i] == '^' ? '\n' : src[i];
        i++;
    }
    /* A separator at the end does not create another paragraph: the loop
     * tests the next character before adding a row (0x544740-0x544744,
     * 0x544813-0x54482f). Only strip it when the whole input was copied. */
    if (!src[i] && i && (src[i - 1] == '^' || src[i - 1] == '\n')) i--;
    dst[i] = 0;
}

/* 0x52013c-0x520167 resolves each nonempty token to a texture and adds
 * its width, or zero when absent. Text between tokens uses font metrics. */
float fsp_measure_inline(const char *text, FspMeasure text_width,
                         FspMeasure token_width, void *ctx)
{
    if (!text || !text_width || !token_width) return 0;
    size_t len = strlen(text);
    char *part = malloc(len + 1);
    if (!part) return 0;
    float width = 0;
    const char *start = text, *p = text;
    while (*p) {
        if (*p == '$' && p[1] && p[1] != '$') {
            size_t n = (size_t)(p - start);
            memcpy(part, start, n); part[n] = 0;
            if (n) width += text_width(part, ctx);
            const char *end = strchr(p + 1, '$');
            if (!end) end = p + strlen(p);
            n = (size_t)(end - p - 1);
            memcpy(part, p + 1, n); part[n] = 0;
            width += token_width(part, ctx);
            p = *end ? end + 1 : end;
            start = p;
        } else ++p;
    }
    if (p != start) width += text_width(start, ctx);
    free(part);
    return width;
}

/* 0x5200a0-0x520270 measures a paragraph against the row width and,
 * when it overflows, backs up to the last space (including that space in
 * the row). Explicit separators are handled by 0x544711-0x54483a.
 * Token boundaries are retained when projecting rows below. */
void fsp_wrap_text(char *dst, size_t cap, const char *src, float width,
                   FspMeasure measure, void *ctx)
{
    if (!dst || !cap) return;
    dst[0] = 0;
    if (!src || !measure || width <= 0) return;
    size_t used = 0;
    while (*src && used + 1 < cap) {
        const char *end = src;
        /* Token scanning checks only for '$' and NUL, so a separator inside
         * a nonempty token does not end the paragraph (0x520101-0x520138,
         * 0x520177-0x52019c). */
        while (*end && *end != '\n' && *end != '^') {
            if (*end == '$' && end[1] && end[1] != '$') {
                const char *close = strchr(end + 1, '$');
                end = close ? close + 1 : end + strlen(end);
            } else end++;
        }
        while (src < end && used + 1 < cap) {
            size_t len = (size_t)(end - src), fit = 0;
            /* Retail scans the full paragraph (0x5200e0-0x52020c).
             * Keep the measurement buffer large enough for a whole token. */
            char *probe = malloc(len + 1);
            if (!probe) { dst[used] = 0; return; }
            for (size_t i = 1; i <= len; i++) {
                /* Never split a UTF-8 continuation sequence. */
                if (i < len && ((unsigned char)src[i] & 0xc0) == 0x80) continue;
                /* 0x520101-0x5201b2 treats a nonempty $...$ token as
                 * one measured item, so never wrap within its spelling. */
                if (src[i - 1] == '$') {
                    const char *close = memchr(src + i, '$', len - i);
                    /* The scan also consumes a nonempty unterminated token
                     * through the end of the string (0x520110-0x520138,
                     * 0x520177-0x5201ac). */
                    if (close && close > src + i) i = (size_t)(close - src) + 1;
                    else if (!close && !*end && src + i < end) i = len;
                }
                memcpy(probe, src, i); probe[i] = 0;
                fit = i;
                if (measure(probe, ctx) > width) break;
            }
            free(probe);
            /* The backward space search is skipped when the scan consumed
             * the entire paragraph, even if its last item overflowed
             * (0x52020c-0x52022f, 0x544752-0x54475d). */
            if (fit < (size_t)(end - src)) {
                /* The backward search examines the original characters,
                 * including spaces within a measured token (0x520210-0x52022b). */
                for (size_t i = fit; i > 1; --i)
                    if (src[i - 1] == ' ') { fit = i; break; }
            }
            if (!fit) break;
            if (fit > cap - used - 1) fit = cap - used - 1;
            memcpy(dst + used, src, fit); used += fit; src += fit;
            if (src < end && used + 1 < cap) dst[used++] = '\n';
        }
        if (src < end) break;
        if (*end) {
            src = end + 1;
            /* The scanner creates a row only if text follows the separator
             * (0x544813-0x54482f). Preserve internal empty rows. */
            if (*src && used + 1 < cap) dst[used++] = '\n';
        } else src = end;
    }
    dst[used] = 0;
}

/* Token contents are consumed as a unit by 0x520101-0x520138. A line
 * feed inside one is text belonging to that entry, not a list boundary. */
static const char *fsp_row_end(const char *p)
{
    while (*p && *p != '\n') {
        if (*p == '$' && p[1] && p[1] != '$') {
            const char *close = strchr(p + 1, '$');
            if (!close) return p + strlen(p);
            p = close + 1;
        } else ++p;
    }
    return p;
}

/* A separator alone creates an empty entry, while an empty source creates
 * none (0x544740-0x544750). The wrapped representation of both is empty. */
int fsp_detail_row_count(const char *source, const char *wrapped)
{
    if (!source || !*source || !wrapped) return 0;
    int count = 1;
    for (const char *p = wrapped; *p;) {
        p = fsp_row_end(p);
        if (*p) { ++count; ++p; }
    }
    return count;
}

/* 0x539810-0x5398a8 projects consecutive list entries onto the
 * numbered visible rows and clears rows beyond the list. Keep the viewport
 * projection separate from wrapping; input clamps at 0x544880-0x5448a6. */
void fsp_visible_rows(char *dst, size_t cap, const char *wrapped, int first, int count)
{
    if (!dst || !cap) return;
    dst[0] = 0;
    if (!wrapped || first < 0 || count <= 0) return;
    const char *p = wrapped;
    while (first-- > 0) {
        p = fsp_row_end(p);
        if (!*p) return;
        p++;
    }
    size_t used = 0;
    /* Empty entries still occupy a viewport row (0x539822-0x539896). */
    while (count-- > 0) {
        const char *end = fsp_row_end(p);
        size_t len = (size_t)(end - p);
        if (len > cap - used - 1) len = cap - used - 1;
        memcpy(dst + used, p, len);
        used += len;
        if (!*end || count == 0 || used + 1 >= cap) break;
        dst[used++] = '\n';
        p = end + 1;
    }
    dst[used] = 0;
}

/* 0x539810-0x5398a8 projects consecutive entries and clears the rest. */
void fsp_project_rows(char rows[9][1024], const char *wrapped)
{
    fsp_project_rows_at(rows, wrapped, 0);
}

/* 0x539822-0x53986b indexes the source list from the viewport offset. */
void fsp_project_rows_at(char rows[9][1024], const char *wrapped, int first)
{
    const char *line = wrapped ? wrapped : "";
    while (first-- > 0) {
        const char *end = fsp_row_end(line);
        if (!*end) { line = end; break; }
        line = end + 1;
    }
    for (int k = 0; k < 9; k++) {
        const char *end = fsp_row_end(line);
        size_t len = (size_t)(end - line);
        if (len >= sizeof rows[k]) len = sizeof rows[k] - 1;
        memcpy(rows[k], line, len);
        rows[k][len] = 0;
        line = *end ? end + 1 : end;
    }
}

static uint32_t stage_url_purse(const CareerData *cd, int stage)
{
    for (int i = 0; i < cd->nrace; ++i) {
        const CdRace *race = &cd->race[i];
        if (race->stage == stage && race->category == CD_CAT_URL) return race->purse;
    }
    return 0;
}
void fsp_open(FeSponsor *p, const CareerData *cd, const CareerState *s)
{
    memset(p, 0, sizeof *p); p->bank = s->bank;
    p->url_purse = stage_url_purse(cd, s->stage);
    for (int st = 0; st < cd->nstage; st++) if (cd->stage[st].index == s->stage)
        for (int k = 0; k < cd->stage[st].nsponsors && k < 5; k++)
            for (int j = 0; j < cd->nsponsor; j++) if (p->n < 5 && cd->sponsor[j].hash == cd->stage[st].sponsor[k]) {
                int i = p->n++; p->offer[i] = cd->sponsor[j]; p->index[i] = j;
                p->eligible[i] = cr_sponsor_eligible(s, cd, j);
            }
}
void fsp_open_rewards(FeSponsor *p, const CareerData *cd, const CareerState *s)
{
    memset(p, 0, sizeof *p);
    p->page = 2; p->rewards = 1; p->bank = s->bank;
    /* The viewer uses the current stage for every selection (0x495e7b-0x495e9e). */
    p->url_purse = stage_url_purse(cd, s->stage);
    /* Retail walks non-null saved pointers through the current stage, inclusive
     * (0x4afd18-0x4afdd4), then selects entry zero (0x4afddc-0x4afde4).
     * Its refresh dereferences that entry without a null check (0x495d39-
     * 0x495d43). Host saves use hashes, so an unresolved hash has no retail
     * pointer equivalent; omit it as a defensive host fallback. */
    for (int st = 0; st < CD_MAX_STAGES && st <= s->stage && p->n < CD_MAX_STAGES; st++) {
        if (!s->sponsor[st]) continue;
        for (int j = 0; j < cd->nsponsor; j++) if (cd->sponsor[j].hash == s->sponsor[st]) {
            int i = p->n++;
            p->offer[i] = cd->sponsor[j]; p->index[i] = j; p->eligible[i] = 1;
            break;
        }
    }
}
int fsp_input(FeSponsor *p, int in)
{
    if (in == FES_IN_BACK) { if (p->page == 1) {p->page = 0; return FSP_PAGE;} return FSP_LEAVE; }
    if (p->rewards && p->n && (in == FES_IN_LEFT || in == FES_IN_RIGHT)) {
        /* The rewards list is constructed with clamped navigation (0x543a90). */
        int old = p->sel;
        if (in == FES_IN_LEFT && p->sel > 0) p->sel--;
        if (in == FES_IN_RIGHT && p->sel + 1 < p->n) p->sel++;
        if (p->sel != old) p->detail_first = 0;
        return FSP_NONE;
    }
    /* The reward and the choice screen forward list input at 0x495c5f-0x495c66 and 0x4c1365;
     * 0x544880-0x5448a6 clamps the first row to the available window. */
    if ((p->rewards || p->page) && (in == 5 || in == 6)) {
        int max = p->detail_count > 9 ? p->detail_count - 9 : 0;
        if (in == 5 && p->detail_first > 0) p->detail_first--;
        if (in == 6 && p->detail_first < max) p->detail_first++;
        return FSP_NONE;
    }
    if (p->page == 1 && p->n) {
        int old = p->sel;
        if (in == FES_IN_LEFT && p->sel > 0) p->sel--;
        if (in == FES_IN_RIGHT && p->sel + 1 < p->n) p->sel++;
        if (p->sel != old) p->detail_first = 0;
    }
    if (in != FES_IN_ACCEPT) return FSP_NONE;
    /* Empty/unresolved host lists have no safe retail analogue: refresh
     * dereferences the selected entry at 0x495d39-0x495d43. Keep them open
     * until Back as a defensive host fallback. */
    if (p->page == 2) return p->rewards && !p->n ? FSP_NONE : FSP_LEAVE;
    if (p->page == 0) {p->page = 1; return FSP_PAGE;}
    return p->n && p->eligible[p->sel] ? FSP_SIGN : FSP_NONE;
}
const char *fsp_package(const FeSponsor *p)
{
    return p->page == 0 ? "UI_SponsorPopup.fng" : p->page == 1 ? "UI_Sponsorship_new.fng" : "UI_RewardsSponsor.fng";
}
int fsp_bind(FeSponsor *p, GvScreen *s, const UgAssets *a)
{
    const char *name = fsp_package(p);
    if (!gv_screen_load(s, a, name)) return 0;
    for (unsigned k = 0; k < sizeof fe_binding_sets / sizeof fe_binding_sets[0]; k++)
        if (!strcmp(fe_binding_sets[k].package, name)) {
            for (int j = 0; j < fe_binding_sets[k].count; j++)
                if (fe_identity_find(s->pk, &fe_binding_sets[k].identity[j]) < 0) {
                    snprintf(s->status, sizeof s->status, "sponsor identity mismatch"); return 0;
                }
            return 1;
        }
    return 0;
}
static void set_text(GvScreen *s, uint32_t hash, const char *value)
{
    int at = ug_scene_find_name(&s->scene, hash);
    if (at >= 0) {s->scene.nodes[at].text_override = value; s->scene.nodes[at].app_hidden = !value[0];}
}
typedef struct { float scale; const UgAssets *assets; } SponsorMeasure;
static float sponsor_measure(const char *text, void *ctx);

/* 0x4df74a-0x4df760 constructs SideScroll with vertical, fixed-size
 * handle; 0x542b26-0x542c0c resolves its named parts. When the rows fit,
 * 0x538109-0x538124 hides the handle and both arrows. Otherwise
 * 0x5380e4-0x5380fe selects 0x52e320-0x52e45c, which places the
 * handle immediately along the backing. Pointer dragging is a separate
 * path (0x538148-0x5381bc, 0x52e4e0-0x52e668), not yet wired here. */
void fsp_scrollbar(UgScene *scene, int count, int first)
{
    int track = ug_scene_find_name(scene, ug_hash_upper("SideScroll_Backing"));
    int handle = ug_scene_find_name(scene, ug_hash_upper("SideScroll_Handle"));
    int arrow1 = ug_scene_find_name(scene, ug_hash_upper("SideScroll_Arrow_1"));
    int arrow2 = ug_scene_find_name(scene, ug_hash_upper("SideScroll_Arrow_2"));
    int visible = count > 9;
    if (handle >= 0) scene->nodes[handle].app_hidden = !visible;
    if (arrow1 >= 0) scene->nodes[arrow1].app_hidden = !visible;
    if (arrow2 >= 0) scene->nodes[arrow2].app_hidden = !visible;
    if (!visible || track < 0 || handle < 0) return;
    if (first < 0) first = 0;
    if (first > count - 9) first = count - 9;
    const UgFngObject *bar = scene->nodes[track].obj;
    const UgFngObject *tab = scene->nodes[handle].obj;
    float y = bar->pos[1] - (bar->size[1] - tab->size[1]) * .5f +
        (bar->size[1] - tab->size[1]) * first / (count - 9);
    ug_scene_app_write(scene, handle, UG_P_POS + 1, 1, &y);
}

int fsp_sync(FeSponsor *p, GvScreen *s)
{
    if (!s->loaded) return 0;
    for (int j = 0; j < s->scene.n; j++) {
        UgNode *n = &s->scene.nodes[j]; const char *t = n->obj->text;
        if (n->obj->is_text && t && (strstr(t, "$JOY") || strstr(t, "Event Handler") ||
            strstr(t, "WWWW") || strstr(t, "99999") || !strcmp(t, "PLAYER NAME") || strstr(t, "Descriptions"))) n->app_hidden = 1;
    }
    if (p->page == 0) return 1;
    /* The reward package parks five untextured 118x59 white quads as the brand-icon animation set
       (0x4b4e388c..88, composed centres x -372..-442 / y 295..153). The choice package holds the
       same five far above the visible field and slides them in on confirm; the reward page has no
       such animation host, so a wide window exposes them as grey stair blocks bottom-left. Retail
       never shows them there [data]; hide the set on page 2 only. */
    if (p->page == 2)
        for (uint32_t h = 0x4b4e3888u; h <= 0x4b4e388cu; h++) {
            int at = ug_scene_find_name(&s->scene, h);
            if (at >= 0) s->scene.nodes[at].app_hidden = 1;
        }
    if (!p->n) {
        /* The refresh at 0x495d39-0x495d43 requires a selected pointer;
         * hide record-dependent fields for an empty host list. Clear the
         * host viewport too, so input cannot scroll stale detail rows. */
        p->sel = 0;
        p->detail_first = p->detail_count = 0;
        if (p->rewards) fsp_scrollbar(&s->scene, 0, 0);
        memset(p->detail_rows, 0, sizeof p->detail_rows);
        static const uint32_t fields[] = {0xf13f76b4u, 0xb04669e3u, 0xf25b6bbau,
            0x7d8e1791u, 0xeb3a688au, 0xeb406fecu, 0xf13cef3fu, 0x9577494au,
            0x195d8d22u};
        for (unsigned i = 0; i < sizeof fields / sizeof fields[0]; i++) {
            int at = ug_scene_find_name(&s->scene, fields[i]);
            if (at >= 0) s->scene.nodes[at].app_hidden = 1;
        }
        for (uint32_t h = 0xfcc58ddau; h <= 0xfcc58de2u; h++) {
            int at = ug_scene_find_name(&s->scene, h);
            if (at >= 0) s->scene.nodes[at].app_hidden = 1;
        }
        return 1;
    }
    const CdSponsor *sp = &p->offer[p->sel]; const UgAssets *a = s->assets;
    char key[80]; snprintf(key, sizeof key, "SPONSOR_%s", sp->name);
    snprintf(p->name, sizeof p->name, "%s%s", gv_text(a, ug_hash_upper(key), sp->name),
             p->eligible[p->sel] || p->page == 2 ? "" : " (LOCKED)");
    set_text(s, 0xf13f76b4u, p->name);
    snprintf(key, sizeof key, "DECAL_ICON_%s", sp->name);
    int logo = ug_scene_find_name(&s->scene, 0xb04669e3u);
    if (logo >= 0) {
        /* The choice page lives only in the in-game asset set [data - UI_Sponsorship_new.fng is in
           none of the front-end packs], and the node is authored untextured (res
           '(Untextured Simple Image)', tex 0) [data]: retail binds the brand icon at run time. The
           DECAL_ICON_* textures are in that same set [data], so this resolves through `a`; the box
           hides only if the key is genuinely absent, never as white placeholder art.
           The authored initial colour is white opaque (SA block 255,255,255,255 [data]); the Init
           script's tracks set the evaluated alpha to 0, so the node composes wcolor.a = 0 [data]
           and ug_scene_draw skips every zero-alpha node (its first draw guard): the bound icon
           stays invisible. With the icon bound, give the quad an opaque white base through
           ug_scene_app_write - the authored colour track re-scales its fades from it (gui_view.c
           set_color does the same for carousel slots). The icon's own alpha is the texture's
           (DECAL_ICON_* is a sticker: white art on a transparent field). */
        int tex = gv_texture(a, ug_hash_upper(key));
        s->scene.nodes[logo].tex_override = tex;
        s->scene.nodes[logo].app_hidden = !tex;
        if (tex) {
            static const float white_opaque[4] = {255, 255, 255, 255};
            ug_scene_app_write(&s->scene, logo, UG_P_COLOR, 4, white_opaque);
        }
    }
    snprintf(p->signing, sizeof p->signing, "$%u", sp->signing);
    snprintf(p->url, sizeof p->url, "$%u", p->url_purse);
    snprintf(p->purse, sizeof p->purse, "$%u", sp->race_purse);
    snprintf(p->balance, sizeof p->balance, "$%lld", p->bank);
    set_text(s, 0xf25b6bbau, p->signing); set_text(s, 0x7d8e1791u, p->url);
    set_text(s, 0xeb3a688au, p->balance); set_text(s, 0xeb406fecu, "");
    snprintf(key, sizeof key, "SPONSOR_DETAILS_%s", sp->name);
    const char *body = gv_text(a, ug_hash_upper(key), "");
    /* Keep separators intact until wrapping so a final empty paragraph is
     * not discarded twice (0x544711-0x54483a). */
    snprintf(p->body, sizeof p->body, "%s", body);
    /* 0x539810-0x5398a8 assigns each visible list entry to its own
     * numbered text object and clears unused objects. 0x5448f0-0x544946
     * updates the scrollbar after moving the viewport; 0x5398c0-0x5398db
     * passes the viewport size, list count and one-based offset to it.
     * The scrollbar helper updates the named parts below. */
    int first_row = ug_scene_find_name(&s->scene, 0xfcc58ddau);
    const UgFace *previous = ug_text_face();
    if (first_row >= 0) ug_text_set_face(s->scene.nodes[first_row].face);
    /* The list takes the row object's own line width less 16, in unscaled font units (0x5200a4, 0x49d2e7). */
    float line = first_row >= 0 ? (float)s->scene.nodes[first_row].obj->max_width - 16 : 0;
    SponsorMeasure measure = {1, a};
    char wrapped[2048];
    fsp_wrap_text(wrapped, sizeof wrapped, p->body, line > 0 ? line : 346, sponsor_measure, &measure);
    ug_text_set_face(previous);
    p->detail_count = fsp_detail_row_count(p->body, wrapped);
    if (p->detail_first > p->detail_count - 9)
        p->detail_first = p->detail_count > 9 ? p->detail_count - 9 : 0;
    fsp_scrollbar(&s->scene, p->detail_count, p->detail_first);
    fsp_project_rows_at(p->detail_rows, wrapped, p->detail_first);
    for (int k = 0; k < 9; k++)
        set_text(s, 0xfcc58ddau + (uint32_t)k, p->detail_rows[k]);
    set_text(s, 0x9577494au, "");
    snprintf(key, sizeof key, "SPONSOR_INFO_%s", sp->name);
    snprintf(p->races, sizeof p->races, "%s", gv_text(a, ug_hash_upper(key), ""));
    for (char *c = p->races; *c; c++) if (*c == '^') *c = '\n';
    /* Both retail contract pages bind the selected sponsor's purse and the
       first URL purse for the stage. See docs/parity/CAREER-PAYOUTS.md. */
    set_text(s, 0xf13cef3fu, p->races);
    set_text(s, 0x195d8d22u, p->purse);
    ug_scene_relayout(&s->scene);
    return 1;
}

/* The scanner adds every character's advance, including trailing spaces
 * (0x5201b8-0x5201d9, 0x50bc82-0x50bcdd). The general text layout trims
 * trailing spaces, so it cannot be used for this measurement. */
float fsp_text_width(const char *text, const UgFace *face, float scale)
{
    float width = 0;
    uint32_t kern_char = 0;
    if (!text || !face) return 0;
    while (*text) {
        uint32_t cp = ug_utf8_next(&text);
        if (face->procedural) width += ug_font_adv(ug_font(), cp);
        else {
            const UgFGlyph *glyph = ug_face_glyph(face, cp);
            /* The scanner loads the next code unit after each glyph and
             * passes it on the next iteration (0x5201b8-0x5201d9).
             * Thus the first glyph has no pair and later glyphs pair with
             * themselves (0x50bc9e-0x50bcad). */
            if (glyph) width += glyph->adv + (kern_char ? ug_face_kern(face, glyph, kern_char) : 0);
        }
        const char *next = text;
        kern_char = *next ? ug_utf8_next(&next) : 0;
    }
    return width * scale;
}

float fsp_token_width(const char *name, const UgAssets *assets,
                      const UgController *controller, float scale)
{
    /* 0x50bb89-0x50bba7 resolves ICON_SPACER directly, rather than
     * consulting the controller binding table. */
    if (!strcmp(name, "ICON_SPACER")) {
        int tex = assets ? ug_texlib_find(&assets->tex, ug_hash_upper(name)) : -1;
        return tex >= 0 ? assets->tex.t[tex].w * scale : 0;
    }
    int handle = 0;
    if (!controller || !controller->lib ||
        ug_controller_token(controller, name, &handle) != UG_VIS_OK ||
        handle <= 0 || handle > controller->lib->n) return 0;
    return controller->lib->t[handle - 1].w * scale;
}

float fsp_rendered_width(const char *text, const UgFace *face, const UgAssets *assets,
                         const UgController *controller, float scale)
{
    if (!text || !face) return 0;
    size_t len = strlen(text);
    char *token = malloc(len + 1);
    if (!token) return 0;
    float width = 0;
    uint32_t kern_char = 0;
    while (*text) {
        if (*text == '$' && text[1] && text[1] != '$') {
            const char *end = strchr(text + 1, '$');
            if (!end) end = text + strlen(text);
            size_t n = (size_t)(end - text - 1);
            memcpy(token, text + 1, n); token[n] = 0;
            width += fsp_token_width(token, assets, controller, scale);
            text = *end ? end + 1 : end;
            kern_char = 0;
        } else {
            uint32_t cp = ug_utf8_next(&text);
            if (face->procedural) width += ug_font_adv(ug_font(), cp) * scale;
            else {
                const UgFGlyph *glyph = ug_face_glyph(face, cp);
                if (glyph) width += (glyph->adv + (kern_char ? ug_face_kern(face, glyph, kern_char) : 0)) * scale;
            }
            const char *next = text;
            kern_char = *next ? ug_utf8_next(&next) : 0;
        }
    }
    free(token);
    return width;
}

static float sponsor_measure(const char *text, void *ctx)
{
    const SponsorMeasure *measure = ctx;
    return fsp_rendered_width(text, ug_text_face(), measure->assets, ug_glyph_controller(), measure->scale);
}

void fsp_draw(FeSponsor *p, GvScreen *s, UgCanvas *cv)
{
    /* Detail rows are part of the scene and are drawn with its text objects. */
    (void)p; (void)s; (void)cv;
}

/* ugui_assets.c -- run-time loader for the original frontend files (SPEC 14-17). */
#include "ugui_assets.h"
#include <stddef.h>
#include <dirent.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "../data_path.h"

static char default_language[32] = "English";

void ug_assets_set_language(const char *language) {
    snprintf(default_language, sizeof default_language, "%s",
             language && *language ? language : "English");
}
const char *ug_assets_language(void) { return default_language; }

void ug_assets_font_name(const char *language, const char *requested, char *out, size_t cap) {
    char name[64];
    size_t n = 0;
    if (!out || !cap) return;
    if (!requested) requested = "";
    const char *base = requested;
    for (const char *p = requested; *p; p++) if (*p == '/' || *p == '\\') base = p + 1;
    for (; base[n] && base[n] != '.' && n + 1 < sizeof name; n++)
        name[n] = (char)tolower((unsigned char)base[n]);
    name[n] = 0;
    int korean = language && !strcasecmp(language, "Korean") &&
        (!strcmp(name, "conduitmditc_tt14i") || !strcmp(name, "conduitmditc_tt21i"));
    snprintf(out, cap, "%s%s", name, korean ? "_korean" : "");
}

static int dir_exists(const char *p) {
    struct stat st; char resolved[4096];
    return n2_resolve_path(p, resolved, sizeof resolved) && !stat(resolved, &st) && S_ISDIR(st.st_mode);
}
static int resolve_ci(const char *base, const char *rel, char *out, size_t outlen) {
    char path[4096];
    int n = snprintf(path, sizeof path, "%s/%s", base[0] ? base : ".", rel);
    return n >= 0 && (size_t)n < sizeof path && n2_resolve_path(path, out, outlen);
}

typedef struct {
    UgStrTab table;
    int count, valid;
    char error[160];
} LanguageWalk;

static int visit_language(void *user, const UgChunkRef *c) {
    LanguageWalk *w = (LanguageWalk *)user;
    if (c->id != UG_CHUNK_STRINGS) return 0;
    w->count++;
    if (w->count == 1)
        w->valid = ug_strtab_load(&w->table, c->hdr,
                                  (size_t)(c->payload - c->hdr) + c->size,
                                  w->error, sizeof w->error);
    return 1;
}

/* Only filenames can be supplied here; avoid truncation and path traversal. */
static int language_name_ok(const char *name) {
    size_t n = name ? strlen(name) : 0;
    if (!n || n >= 32) return 0;
    for (size_t i = 0; i < n; i++)
        if (!((name[i] >= 'a' && name[i] <= 'z') ||
              (name[i] >= 'A' && name[i] <= 'Z'))) return 0;
    return 1;
}

static int load_language_raw(UgStrTab *out, const char *dir, const char *name,
                             char *err, size_t errlen) {
    char rel[96], path[4096], walkerr[160] = "";
    UgBuf buf = {0};
    LanguageWalk w = {0};
    if (!language_name_ok(name)) {
        if (err && errlen) snprintf(err, errlen, "invalid language name");
        return 0;
    }
    snprintf(rel, sizeof rel, "LANGUAGES/%s.bin.bacc", name);
    int found = resolve_ci(dir && *dir ? dir : ".", rel, path, sizeof path);
    if (!found) {
        snprintf(rel, sizeof rel, "LANGUAGES/%s.bin", name);
        found = resolve_ci(dir && *dir ? dir : ".", rel, path, sizeof path);
    }
    if (!found) {
        if (err && errlen) snprintf(err, errlen, "language file not found");
        return 0;
    }
    if (!ug_bundle_read(path, &buf, err, errlen)) return 0;
    ug_strtab_init(&w.table);
    int walked = ug_chunks_walk(buf.data, buf.len, visit_language, &w, walkerr, sizeof walkerr);
    ug_buf_free(&buf);
    int nonempty = 0;
    for (int i = 0; i < w.table.n; i++)
        if (w.table.e[i].text[0]) { nonempty = 1; break; }
    if (!walked || w.count != 1 || !w.valid || !w.table.n || !nonempty) {
        if (err && errlen) snprintf(err, errlen, "%s", !walked ? walkerr :
                                    w.error[0] ? w.error : "invalid or empty language table");
        ug_strtab_free(&w.table);
        return 0;
    }
    ug_strtab_free(out);
    *out = w.table;
    return 1;
}

int ug_assets_load_language(UgStrTab *out, const char *dir, const char *name,
                            char *err, size_t errlen) {
    UgStrTab candidate, english;
    if (!out) return 0;
    ug_strtab_init(&candidate);
    ug_strtab_init(&english);
    if (!load_language_raw(&candidate, dir, name, err, errlen)) return 0;
    if (strcasecmp(name, "English")) {
        if (!load_language_raw(&english, dir, "English", err, errlen)) {
            ug_strtab_free(&candidate);
            return 0;
        }
        for (int i = 0; i < english.n; i++) {
            if (!ug_strtab_get(&candidate, english.e[i].hash)) {
                if (err && errlen) snprintf(err, errlen, "language table is incomplete");
                ug_strtab_free(&candidate);
                ug_strtab_free(&english);
                return 0;
            }
        }
        ug_strtab_free(&english);
    }
    ug_strtab_free(out);
    *out = candidate;
    return 1;
}

typedef struct { UgFace face; int found; const char *name; } LanguageFont;
static int visit_language_font(void *user, const UgChunkRef *c) {
    LanguageFont *font = (LanguageFont *)user;
    if (c->id != UG_CHUNK_FONT) return 0;
    UgFace face;
    char err[128];
    if (ug_face_parse(&face, c->payload, c->size, err, sizeof err)) {
        if (!font->found && !strcmp(face.name, font->name)) {
            font->face = face;
            font->found = 1;
        } else ug_face_free(&face);
    }
    return 1;
}

/* Candidate-specific font faces can live inside the candidate language file,
 * which is not part of the English assets used during locale selection. */
static int load_language_font(LanguageFont *font, const char *dir, const char *language,
                              const char *face_name) {
    char rel[96], path[4096], err[160];
    UgBuf buf = {0};
    memset(font, 0, sizeof *font);
    font->name = face_name;
    if (!language_name_ok(language)) return 0;
    snprintf(rel, sizeof rel, "LANGUAGES/%s.bin.bacc", language);
    if (!resolve_ci(dir && *dir ? dir : ".", rel, path, sizeof path)) {
        snprintf(rel, sizeof rel, "LANGUAGES/%s.bin", language);
        if (!resolve_ci(dir && *dir ? dir : ".", rel, path, sizeof path)) return 0;
    }
    if (!ug_bundle_read(path, &buf, err, sizeof err)) return 0;
    int ok = ug_chunks_walk(buf.data, buf.len, visit_language_font, font, err, sizeof err);
    ug_buf_free(&buf);
    if (!ok) { if (font->found) ug_face_free(&font->face); font->found = 0; }
    return ok && font->found;
}

int ug_assets_language_supported(const UgAssets *fonts, const char *dir,
                                 const char *name, uint32_t *missing) {
    UgStrTab table, english;
    char err[160];
    int ok = 0;
    if (missing) *missing = 0;
    ug_strtab_init(&table);
    ug_strtab_init(&english);
    LanguageFont local_font = {0};
    const UgFace *face = fonts ? ug_assets_main_face(fonts) : NULL;
    if (name && !strcasecmp(name, "Korean")) {
        if (!load_language_font(&local_font, dir, name, "conduitmditc_tt21i_korean")) goto done;
        if (!fonts || ug_texlib_find(&fonts->tex, ug_hash_upper(local_font.face.atlas_name)) < 0) goto done;
        face = &local_font.face;
    }
    if (!face || (!local_font.found && face->tex <= 0) ||
        !ug_assets_load_language(&table, dir, name, err, sizeof err) ||
        !load_language_raw(&english, dir, "English", err, sizeof err)) goto done;
    /* Unchanged strings include unused diagnostic and language-name samples.
     * Only translated text adds a language-specific glyph requirement. */
    for (int i = 0; i < table.n; i++) {
        const char *base = ug_strtab_get(&english, table.e[i].hash);
        if (base && !strcmp(base, table.e[i].text)) continue;
        const char *s = table.e[i].text;
        while (*s) {
            uint32_t cp = ug_utf8_next(&s);
            if (cp >= 0x80 && !ug_face_glyph(face, cp)) {
                if (missing) *missing = cp;
                goto done;
            }
        }
    }
    ok = 1;
done:
    if (local_font.found) ug_face_free(&local_font.face);
    ug_strtab_free(&table);
    ug_strtab_free(&english);
    return ok;
}

const char *ug_assets_find_dir(const char *explicit_dir, char *out, size_t outlen) {
    const char *cands[4];
    int n = 0;
    if (explicit_dir && *explicit_dir) cands[n++] = explicit_dir;
    const char *e1 = getenv("UGUI_DATA"), *e2 = getenv("NFSU2_DATA");
    if (e1 && *e1) cands[n++] = e1;
    if (e2 && *e2) cands[n++] = e2;
    cands[n++] = ".";
    for (int i = 0; i < n; i++) {
        char t[1024];
        if (dir_exists(cands[i]) && (resolve_ci(cands[i], "FRONTEND", t, sizeof t) ||
                                      resolve_ci(cands[i], "GLOBAL", t, sizeof t))) {
            snprintf(out, outlen, "%s", cands[i]);
            return out;
        }
    }
    return NULL;
}

/* ---- state helpers ---- */
static void logf_(UgAssets *a, const char *fmt, const char *s1, int n1) {
    size_t l = strlen(a->log);
    if (l + 2 >= sizeof a->log) return;
    snprintf(a->log + l, sizeof a->log - l, fmt, s1 ? s1 : "", n1);
}

static int add_file(UgAssets *a, const char *rel_for_log, UgBuf *b) {
    if (a->nfiles >= (int)(sizeof a->files / sizeof a->files[0])) { ug_buf_free(b); return -1; }
    a->files[a->nfiles] = *b;
    snprintf(a->file_names[a->nfiles], sizeof a->file_names[0], "%s", rel_for_log);
    return a->nfiles++;
}

/* tries the candidates in order; loads (and decompresses) the first that exists */
static int load_first(UgAssets *a, const char *const *cands, int ncand, const char *label,
                      UgBuf *out, char *used, size_t usedlen) {
    for (int i = 0; i < ncand; i++) {
        char path[1100], err[160];
        if (!resolve_ci(a->dir, cands[i], path, sizeof path)) continue;
        if (ug_bundle_read(path, out, err, sizeof err)) {
            snprintf(used, usedlen, "%s", cands[i]);
            return 1;
        }
        logf_(a, "warning: %s: ", cands[i], 0);
        logf_(a, "%s\n", err, 0);
    }
    logf_(a, "note: %s not found\n", label, 0);
    return 0;
}

typedef struct { UgAssets *a; int file; int language_file; } WalkCtx;

static int add_package(UgAssets *a, UgPackageBlob *b, int file) {
    for (int i = 0; i < a->npk; i++)
        if (a->pk[i].key == b->key) { ug_package_free(b); return 0; }       /* first wins */
    if (a->npk == a->pk_cap) {
        int nc = a->pk_cap ? a->pk_cap * 2 : 192;
        UgAssetPackage *np = (UgAssetPackage *)realloc(a->pk, sizeof(UgAssetPackage) * (size_t)nc);
        if (!np) { ug_package_free(b); return 0; }
        a->pk = np; a->pk_cap = nc;
    }
    UgAssetPackage *p = &a->pk[a->npk++];
    p->key = b->key; p->name = b->name; p->data = b->data; p->len = b->len; p->source = file;
    b->name = NULL; b->data = NULL;
    return 1;
}

static int add_face(UgAssets *a, UgFace *f) {
    for (int i = 0; i < a->nface; i++)
        if (!strcmp(a->face[i].name, f->name)) { ug_face_free(f); return 0; }
    if (a->nface == a->face_cap) {
        int nc = a->face_cap ? a->face_cap * 2 : 16;
        UgFace *nf = (UgFace *)realloc(a->face, sizeof(UgFace) * (size_t)nc);
        if (!nf) { ug_face_free(f); return 0; }
        a->face = nf; a->face_cap = nc;
    }
    a->face[a->nface++] = *f;
    return 1;
}

static int visit(void *u, const UgChunkRef *c) {
    WalkCtx *w = (WalkCtx *)u;
    UgAssets *a = w->a;
    char err[128];
    switch (c->id) {
    case UG_CHUNK_PKG_HASHED: case UG_CHUNK_PKG_RAW: {
        UgPackageBlob b;
        if (ug_package_from_chunk(c, &b, err, sizeof err)) add_package(a, &b, w->file);
        else logf_(a, "warning: unreadable package chunk: %s\n", err, 0);
        return 1;
    }
    case 0xB3300000u: {
        int before = a->tex.n;
        if (!ug_texpack_parse(&a->tex, c, err, sizeof err)) logf_(a, "warning: texture pack: %s\n", err, 0);
        for(int i=before;i<a->tex.n;i++)snprintf(a->tex.t[i].source,sizeof a->tex.t[i].source,"%s/%s",a->dir,a->file_names[w->file]);
        if (w->file >= 0 && a->tex.n > before) {
            if (strstr(a->file_names[w->file], "ront")) a->n_front_tex += a->tex.n - before;
            else a->n_global_tex += a->tex.n - before;
        }
        return 1;
    }
    case UG_CHUNK_FONT: {
        UgFace f;
        if (ug_face_parse(&f, c->payload, c->size, err, sizeof err)) add_face(a, &f);
        else logf_(a, "warning: font: %s\n", err, 0);
        return 1;
    }
    case UG_CHUNK_STRINGS:
        /* Shared bundles may contain unrelated or empty tables. Only the
         * requested LANGUAGES file supplies the UI's localized labels. */
        if (w->language_file && !a->have_strings) {
            if (ug_strtab_load(&a->strings, c->hdr, (size_t)(c->payload - c->hdr) + c->size, err, sizeof err)) {
                a->have_strings = a->strings.n > 0;
                if (!a->have_strings)
                    logf_(a, "warning: empty language table in %s\n", a->file_names[w->file], 0);
            }
            else logf_(a, "warning: string table: %s\n", err, 0);
        }
        return 1;
    default: return 0;
    }
}

static void walk_file(UgAssets *a, UgBuf *b, const char *name, int language_file) {
    int fi = add_file(a, name, b);
    if (fi < 0) return;
    WalkCtx w = {a, fi, language_file};
    char err[160];
    if (!ug_chunks_walk(a->files[fi].data, a->files[fi].len, visit, &w, err, sizeof err))
        logf_(a, "warning: bundle walk stopped early: %s\n", err, 0);
}

static int visit_gauge_textures(void *u,const UgChunkRef *c) {
    return c->id==0xB3300000u?visit(u,c):0;
}

int ug_assets_load_gauges(UgAssets *a) {
    static const char *path = "GLOBAL/HUD_CustomTextures_ALL.bin";
    char used[64];
    UgBuf b;
    if (!load_first(a, &path, 1, path, &b, used, sizeof used)) return 0;
    int before = a->tex.n;
    int fi=add_file(a,used,&b);
    if(fi<0)return 0;
    WalkCtx context={a,fi,0};
    char err[160];
    if(!ug_chunks_walk(a->files[fi].data,a->files[fi].len,visit_gauge_textures,&context,err,sizeof err))
        logf_(a,"warning: gauge texture walk stopped early: %s\n",err,0);
    ug_texlib_index(&a->tex);
    return a->tex.n > before;
}

static int cmp_pkg(const void *x, const void *y) {
    return strcasecmp(((const UgAssetPackage *)x)->name, ((const UgAssetPackage *)y)->name);
}

static int assets_open(UgAssets *a, const char *dir, const char *language, char *msg, size_t msglen, int ingame) {
    memset(a, 0, sizeof *a);
    a->main_face = -1;
    ug_texlib_init(&a->tex);
    ug_strtab_init(&a->strings);
    snprintf(a->dir, sizeof a->dir, "%s", dir && *dir ? dir : ".");
    snprintf(a->language, sizeof a->language, "%s", language && *language ? language : default_language);
    if (msg && msglen) msg[0] = 0;

    char used[64], rel[96];
    UgBuf b;

    /* global bundle: original JDLZ file or the same bundle uncompressed (14.2) */
    static const char *GLOBAL_B[] = {"GLOBAL/GLOBALB.LZC.bacc", "GLOBAL/GlobalB.lzc", "GLOBAL/GLOBALB.BUN"};
    static const char *FRONT_B[] = {"FRONTEND/FRONTB.LZC.bacc", "FRONTEND/FrontB.lzc"};
    static const char *GLOBAL_A[] = {"GLOBAL/GLOBALA.BUN.bacc", "GLOBAL/GLOBALA.BUN"};
    if (load_first(a, FRONT_B, 2, "FRONTEND/FrontB.lzc", &b, used, sizeof used)) walk_file(a, &b, used, 0);
    if (load_first(a, GLOBAL_B, 3, "GLOBAL/GlobalB.lzc", &b, used, sizeof used)) walk_file(a, &b, used, 0);
    if (load_first(a, GLOBAL_A, 2, "GLOBAL/GLOBALA.BUN", &b, used, sizeof used)) walk_file(a, &b, used, 0);

    char langerr[160];
    if (!ug_assets_load_language(&a->strings, a->dir, a->language, langerr, sizeof langerr)) {
        logf_(a, "warning: requested language table unavailable: %s\n", langerr, 0);
        snprintf(a->language, sizeof a->language, "%s", "English");
        if (!ug_assets_load_language(&a->strings, a->dir, a->language, langerr, sizeof langerr))
            logf_(a, "warning: English language table unavailable: %s\n", langerr, 0);
    }
    a->have_strings = a->strings.n > 0;
    snprintf(rel, sizeof rel, "LANGUAGES/%s.bin", a->language);
    char rel2[110];
    snprintf(rel2, sizeof rel2, "%s.bacc", rel);
    const char *LANG[] = {rel2, rel};
    /* Retain any fonts/textures packaged with the language. Strings are already
     * committed after validating the entire bundle. */
    if (a->have_strings && load_first(a, LANG, 2, rel, &b, used, sizeof used)) walk_file(a, &b, used, 0);
    static const char *LT[] = {"LANGUAGES/LanguageTextures.bin"};
    if (load_first(a, LT, 1, "LANGUAGES/LanguageTextures.bin", &b, used, sizeof used)) walk_file(a, &b, used, 0);

    if (ingame) {
        static const char *COMMON[] = {"GLOBAL/InGameCommon.lzc", "GLOBAL/InGameCommon.bun"};
        if (load_first(a, COMMON, 2, "GLOBAL/InGameCommon", &b, used, sizeof used)) walk_file(a, &b, used, 0);
    }

    if(ingame) {
        /* Three race bundles share one retained buffer, leaving room for optional UI bundles.
         * Texture records borrow their compressed pixel bytes until assets_close. */
        UgBuf race={0};
        const char *names[]={"InGameRace","InGameDrag","InGameDrift"};
        for(int i=0;i<3;i++) {
            char lzc[80],bun[80];
            snprintf(lzc,sizeof lzc,"GLOBAL/%s.lzc",names[i]);
            snprintf(bun,sizeof bun,"GLOBAL/%s.bun",names[i]);
            const char *paths[]={lzc,bun};
            if(load_first(a,paths,2,bun,&b,used,sizeof used)) {
                uint8_t *bytes=realloc(race.data,race.len+b.len);
                if(bytes){race.data=bytes;memcpy(race.data+race.len,b.data,b.len);race.len+=b.len;}
                else logf_(a,"warning: race package allocation failed: %s\n",bun,0);
                ug_buf_free(&b);
            }
        }
        if(race.len)walk_file(a,&race,"GLOBAL/InGameRace+Drag+Drift",0);
    }
    ug_texlib_index(&a->tex);
    for (int i = 0; i < a->nface; i++) {
        UgFace *f = &a->face[i];
        int ti = ug_texlib_find(&a->tex, ug_hash_upper(f->atlas_name));
        f->tex = ti >= 0 ? ti + 1 : 0;
        if (ti >= 0 && f->atlas_w <= 0) {      /* 0x16E fonts carry no texture block: use the pack's size */
            const uint8_t *px = ug_texlib_pixels(&a->tex, ti);
            if (px) { f->atlas_w = a->tex.t[ti].w; f->atlas_h = a->tex.t[ti].h; }
        }
        if (!strcmp(f->name, "conduitmditc_tt21i") && a->main_face < 0) a->main_face = i;
        if (!strcasecmp(a->language, "Korean") && !strcmp(f->name, "conduitmditc_tt21i_korean"))
            a->main_face = i;
    }
    if (a->npk > 1) qsort(a->pk, (size_t)a->npk, sizeof(UgAssetPackage), cmp_pkg);

    char sum[200];
    snprintf(sum, sizeof sum, "%d screens, %d textures, %d fonts, %d strings (%s)",
             a->npk, a->tex.n, a->nface, a->strings.n, a->language);
    if (a->npk == 0) {
        if (msg && msglen) snprintf(msg, msglen, "no screen packages found under %s (%s)", a->dir, sum);
        return 0;
    }
    if (msg && msglen) snprintf(msg, msglen, "%s", sum);
    return 1;
}

int ug_assets_open(UgAssets *a, const char *dir, const char *language, char *msg, size_t msglen) {
    return assets_open(a, dir, language, msg, msglen, 0);
}

int ug_assets_open_ingame(UgAssets *a, const char *dir, const char *language, char *msg, size_t msglen) {
    return assets_open(a, dir, language, msg, msglen, 1);
}

int ug_assets_load_tuning(UgAssets *a) {
    static const char *paths[] = {"GLOBAL/InGamePerformanceTuning.bun", "GLOBAL/InGamePerformanceTuning.lzc"};
    char used[128]; UgBuf b;
    if (!a) return 0;
    if (ug_assets_package(a, "UI_PerformanceDyno_MAIN.fng")) return 1;
    if (!load_first(a, paths, 2, paths[0], &b, used, sizeof used)) return 0;
    int before = a->npk;
    walk_file(a, &b, used, 0);
    ug_texlib_index(&a->tex);
    if (a->npk > 1) qsort(a->pk, (size_t)a->npk, sizeof(UgAssetPackage), cmp_pkg);
    return a->npk > before && ug_assets_package(a, "UI_PerformanceDyno_MAIN.fng") != NULL;
}

static int visit_textures(void *u, const UgChunkRef *c) {
    UgAssets *a = (UgAssets *)u;
    char err[128];
    if (c->id != 0xB3300000u) return 0;
    if (!ug_texpack_parse(&a->tex, c, err, sizeof err)) logf_(a, "warning: texture pack: %s\n", err, 0);
    return 1;
}
int ug_assets_add_textures(UgAssets *a, const char *rel) {
    char path[1100], err[160];
    UgBuf b;
    if (!resolve_ci(a->dir, rel, path, sizeof path) || !ug_bundle_read(path, &b, err, sizeof err)) return 0;
    UgBuf *ne = (UgBuf *)realloc(a->extra, sizeof(UgBuf) * (size_t)(a->nextra + 1));
    if (!ne) { ug_buf_free(&b); return 0; }
    a->extra = ne;
    a->extra[a->nextra++] = b;                 /* the library points into it: it lives as long as the assets */
    int before = a->tex.n;
    ug_chunks_walk(b.data, b.len, visit_textures, a, err, sizeof err);
    for (int i = before; i < a->tex.n; i++) snprintf(a->tex.t[i].source, sizeof a->tex.t[i].source, "%s/%s", a->dir, rel);
    if (a->tex.n > before) ug_texlib_index(&a->tex);
    return a->tex.n - before;
}

void ug_assets_close(UgAssets *a) {
    for (int i = 0; i < a->npk; i++) { free(a->pk[i].name); free(a->pk[i].data); }
    free(a->pk);
    for (int i = 0; i < a->nface; i++) ug_face_free(&a->face[i]);
    free(a->face);
    ug_texlib_free(&a->tex);
    ug_strtab_free(&a->strings);
    for (int i = 0; i < a->nfiles; i++) ug_buf_free(&a->files[i]);
    for (int i = 0; i < a->nextra; i++) ug_buf_free(&a->extra[i]);
    free(a->extra);
    memset(a, 0, sizeof *a);
}

const UgAssetPackage *ug_assets_package_by_key(const UgAssets *a, uint32_t key) {
    for (int i = 0; i < a->npk; i++) if (a->pk[i].key == key) return &a->pk[i];
    return NULL;
}
const UgAssetPackage *ug_assets_package(const UgAssets *a, const char *name) {
    return ug_assets_package_by_key(a, ug_hash_upper(name));
}
int ug_assets_package_count(const UgAssets *a) { return a->npk; }
const UgAssetPackage *ug_assets_package_at(const UgAssets *a, int i) {
    return (i >= 0 && i < a->npk) ? &a->pk[i] : NULL;
}

const UgFace *ug_assets_main_face(const UgAssets *a) {
    return a->main_face >= 0 ? &a->face[a->main_face] : NULL;
}

const UgFace *ug_assets_face(const UgAssets *a, const char *res_name) {
    char nm[64];
    ug_assets_font_name(a->language, res_name, nm, sizeof nm);
    for (int i = 0; i < a->nface; i++)
        if (!strcmp(a->face[i].name, nm) && a->face[i].tex > 0) return &a->face[i];
    return NULL; /* missing requested font is unavailable, never another font */
}

int ug_assets_texture_for(const UgAssets *a, const char *res_name) {
    int i=ug_texlib_find(&a->tex,ug_texture_key(res_name));
    return i>=0 && ug_texlib_pixels((UgTexLib *)&a->tex,i) ? i : -1;
}
int ug_assets_texture_by_name(const UgAssets *a, const char *base_name) {
    int i=ug_texlib_find(&a->tex,ug_hash_upper(base_name));
    return i>=0 && ug_texlib_pixels((UgTexLib *)&a->tex,i) ? i : -1;
}

int ug_skin_resolve(UgSkin *sk, const UgAssets *a) {
    memset(sk, 0, sizeof *sk);
    static const struct { size_t off; const char *name; } ROLE[] = {
        {offsetof(UgSkin, box_b), "U2_Menu_Box"}, {offsetof(UgSkin, box_w), "U2_Menu_Box_White"},
        {offsetof(UgSkin, corner_b), "U2_Menu_RoundedCorner"}, {offsetof(UgSkin, corner_w), "U2_Menu_Corner_white"},
        {offsetof(UgSkin, cap), "U2_Menu_Text_Corner"},
        {offsetof(UgSkin, arrow), "U2_Menu_Arrow"}, {offsetof(UgSkin, arrow_w), "U2_Menu_Arrow_White"},
        {offsetof(UgSkin, arrow_hl), "U2_Menu_Arrow_highlight"},
        {offsetof(UgSkin, scr_tab), "U2_Scroller_Tab"}, {offsetof(UgSkin, scr_dot), "U2_Scroller_Corner"},
        {offsetof(UgSkin, icon_hl), "U2_Icon_Highlight"}, {offsetof(UgSkin, icon_back), "U2_CarSelect_icon_backing"},
        {offsetof(UgSkin, slider_bg), "U2_temp_sliderBG"}, {offsetof(UgSkin, slider_fill_corner), "U2_temp_slider_fill_corner"},
        {offsetof(UgSkin, slider_knob), "U2_SliderBar_Tab"}, {offsetof(UgSkin, white), "White16x16_pure_white"},
        {offsetof(UgSkin, pill), "UI_PC_Generic_Button"}, {offsetof(UgSkin, pill_glow), "UI_PC_Generic_Button_Glow"},
        {offsetof(UgSkin, save), "U2_Save_Icon"},
        {offsetof(UgSkin, cursor), UG_CURSOR_TEXTURE},        /* 4.6: key hash("PC_CURSOR") in the PC global pack */
    };
    int n = 0;
    for (size_t i = 0; i < sizeof ROLE / sizeof ROLE[0]; i++) {
        int t = ug_assets_texture_by_name(a, ROLE[i].name);
        if (t >= 0) { *(int *)((char *)sk + ROLE[i].off) = t + 1; n++; }
    }
    /* The slider backing is a soft bar that need not be vertically centred in its texture: find the centroid of its
     * alpha so that fills and knobs can be centred on the bar rather than on the quad. */
    if (sk->slider_bg) {
        const UgTexture *t = &a->tex.t[sk->slider_bg - 1];
        const uint8_t *px = ug_texlib_pixels((UgTexLib *)&a->tex, sk->slider_bg - 1);
        if (px && t->w > 0 && t->h > 0) {
            double sum = 0, wy = 0;
            for (int y = 0; y < t->h; y++) {
                double row = 0;
                for (int x = 0; x < t->w; x++) row += px[((size_t)y * (size_t)t->w + (size_t)x) * 4 + 3];
                sum += row; wy += row * ((double)y + 0.5);
            }
            if (sum > 0) sk->slider_bg_dy = (float)((0.5 * t->h - wy / sum) / t->h);
        }
    }
    return n;
}

int ug_assets_textures_with_prefix(const UgAssets *a, const char *prefix, int *out, int cap) {
    size_t pl = strlen(prefix);
    int n = 0;
    for (int i = 0; i < a->tex.n && n < cap; i++)
        if (!strncasecmp(a->tex.t[i].name, prefix, pl)) out[n++] = i + 1;
    /* insertion sort by stored name */
    for (int i = 1; i < n; i++) {
        int v = out[i], j = i - 1;
        while (j >= 0 && strcasecmp(a->tex.t[out[j] - 1].name, a->tex.t[v - 1].name) > 0) { out[j + 1] = out[j]; j--; }
        out[j + 1] = v;
    }
    return n;
}

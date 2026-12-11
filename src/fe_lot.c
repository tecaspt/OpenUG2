/* fe_lot.c -- see fe_lot.h. Package binding follows fe_car.c (UI_QRCarSelect). */
#include "fe_lot.h"
#include "fe_rating_bars.h"
#include "car_rating.h"
#include "car_region.h"
#include "fe_binding.h"
#include "fe_screen.h"
#include "gui_view.h"
#include "ugui/ugui_core.h"
#include "ugui/ugui_canvas.h"
#include "ugui/ugui_face.h"

#include <stdio.h>
#include <string.h>

#define FEL_PREVIEW_DELAY 0.3f   /* same debounce as fec_sync */
/* [inferred] Header width: from the header's left edge to the rail's right end (ScrollBar, 0xddefc, 564 wide). */
#define FEL_HEADER_W 578.0f

void fel_open(FeLot *l, const FeLotCar *cars, int n, int must_buy, long long bank) {
    memset(l, 0, sizeof *l);
    if (n < 0 || !cars) n = 0;
    if (n > FEL_MAX) n = FEL_MAX;
    for (int i = 0; i < n; i++) { l->car[i] = cars[i]; l->car[i].name[sizeof l->car[i].name - 1] = 0; }
    l->n = n;
    l->must_buy = must_buy != 0;
    l->bank = bank;
    l->header_scale = 1;
    for (int i = 0; i < n; i++) if (!l->car[i].owned) { l->sel = i; break; }
}

const char *fel_selected(const FeLot *l) { return l && l->n ? l->car[l->sel].name : ""; }

FelEvent fel_input(FeLot *l, int in) {
    if (!l) return FEL_EV_NONE;
    if (l->purchase.open) {
        switch (in) {
        case FES_IN_LEFT: gd_input(&l->purchase, GD_IN_LEFT); break;
        case FES_IN_RIGHT: gd_input(&l->purchase, GD_IN_RIGHT); break;
        case FES_IN_ACCEPT: gd_input(&l->purchase, GD_IN_ACCEPT); break;
        case FES_IN_BACK: gd_input(&l->purchase, GD_IN_BACK); break;
        }
        return FEL_EV_NONE;
    }
    switch (in) {
    case FES_IN_LEFT: case FES_IN_RIGHT: {
        int next = l->sel + (in == FES_IN_LEFT ? -1 : 1);
        l->msg = FEL_MSG_NONE;
        if (next >= 0 && next < l->n) { l->sel = next; l->preview_wait = 0; l->preview[0] = 0; }
        return FEL_EV_NONE;
    }
    case FES_IN_ACCEPT: {
        if (!l->n) return FEL_EV_NONE;
        if (l->car[l->sel].owned) { l->msg = FEL_MSG_SAME_CAR; return FEL_EV_NONE; }
        GdSpec spec;
        gd_spec(&spec, GD_LOT_PURCHASE, NULL);
        gd_open(&l->purchase, &spec);
        l->msg = FEL_MSG_NONE;
        return FEL_EV_NONE;
    }
    case FES_IN_BACK:
        if (l->must_buy) { l->msg = FEL_MSG_MUST_BUY; return FEL_EV_NONE; }
        l->msg = FEL_MSG_NONE;
        return FEL_EV_LEAVE;
    default: return FEL_EV_NONE;
    }
}

FelEvent fel_advance(FeLot *l, float seconds) {
    if (!l || !l->n) return FEL_EV_NONE;
    if (seconds > 0) l->preview_wait += seconds;
    if (l->preview_wait >= FEL_PREVIEW_DELAY) snprintf(l->preview, sizeof l->preview, "%s", l->car[l->sel].name);
    gd_update(&l->purchase, seconds);
    return gd_poll(&l->purchase) == GD_RES_FIRST ? FEL_EV_BUY : FEL_EV_NONE;
}

/* ---- package binding ---- */

/* Retail text with its first "%s" replaced by `arg`; no other conversion is interpreted. */
static void fill_arg(char *out, size_t cap, const char *fmt, const char *arg) {
    const char *at = strstr(fmt, "%s");
    if (!at) { snprintf(out, cap, "%s", fmt); return; }
    snprintf(out, cap, "%.*s%s%s", (int)(at - fmt), fmt, arg, at + 2);
}

static int lot_set(void) {
    for (unsigned k = 0; k < sizeof fe_binding_sets / sizeof fe_binding_sets[0]; k++)
        if (!strcmp(fe_binding_sets[k].package, "UI_CareerCarLot.fng")) return (int)k;
    return -1;
}

typedef enum { LOT_REGION_US, LOT_REGION_EU, LOT_REGION_JP, LOT_REGION_OTHER } LotRegion;

typedef struct {
    FeLot *lot;
    LotRegion region;
    int english;
} LotLogoContext;

static int lot_has_language(const UgAssets *assets, const char *name) {
    char path[576];
    snprintf(path, sizeof path, "%s/LANGUAGES/%s.bin", assets->dir, name);
    FILE *file = fopen(path, "rb");
    if (!file) {
        snprintf(path, sizeof path, "%s/LANGUAGES/%s.bin.bacc", assets->dir, name);
        file = fopen(path, "rb");
    }
    if (!file) return 0;
    fclose(file);
    return 1;
}

static LotRegion lot_data_region(const UgAssets *assets) {
    /* Retail's build region is separate from the language and career unlock column.
     * The European distribution includes Dutch and Danish alongside Japanese.
     * One source of truth with the car filter: a US root (agree.usa) is US even
     * when every language is installed. */
    if (car_region_from_root(assets->dir) == CAR_REGION_US) return LOT_REGION_US;
    if (lot_has_language(assets, "Dutch") || lot_has_language(assets, "Danish"))
        return LOT_REGION_EU;
    if (lot_has_language(assets, "Japanese")) return LOT_REGION_JP;
    if (lot_has_language(assets, "Korean") || lot_has_language(assets, "Chinese") ||
        lot_has_language(assets, "Thailand"))
        return LOT_REGION_OTHER;
    return LOT_REGION_US;
}

static const char *lot_logo_make(const LotLogoContext *logos, const char *model,
                                 const char *make) {
    /* Retail 0x511ea7–0x511f2c. Use model names so the lookup survives reordered data. */
    if (logos->region == LOT_REGION_JP) {
        if (!strcmp(model, "G35")) return "NISSAN";
        if (!strcmp(model, "IS300")) return "TOYOTA";
    }
    if (logos->region != LOT_REGION_US && !strcmp(model, "CORSA"))
        return logos->region == LOT_REGION_EU && logos->english ? "VAUXHALL" : "OPEL";
    return make;
}

/* The selected-car images use the model record from GLOBALB (retail 0x511e60). */
static int lot_make_logos(void *context, const UgChunkRef *chunk) {
    const LotLogoContext *logos = context;
    FeLot *l = logos->lot;
    const size_t stride = 0x890;
    if (chunk->id != 0x34600 || chunk->size < 8 || (chunk->size - 8) % stride)
        return 0;
    for (size_t off = 8; off < chunk->size; off += stride) {
        const char *model = (const char *)chunk->payload + off;
        const char *make = model + 0xc0;
        if (!memchr(model, 0, 32) || !*make || !memchr(make, 0, 32)) continue;
        for (int i = 0; i < l->n; i++) {
            if (strcmp(model, l->car[i].name)) continue;
            char key[64];
            snprintf(key, sizeof key, "CARSELECT_MANUFACTURER_%s", lot_logo_make(logos, model, make));
            l->make_logo[i] = ug_hash_upper(key);
        }
    }
    return 1;
}

void fel_make_logos(FeLot *l, const UgAssets *a) {
    LotLogoContext logos = {l, lot_data_region(a),
                           ug_hash_upper(a->language) == ug_hash_upper("English")};
    memset(l->make_logo, 0, sizeof l->make_logo);
    for (int i = 0; i < a->nfiles; i++)
        if (!strncmp(a->file_names[i], "GLOBAL/", 7))
            ug_chunks_walk(a->files[i].data, a->files[i].len, lot_make_logos, &logos, NULL, 0);
}

/* Retail selection refresh 0x496160 uses the stock physics record for
 * the browsed car. Read the same decoded GLOBALB used by the FE. */
static void lot_stock_ratings(FeLot *l, const UgAssets *a) {
    CratData *data = NULL;
    int missing = 0;
    for (int i = 0; i < l->n; i++) missing |= !l->car[i].rated;
    if (!missing) return;

    for (int i = 0; i < a->nfiles; i++) {
        if (!strncmp(a->file_names[i], "GLOBAL/", 7) &&
            crat_parse(&data, a->files[i].data, a->files[i].len)) break;
    }
    if (!data && !crat_load(&data, a->dir)) return;
    for (int i = 0; i < l->n; i++) {
        FeLotCar *car = &l->car[i];
        if (!car->rated) car->rated = crat_rating(data, car->name, car->rating);
    }
    crat_free(data);
}

int fel_bind(FeLot *l, GvScreen *s, const UgAssets *a) {
    if (l) l->header_scale = 1;           /* a fresh scene carries the authored header size */
    if (!gv_screen_load(s, a, "UI_CareerCarLot.fng")) return 0;
    int set = lot_set();
    if (set < 0) { snprintf(s->status, sizeof s->status, "car lot identity set missing"); return 0; }
    for (int i = 0; i < fe_binding_sets[set].count; i++)
        if (fe_identity_find(s->pk, &fe_binding_sets[set].identity[i]) < 0) {
            snprintf(s->status, sizeof s->status, "car lot identity mismatch (GUID %05x)", (unsigned)fe_binding_sets[set].identity[i].guid);
            return 0;
        }
    if (l) {
        lot_stock_ratings(l, a);
        fel_make_logos(l, a);
    }
    return 1;
}

static const char *lot_display_name(const UgAssets *a, const char *name) {
    char key[80];
    snprintf(key, sizeof key, "CAR_NAME_%s", name);
    return gv_text(a, ug_hash_upper(key), name);
}

void fel_purchase_text(FeLot *l, const UgAssets *a) {
    GdSpec *spec = &l->purchase.spec;
    if (!spec->message_key) return;
    fill_arg(l->question, sizeof l->question, gv_text(a, spec->message_key, spec->message),
             lot_display_name(a, fel_selected(l)));
    spec->message = l->question;
    spec->message_key = 0;
}

void fel_sync(FeLot *l, GvScreen *s) {
    if (!l || !s || !s->loaded) return;
    const UgAssets *a = s->assets;
    const char *name = fel_selected(l);
    const char *display = l->n ? lot_display_name(a, name) : "";
    switch (l->msg) {
    case FEL_MSG_SAME_CAR: fill_arg(l->caption, sizeof l->caption, gv_text(a, 0x7ee84e4eu, "You're already driving your %s!"), display); break;  /* CAR_SELECT_SAME_CAR */
    case FEL_MSG_MUST_BUY: snprintf(l->caption, sizeof l->caption, "%s", gv_text(a, 0x272ebebau, "Rachel needs her car back. You have to select a new car before you leave.")); break;  /* CAR_LOT_MUST_BUY */
    default: snprintf(l->caption, sizeof l->caption, "%s", gv_text(a, 0x7edc9715u, "Car Lot")); break;  /* CAREER_CAR_LOT_TITLE */
    }
    /* [inferred] "Bank:" (HUD_BANK 0x3298ccdb) followed by the amount in the authored "$999999999" form. */
    snprintf(l->cash, sizeof l->cash, "%s $%lld", gv_text(a, 0x3298ccdbu, "Bank:"), l->bank);
    l->status[0] = 0;
    for (int i = 0; i < s->scene.n; i++) {
        UgNode *n = &s->scene.nodes[i];
        uint32_t g = n->obj->guid;
        if (g == 0xdcc1b) {                                   /* car name */
            n->text_override = display; n->app_hidden = !l->n;
            /* [data] authored black at alpha 0 (UI_CareerCarLot node 58); its scripts, not the host, decide
               when it shows. Forcing alpha 255 drew a stray black model name under the turntable. */
        }
        if (g == 0xddf04) {                                   /* header: title or the current prompt */
            n->text_override = l->caption;
            /* Platform adaptation: a long prompt (CAR_LOT_MUST_BUY) is scaled to the header width rather than clipped. */
            float tw = 0, th = 0, k = 1;
            const UgFace *was = ug_text_face();
            if (n->face) ug_text_set_face(n->face);
            if (ug_text_face()) ug_text_measure(l->caption, 1, 0, 0, UG_GLYPHS_MOUSE, &tw, &th);
            ug_text_set_face(was);
            if (tw > FEL_HEADER_W) k = FEL_HEADER_W / tw;
            if (k != l->header_scale) {
                float sz[3] = { n->obj->size[0] * k, n->obj->size[1] * k, n->obj->size[2] };
                ug_scene_app_write(&s->scene, i, UG_P_SIZE, 3, sz);
                l->header_scale = k;
            }
        }
        if (g == 0xe1c11) n->text_override = l->cash;         /* PLAYER_CASH */
        if (g == 0xe1c10) n->app_hidden = 1;                  /* PLAYER NAME shares the cash position */
        /* Rating group: shown when the browsed car has a rating (retail Car Lot init 0x4a22a0). */
        if (g == 0xe1d21) n->app_hidden = !(l->n && l->car[l->sel].rated);
        if (g == 0xdcac4) {                                   /* ManufacturerLogo */
            /* 0x4afe22–0x4afe52 swaps only the texture on the authored image. */
            uint32_t key = l->n ? l->make_logo[l->sel] : 0;
            int tex = key ? gv_texture(a, key) : 0;
            if (l->n && !tex) tex = gv_texture(a, ug_hash_upper("GENERICPLACEHOLDER"));
            n->tex_override = tex;
            n->app_hidden = !tex;
        }
        if (g == 0xdcac7) {                                   /* CarBadge */
            char lk[80]; snprintf(lk, sizeof lk, "SECONDARY_LOGO_%s", name);
            int tex = l->n ? gv_texture(a, ug_hash_upper(lk)) : 0;
            n->tex_override = tex; n->app_hidden = !tex;
            if (!tex && l->n) snprintf(l->status, sizeof l->status, "car model logo unavailable: %.31s", name);
            if (tex) { float white[4] = { 255, 255, 255, 255 }; ug_scene_app_write(&s->scene, i, UG_P_COLOR, 4, white); }
        }
    }
    if (l->n && l->car[l->sel].rated) fe_rating_bars(s, l->car[l->sel].rating);
    ug_scene_relayout(&s->scene);
}

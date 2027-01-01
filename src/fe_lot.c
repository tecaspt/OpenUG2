/* fe_lot.c -- see fe_lot.h. Package binding follows fe_car.c (UI_QRCarSelect). */
#include "fe_lot.h"
#include "fe_rating_bars.h"
#include "car_rating.h"
#include "fe_binding.h"
#include "fe_screen.h"
#include "fe_menu.h"
#include "pause_menu_layout.h"
#include "gui_view.h"
#include "ugui/ugui_core.h"
#include "ugui/ugui_canvas.h"
#include "ugui/ugui_face.h"
#include "ugui/ugui_bundle.h"

#include <stdio.h>
#include <stdlib.h>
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

void fel_buy_failed(FeLot *l, const char *model, int save_failed) {
    if (!l) return;
    if (model && model[0]) for (int i = 0; i < l->n; i++)
        if (!l->car[i].owned && !strcmp(l->car[i].name, model)) { l->sel = i; break; }
    l->press.button = 0;
    memset(&l->purchase, 0, sizeof l->purchase);
    l->preview_wait = 0;
    l->preview[0] = 0;
    l->preview_blocked = !save_failed;
    l->msg = save_failed ? FEL_MSG_SAVE_FAILED : FEL_MSG_UNAVAILABLE;
}

void fel_preview_retry(FeLot *l) {
    if (!l || !l->preview_blocked) return;
    l->preview_blocked = 0;
    l->preview_wait = 0;
    l->preview[0] = 0;
    l->msg = FEL_MSG_NONE;
}

const char *fel_selected(const FeLot *l) { return l && l->n ? l->car[l->sel].name : ""; }

void fel_format_cash(char *out, unsigned cap, long long bank) {
    char raw[32];
    snprintf(raw, sizeof raw, "%lld", bank);
    unsigned len = (unsigned)strlen(raw), start = raw[0] == '-', pos = 0;
    for (unsigned i = 0; i < len; i++) {
        if (i > start && (len - i) % 3 == 0 && pos + 1 < cap) out[pos++] = ',';
        if (pos + 1 < cap) out[pos++] = raw[i];
    }
    if (cap) out[pos] = 0;
}

/* Lot buttons share the window-space swipe threshold with menu browsing.
 * Track the originating touch device as well as the finger (or the mouse).
 * Once disarmed, only a new down can supply another answer. */
static int lot_dialog_hit(const GuiDialog *dialog, float x, float y) {
    for (int i = 0; i < 2; i++) {
        float e[4];
        gd_spec_button_extent(&dialog->spec, i, e);
        if (x >= e[0] && x <= e[2] && y >= e[1] && y <= e[3]) return i + 1;
    }
    return 0;
}

static GdInput lot_dialog_key(const SDL_Event *e) {
    if (e->type == SDL_KEYDOWN && !e->key.repeat) {
        switch (e->key.keysym.sym) {
        case SDLK_LEFT: return GD_IN_LEFT;
        case SDLK_RIGHT: return GD_IN_RIGHT;
        case SDLK_RETURN: case SDLK_KP_ENTER: return GD_IN_ACCEPT;
        case SDLK_ESCAPE: return GD_IN_BACK;
        }
    } else if (e->type == SDL_CONTROLLERBUTTONDOWN) {
        switch (e->cbutton.button) {
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return GD_IN_LEFT;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return GD_IN_RIGHT;
        case SDL_CONTROLLER_BUTTON_A: case SDL_CONTROLLER_BUTTON_START: return GD_IN_ACCEPT;
        case SDL_CONTROLLER_BUTTON_B: case SDL_CONTROLLER_BUTTON_BACK: return GD_IN_BACK;
        }
    } else if (e->type == SDL_MOUSEBUTTONDOWN && e->button.which != SDL_TOUCH_MOUSEID &&
               e->button.button == SDL_BUTTON_RIGHT) return GD_IN_BACK;
    return GD_IN_NONE;
}

GdInput fel_dialog_event(FeLot *l, const SDL_Event *e, int w, int h) {
    if (!l || !e || !l->purchase.open || l->purchase.closing) return GD_IN_NONE;
    GdInput in = lot_dialog_key(e);
    if (in) {
        l->press.button = 0;
        gd_input(&l->purchase, in);
        return in;
    }
    if (e->type == SDL_APP_WILLENTERBACKGROUND || e->type == SDL_APP_DIDENTERBACKGROUND ||
        (e->type == SDL_WINDOWEVENT && (e->window.event == SDL_WINDOWEVENT_FOCUS_LOST ||
          e->window.event == SDL_WINDOWEVENT_HIDDEN || e->window.event == SDL_WINDOWEVENT_SIZE_CHANGED))) {
        l->press.button = 0;
        return GD_IN_NONE;
    }
    float px, py;
    int64_t device, finger = 0;
    int touch = e->type == SDL_FINGERDOWN || e->type == SDL_FINGERMOTION || e->type == SDL_FINGERUP;
    if (touch) {
        if (e->tfinger.touchId == SDL_MOUSE_TOUCHID) return GD_IN_NONE;
        device = e->tfinger.touchId;
        finger = e->tfinger.fingerId;
        px = e->tfinger.x * w;
        py = e->tfinger.y * h;
    } else if (e->type == SDL_MOUSEMOTION) {
        if (e->motion.which == SDL_TOUCH_MOUSEID) return GD_IN_NONE;
        device = e->motion.which;
        px = e->motion.x;
        py = e->motion.y;
    } else if ((e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEBUTTONUP) &&
               e->button.which != SDL_TOUCH_MOUSEID && e->button.button == SDL_BUTTON_LEFT) {
        device = e->button.which;
        px = e->button.x;
        py = e->button.y;
    } else return GD_IN_NONE;

    if (w <= 0 || h <= 0 || !isfinite(px) || !isfinite(py)) {
        l->press.button = 0;
        return GD_IN_NONE;
    }
    float x, y;
    pause_menu_to_virtual(pause_menu_transform(w, h), px, py, &x, &y);
    int hit = lot_dialog_hit(&l->purchase, x - 320, y - 240);
    int same = l->press.touch == touch && l->press.device == device && l->press.finger == finger;
    if (e->type == SDL_FINGERDOWN || e->type == SDL_MOUSEBUTTONDOWN) {
        if (l->press.button && !same) {
            l->press.button = 0;
            return GD_IN_NONE;
        }
        l->press = (FelPress){ .button = hit, .touch = touch, .device = device, .finger = finger, .x = px, .y = py };
        return GD_IN_NONE;
    }
    if (!l->press.button || !same) return GD_IN_NONE;
    if (hit != l->press.button || fabsf(px - l->press.x) >= 44.f || fabsf(py - l->press.y) >= 44.f ||
        (e->type == SDL_MOUSEMOTION && !(e->motion.state & SDL_BUTTON_LMASK))) {
        l->press.button = 0;
        return GD_IN_NONE;
    }
    if (e->type != SDL_MOUSEBUTTONUP && e->type != SDL_FINGERUP) return GD_IN_NONE;
    l->press.button = 0;
    gd_input(&l->purchase, hit == 1 ? GD_IN_LEFT : GD_IN_RIGHT);
    gd_input(&l->purchase, GD_IN_ACCEPT);
    return GD_IN_ACCEPT;
}

int fel_leave_allowed(int must_buy) { return !must_buy; }

FelEvent fel_input(FeLot *l, int in) {
    if (!l) return FEL_EV_NONE;
    if (l->purchase.open) {
        l->press.button = 0;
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
        if (next >= 0 && next < l->n) { l->sel = next; l->preview_wait = 0; l->preview[0] = 0; l->preview_blocked = 0; }
        return FEL_EV_NONE;
    }
    case FES_IN_ACCEPT: {
        if (!l->n) return FEL_EV_NONE;
        if (l->car[l->sel].owned) { l->msg = FEL_MSG_SAME_CAR; return FEL_EV_NONE; }
        if (l->car[l->sel].price > l->bank) { l->msg = FEL_MSG_NO_FUNDS; return FEL_EV_NONE; }
        GdSpec spec;
        gd_spec(&spec, GD_LOT_PURCHASE, NULL);
        l->press.button = 0;
        gd_open(&l->purchase, &spec);
        l->msg = FEL_MSG_NONE;
        return FEL_EV_NONE;
    }
    case FES_IN_BACK:
        if (!fel_leave_allowed(l->must_buy)) { l->msg = FEL_MSG_MUST_BUY; return FEL_EV_NONE; }
        l->msg = FEL_MSG_NONE;
        return FEL_EV_LEAVE;
    default: return FEL_EV_NONE;
    }
}

FelEvent fel_advance(FeLot *l, float seconds) {
    if (!l || !l->n) return FEL_EV_NONE;
    if (!l->preview_blocked) {
        if (seconds > 0) l->preview_wait += seconds;
        if (l->preview_wait >= FEL_PREVIEW_DELAY) snprintf(l->preview, sizeof l->preview, "%s", l->car[l->sel].name);
    }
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

typedef struct {
    FeLot *lot;
    FelRegion region;
    int english;
} LotLogoContext;

FelRegion fel_logo_region(const char *setting) {
    if (!setting || !*setting || !strcmp(setting, "us")) return FEL_REGION_US;
    if (!strcmp(setting, "eu")) return FEL_REGION_EU;
    if (!strcmp(setting, "jp")) return FEL_REGION_JP;
    if (!strcmp(setting, "other")) return FEL_REGION_OTHER;
    fprintf(stderr, "unknown OPENUG2_RETAIL_REGION '%s'; using us\n", setting);
    return FEL_REGION_US;
}

const char *fel_logo_make(FelRegion region, int english, unsigned index, const char *make) {
    /* Retail 0x511ea7–0x511f2c. */
    if (region == FEL_REGION_JP) {
        if (index == 0x17) return "NISSAN";
        if (index == 0x0e) return "TOYOTA";
    }
    if (region != FEL_REGION_US && index == 7)
        return region == FEL_REGION_EU && english ? "VAUXHALL" : "OPEL";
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
        /* 0x511e83–0x511e8e hashes even an empty make before applying
         * the regional overrides at 0x511ea7–0x511f2c. */
        if (!memchr(model, 0, 32) || !memchr(make, 0, 32)) continue;
        for (int i = 0; i < l->n; i++) {
            /* 0x511e60 reads one active GLOBALB record. Preserve a
             * resolved key if another asset or the disk fallback repeats it. */
            if (l->make_logo[i] || strcmp(model, l->car[i].name)) continue;
            char key[64];
            snprintf(key, sizeof key, "CARSELECT_MANUFACTURER_%s", fel_logo_make(logos->region, logos->english, (unsigned)((off - 8) / stride), make));
            l->make_logo[i] = ug_hash_upper(key);
        }
    }
    return 1;
}

void fel_make_logos(FeLot *l, const UgAssets *a) {
    LotLogoContext logos = {l, fel_logo_region(getenv("OPENUG2_RETAIL_REGION")),
                           ug_hash_upper(a->language) == ug_hash_upper("English")};
    memset(l->make_logo, 0, sizeof l->make_logo);
    for (int i = 0; i < a->nfiles; i++)
        if (!strncmp(a->file_names[i], "GLOBAL/", 7))
            ug_chunks_walk(a->files[i].data, a->files[i].len, lot_make_logos, &logos, NULL, 0);
    /* 0x511e60–0x511e8e uses the same GLOBALB car records as the
     * ratings. The asset set may omit that decoded file even when the
     * installed stock records are available on disk. */
    int missing = 0;
    for (int i = 0; i < l->n; i++) missing |= !l->make_logo[i];
    if (missing) {
        char path[1024];
        UgBuf buf = {0};
        snprintf(path, sizeof path, "%s/GLOBAL/GLOBALB.BUN", a->dir);
        if (ug_bundle_read(path, &buf, NULL, 0)) {
            ug_chunks_walk(buf.data, buf.len, lot_make_logos, &logos, NULL, 0);
            ug_buf_free(&buf);
        }
    }
}

/* Retail selection refresh 0x496160 uses the stock physics record for
 * the browsed car. Read the same decoded GLOBALB used by the FE. */
static void lot_stock_ratings(FeLot *l, const UgAssets *a) {
    CratData *data = NULL;
    /* 0x496160–0x4961db resolves stock physics; a caller's modified-car
     * values are not a fallback when the stock data cannot be loaded. */
    for (int i = 0; i < l->n; i++) l->car[i].rated = 0;
    for (int i = 0; i < a->nfiles; i++) {
        if (!strncmp(a->file_names[i], "GLOBAL/", 7) &&
            crat_parse(&data, a->files[i].data, a->files[i].len)) break;
    }
    if (!data && !crat_load(&data, a->dir)) return;
    for (int i = 0; i < l->n; i++) {
        FeLotCar *car = &l->car[i];
        /* 0x496160–0x4961db resolves the selected stock physics block;
         * caller-supplied ratings may belong to a modified car. */
        car->rated = crat_rating(data, car->name, car->rating);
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
    case FEL_MSG_NO_FUNDS: snprintf(l->caption, sizeof l->caption, "%s", gv_text(a, 0xd1ac60beu, "You do not have enough bank to purchase this item.")); break;
    case FEL_MSG_UNAVAILABLE: snprintf(l->caption, sizeof l->caption, "This car is unavailable. Please choose another car."); break;
    case FEL_MSG_SAVE_FAILED: snprintf(l->caption, sizeof l->caption, "%s", gv_text(a, 0xa959b6beu, "Save Failed")); break;
    case FEL_MSG_FULL: snprintf(l->caption, sizeof l->caption, "Garage is full"); break; /* [inferred] */
    default: snprintf(l->caption, sizeof l->caption, "%s", gv_text(a, 0x7edc9715u, "Car Lot")); break;  /* CAREER_CAR_LOT_TITLE */
    }
    /* Shared PLAYER_CASH update: 0x537f28–0x537f38 formats the bank with %$d. */
    fel_format_cash(l->cash, sizeof l->cash, l->bank);
    if (l->msg == FEL_MSG_NONE && l->n && !l->car[l->sel].owned && l->car[l->sel].price > 0) {
        char title[sizeof l->caption];
        snprintf(title, sizeof title, "%s", l->caption);
        snprintf(l->caption, sizeof l->caption, "%.150s - $%d", title, l->car[l->sel].price);
    }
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
            /* 0x4afe6c–0x4afe8c uses GENERICPLACEHOLDER on lookup failure. */
            if (l->n && !tex) tex = gv_texture(a, ug_hash_upper("GENERICPLACEHOLDER"));
            n->tex_override = tex; n->app_hidden = !tex;
            if (!tex && l->n) snprintf(l->status, sizeof l->status, "car model logo unavailable: %.31s", name);
            if (tex) { float white[4] = { 255, 255, 255, 255 }; ug_scene_app_write(&s->scene, i, UG_P_COLOR, 4, white); }
        }
    }
    if (l->n && l->car[l->sel].rated) fe_rating_bars(s, l->car[l->sel].rating);
    ug_scene_relayout(&s->scene);
    fet_rail(s, l->n, l->sel);
    ug_scene_relayout(&s->scene);
}

/* Career graphics-shop vinyl flow. Node ids and language keys are verified against the
 * shipped UI_ChooseVinylLayer.fng and LANGUAGES/English.bin; docs/parity/VINYLS.md */
#include "fe_vinyl.h"
#include "fe_binding.h"
#include "fe_paint.h"
#include "fe_screen.h"
#include <stdio.h>
#include <string.h>

/* [data] Keys that all resolve in LANGUAGES/English.bin. The captions are retail's own:
 * CHOOSE_VINYL_LAYER on the layer page, PAINT_CHOOSE_VINYL_COLORS on the colour page,
 * CHOOSE_VINYL ("Apply Vinyl") once a design carries the row. Categories name themselves
 * through VINYL_CATEGORY_* and the layer slots through VINYL_LAYER_1..4. */
enum {
    KEY_CHOOSE_LAYER   = 0x2ac7d02du,   /* "Choose Vinyl Layer" */
    KEY_CHOOSE_COLORS  = 0xc034ce3du,   /* "Choose Vinyl Colors" */
    KEY_APPLY_VINYL    = 0x70b11cf1u,   /* "Apply Vinyl" */
    KEY_ADD_TO_SETUP   = 0x31fbc167u,   /* "Would you like to add this vinyl to your setup?" */
    KEY_CHANGE_OR_REMOVE = 0x6d7902cu,  /* "Would you like to change or remove this vinyl?" */
    KEY_REORDER        = 0xb9ac83ebu,   /* "Reorder Layers" */
    KEY_BANK           = 0x3298ccdbu,   /* "Bank:" */
    KEY_TOTAL          = 0x420aa71au,   /* "Total Cost:" */
    KEY_INSTALLED      = 0xed56be1fu,   /* "Installed" */
    KEY_FULL_WORN      = 0x80c151d5u,   /* the same question for a design on all four layers (0x563100) */
    KEY_FULL_APPLY     = 0xec8616fdu,   /* "Unique vinyls require all four vinyl layers ..." (0x559240) */
    KEY_NO_FUNDS       = 0xd1ac60beu,   /* "You do not have enough bank to purchase this item." */
    KEY_LOCKED         = 0xc9f7f7e5u,   /* "LOCKED" */
    KEY_ALREADY        = 0xda15d7e5u    /* "The part you are trying to apply is already installed!" */
};

/* Vinyl groups in menu order with their label and icon keys (0x546043-0x546257). */
static const struct { int cat; uint32_t key, icon; } cat_keys[CR_VINYL_GROUPS] = {
    {  1, 0x4e6ae825u, 0x2075eaf3u },   /* Tear Set */
    {  0, 0xb6d9a479u, 0x695654a8u },   /* Tear */
    {  3, 0xff8de430u, 0x4c12bc51u },   /* Stripe Set */
    {  2, 0xd2982464u, 0xf7352706u },   /* Stripes */
    {  5, 0x6e37cdc4u, 0x006a2c32u },   /* Splash Set */
    {  4, 0xd24c5678u, 0x16b5ce67u },   /* Splash */
    {  7, 0x687f411eu, 0x43a00accu },   /* Modern Set */
    {  6, 0xc436f812u, 0x08a07001u },   /* Modern */
    {  9, 0x4aa403deu, 0x4ef4919fu },   /* Flames Set */
    {  8, 0xb3ab0d65u, 0xf8148554u },   /* Flames */
    { 11, 0x0a16b73du, 0x8ca7c26bu },   /* Lightning Set */
    { 10, 0x588a0a91u, 0xf2173020u },   /* Lightning */
    { 13, 0x7f61feedu, 0x36da827bu },   /* Racing Set */
    { 12, 0xcee2f041u, 0x134c6830u },   /* Racing */
    { 15, 0x2909a9d3u, 0x4eece261u },   /* Flag Set */
    { 14, 0xb6d214e7u, 0x694ec516u },   /* Flag */
    { 17, 0xd55ad357u, 0x4bede425u },   /* Tribal Set */
    { 16, 0xd4c40cebu, 0x192d84dau },   /* Tribal */
    { 19, 0x3f6da129u, 0x31cfc477u },   /* Wild Set */
    { 18, 0xb6db5bfdu, 0x69580c2cu },   /* Wild */
    { 20, 0x913ac36au, 0x694fec66u },   /* Hoods */
    { 21, 0x64cf99a3u, 0xe22eb851u },   /* After Market */
    { 23, 0xb6cff09bu, 0x694ca0cau },   /* Body */
    { 24, 0xd6d115e4u, 0x1b3a8dd3u },   /* Unique */
    { 25, 0x6fd3b71cu, 0x0960dcabu },   /* Top Layer */
    { 26, 0x8e076becu, 0x0dd7673au },   /* Art Factory */
    { 27, 0x4a0c932du, 0x1ba508fcu },   /* Contest */
    { 22, 0x34e6adbau, 0x93ec1ce9u },   /* Sponsor */
};

/* [data] The four layer thumbnails are the numbered art slots of the package, authored
 * stacked on one another (each 10px up and left of the last). Their English names are
 * Bottom Layer / Middle Layer 1 / Middle Layer 2 / Top Layer, so the stack is named from
 * underneath and the selected layer is the one that ends up on top. */
static uint32_t layer_art(int layer) {
    switch (layer) {
    case 0: return 0x4b4e3888u;
    case 1: return 0x4b4e3889u;
    case 2: return 0x4b4e388au;
    default: return 0x4b4e388bu;
    }
}
static uint32_t layer_key(int layer) { return 0x27b8f0ddu + (uint32_t)layer; }   /* VINYL_LAYER_1..4 */

static int clampi(int v, int n) { return v < 0 || n <= 0 ? 0 : v >= n ? n - 1 : v; }

static uint32_t cat_key(int cat) {
    for (unsigned i = 0; i < sizeof cat_keys / sizeof cat_keys[0]; i++)
        if (cat_keys[i].cat == cat) return cat_keys[i].key;
    return 0;
}
static uint32_t cat_icon(int cat) {
    for (int i = 0; i < CR_VINYL_GROUPS; i++) if (cat_keys[i].cat == cat) return cat_keys[i].icon;
    return 0;
}

static int row_design(const FeVinyl *v, int row) {
    return row >= 0 && row < v->nrows ? v->rows[row] : -1;
}

const FeVinylDesign *fvt_selected(const FeVinyl *v) {
    if (!v || v->page == FVT_PAGE_LAYER) return NULL;
    int i = row_design(v, v->sel);
    return i < 0 ? NULL : &v->shop.design[i];
}

static void design_rows(FeVinyl *v) {
    v->nrows = 0;
    if (!v->ncat) return;
    int want = v->cats[v->cat_sel];
    for (int i = 0; i < v->shop.ndesign && v->nrows < FEV_MAX; i++)
        if (v->shop.design[i].category == want) v->rows[v->nrows++] = i;
    v->first = clampi(v->first, v->nrows);
    v->sel = clampi(v->sel, v->nrows);
}

/* An owned colour of the layer keeps its selection, otherwise the first colour the career has unlocked.
 * The design list also uses this, so that a row selected in the carousel already previews in
 * the colour the car would wear; only the layer row of an empty layer stays uncoloured. */
static void colour_defaults(FeVinyl *v) {
    const FeVinylDesign *d = fvt_selected(v);
    int colors = d ? d->colors : CR_VINYL_COLORS;
    if (colors > CR_VINYL_COLORS) colors = CR_VINYL_COLORS;
    /* Walks the catalogue once, filling each channel in turn, so a one-colour shop cannot
     * leave channels B and C pointing at a colour that does not exist. */
    int fill[CR_VINYL_COLORS];
    for (int c = 0; c < CR_VINYL_COLORS; c++) fill[c] = -1;
    for (int i = 0; i < v->shop.ncolor; i++) {
        const FeVinylColor *col = &v->shop.color[i];
        for (int c = 0; c < colors; c++) {
            if (fill[c] >= 0) continue;
            if (v->shop.current_colour[c] && col->paint.key == v->shop.current_colour[c])
                fill[c] = i;                                   /* the layer keeps its colour */
            else if (!v->shop.current_colour[c] && col->open && c == 0)
                fill[c] = i;                                   /* A takes the first open one */
        }
    }
    /* Channels with no stored colour get the next open catalogue entry after the previous
     * channel's, so A/B/C read as distinct choices rather than one colour three times. */
    int next = 0;
    for (int c = 0; c < CR_VINYL_COLORS; c++) {
        v->colour_sel[c] = -1;
        if (c >= colors) continue;
        if (fill[c] >= 0) { next = fill[c] + 1; v->colour_sel[c] = fill[c]; continue; }
        while (next < v->shop.ncolor && !v->shop.color[next].open) next++;
        if (next < v->shop.ncolor) { v->colour_sel[c] = next++; }
    }
}

/* The design the car wears while this screen is open: the pending pick once one is made,
 * else what the layer already holds. */
static const char *pending(const FeVinyl *v) {
    const FeVinylDesign *d = fvt_selected(v);
    return d ? d->token : v->shop.current;
}

static int pending_price(const FeVinyl *v) {
    const FeVinylDesign *d = fvt_selected(v);
    return d && !d->owned ? d->price : 0;   /* recolouring and removing are free */
}

void fvt_open(FeVinyl *v, const FeVinylShop *shop) {
    if (!v) return;
    memset(v, 0, sizeof *v);
    if (shop) v->shop = *shop;
    /* The snapshot owns the state that outlives one visit: which layer is being edited and
     * what it already wears. The shopper's position inside the list is deliberately not kept. */
    if (v->shop.layer < 0 || v->shop.layer >= CR_VINYL_LAYERS) v->shop.layer = 0;
    /* [data] The tabs are exactly the categories the car's own VINYLS.BIN can fill. */
    for (int k = 0; k < CR_VINYL_GROUPS && v->ncat < FEV_CATS; k++) {
        int c = cat_keys[k].cat;
        for (int i = 0; i < v->shop.ndesign; i++)
            if (v->shop.design[i].category == c) { v->cats[v->ncat++] = c; break; }
    }
    design_rows(v);
    colour_defaults(v);
}

uint32_t fvt_question(const FeVinyl *v) {
    if (!v->confirm || v->msg != FVT_MSG_CONFIRM) return 0;
    if (v->page == FVT_PAGE_LAYER) return v->shop.full_worn ? KEY_FULL_WORN : KEY_CHANGE_OR_REMOVE;
    const FeVinylDesign *d = fvt_selected(v);
    int any = 0;
    for (int i = 0; i < CR_VINYL_LAYERS; i++) any |= v->shop.worn[i][0] != 0;
    return d && d->full && any ? KEY_FULL_APPLY : KEY_ADD_TO_SETUP;
}
uint32_t fvt_notice(const FeVinyl *v) {
    const FeVinylDesign *d = fvt_selected(v);
    if (v->msg == FVT_MSG_REFUSED && d) return d->refusal;
    return v->msg == FVT_MSG_NO_FUNDS ? KEY_NO_FUNDS : v->msg == FVT_MSG_OWNED ? KEY_ALREADY : 0;
}

static void set_layer(FeVinyl *v, int layer) {
    v->shop.layer = layer;
    snprintf(v->shop.current, sizeof v->shop.current, "%s", v->shop.worn[layer]);
    memcpy(v->shop.current_colour, v->shop.worn_colour[layer], sizeof v->shop.current_colour);
    for (int i = 0; i < v->shop.ndesign; i++)
        v->shop.design[i].owned = v->shop.current[0] && !strcmp(v->shop.design[i].token, v->shop.current);
}

void fvt_decline(FeVinyl *v) {
    const FeVinylDesign *d = fvt_selected(v);
    memset(&v->req, 0, sizeof v->req);
    v->confirm = 0; v->msg = FVT_MSG_NONE;
    if (v->page == FVT_PAGE_COLOR && d && !d->colors) v->page = FVT_PAGE_DESIGN;   /* no colours to go back to */
}

void fvt_change(FeVinyl *v) {
    v->confirm = 0; v->msg = FVT_MSG_NONE;
    v->page = FVT_PAGE_DESIGN; v->sel = v->first = 0;
    for (int i = 0; i < v->shop.ndesign; i++)
        if (!strcmp(v->shop.design[i].token, v->shop.current))
            for (int c = 0; c < v->ncat; c++) if (v->cats[c] == v->shop.design[i].category) v->cat_sel = c;
    design_rows(v);
    for (int i = 0; i < v->nrows; i++)
        if (!strcmp(v->shop.design[v->rows[i]].token, v->shop.current)) v->sel = i;
    v->first = v->sel;
    design_rows(v);
    colour_defaults(v);
}

void fvt_refresh(FeVinyl *v, const FeVinylShop *shop, FvtMsg msg) {
    if (!v) return;
    int page = v->page, cat = v->cat_sel, sel = v->sel, first = v->first, confirm = v->confirm;
    int layer = v->shop.layer;
    FeVinylRequest req = v->req;
    fvt_open(v, shop);
    v->page = page; v->cat_sel = clampi(cat, v->ncat); v->confirm = confirm; v->req = req;
    v->shop.layer = layer;
    design_rows(v);
    v->first = clampi(first, v->nrows);
    v->sel = clampi(sel, v->nrows);
    v->msg = msg;
}

void fvt_preview(const FeVinyl *v, char *token, int cap, uint32_t colour[CR_VINYL_COLORS]) {
    if (cap > 0) token[0] = 0;
    for (int c = 0; c < CR_VINYL_COLORS; c++) colour[c] = 0;
    if (!v) return;
    const char *t = pending(v);
    if (!t || !t[0]) return;
    snprintf(token, (size_t)cap, "%s", t);
    const FeVinylDesign *d = fvt_selected(v);
    for (int c = 0; c < CR_VINYL_COLORS; c++) {
        int i = v->colour_sel[c];
        if (i >= 0 && i < v->shop.ncolor && (!d || c < d->colors))
            colour[c] = v->shop.color[i].paint.key;
        else if (!d) colour[c] = v->shop.current_colour[c];
    }
}

int fvt_preview_layer(const FeVinyl *v) { return v ? v->shop.layer : 0; }

/* The tab the shopper is on, so a host can keep the carousel in its snapshot across a
 * close/re-open (retail leaves the category chosen when you step out of the screen). */
int fvt_cat_sel(const FeVinyl *v) { return v ? v->cat_sel : 0; }
void fvt_set_cat_sel(FeVinyl *v, int i) { if (v) v->cat_sel = i; }

/* Colours are addressed by catalogue index (`colour_sel`), never by row position, so the
 * invoice and the preview can never be one colour apart from what the page shows. */
static void arm(FeVinyl *v) {
    const char *t = pending(v);
    const FeVinylDesign *d = fvt_selected(v);
    snprintf(v->req.token, sizeof v->req.token, "%s", t ? t : "");
    v->req.layer = v->shop.layer;
    v->req.remove = 0;
    for (int c = 0; c < CR_VINYL_COLORS; c++) {
        int i = v->colour_sel[c];
        v->req.colour[c] = (i >= 0 && i < v->shop.ncolor && (!d || c < d->colors))
                               ? v->shop.color[i].paint.key : 0;
    }
}

/* Moves the selection by one row or a whole page and keeps the window around it. Returns
 * nothing; the window only matters to the caller that draws the carousel. */
static void move_sel(FeVinyl *v, int d) {
    v->sel = clampi(v->sel + d, v->nrows);
    if (v->sel < v->first) v->first = v->sel;
    else if (v->sel >= v->first + FEV_ROWS) v->first = v->sel - (FEV_ROWS - 1);
    v->first = clampi(v->first, v->nrows);
}

static int palette_count(const FeVinyl *v) { return v->shop.ncolor < 60 ? v->shop.ncolor : 60; }
int fvt_pick(FeVinyl *v, int swatch) {
    const FeVinylDesign *d = fvt_selected(v);
    if (!d || v->page != FVT_PAGE_COLOR || v->channel >= d->colors || swatch < 0 || swatch >= palette_count(v)) return 0;
    if (v->colour_sel[v->channel] == swatch) return 1;
    v->colour_sel[v->channel] = swatch;
    v->confirm = 0; v->msg = FVT_MSG_NONE;
    return 2;
}
FvtEvent fvt_input(FeVinyl *v, int in) {
    if (!v) return FVT_EV_NONE;
    /* Every input re-derives the row window and the colour selection, so a category tab
     * change can never leave the previous category's rows behind. */
    design_rows(v);
    if (in == FES_IN_BACK) {
        if (v->confirm) {
            /* Back on the remove question means "change it", so it walks into the list. */
            if (v->page == FVT_PAGE_LAYER && v->shop.current[0]) {
                v->confirm = 0; v->msg = FVT_MSG_NONE;
                v->page = FVT_PAGE_DESIGN; v->sel = v->first = 0;
                /* "Change it" re-opens the list on the tab that holds what the layer wears, so
                 * the shopper lands on the vinyl they are looking at, not on an empty category.
                 * With nothing to match (or no category for it) the first tab is used. */
                v->cat_sel = 0;
                for (int i = 0; i < v->shop.ndesign; i++) {
                    if (strcmp(v->shop.design[i].token, v->shop.current)) continue;
                    for (int c = 0; c < v->ncat; c++)
                        if (v->cats[c] == v->shop.design[i].category) { v->cat_sel = c; break; }
                    break;
                }
                design_rows(v);
                v->cat_sel = v->nrows ? v->cat_sel : 0;
                design_rows(v); colour_defaults(v);
                return FVT_EV_PAGE;
            }
            v->confirm = 0; v->msg = FVT_MSG_NONE; return FVT_EV_PAGE;
        }
        if (v->page == FVT_PAGE_LAYER) return FVT_EV_LEAVE;
        v->page--;
        if (v->page == FVT_PAGE_LAYER) v->req.token[0] = 0;
        /* Leaving a page never leaves an armed invoice behind, so a later Accept can only
         * ever carry what the current page shows. */
        if (v->confirm) { memset(&v->req, 0, sizeof v->req); v->confirm = 0; }
        design_rows(v);
        colour_defaults(v);
        v->msg = FVT_MSG_NONE;
        return FVT_EV_PAGE;
    }
    /* The designs: Left and Right change the group, Up and Down the design, as on the parts page. */
    if (v->page == FVT_PAGE_DESIGN && (in == FES_IN_LEFT || in == FES_IN_RIGHT)) {
        if (in == FES_IN_LEFT ? v->cat_sel <= 0 : v->cat_sel >= v->ncat - 1) return FVT_EV_NONE;
        in = in == FES_IN_LEFT ? FVT_IN_PREV_TAB : FVT_IN_NEXT_TAB;
    } else if (v->page == FVT_PAGE_DESIGN && (in == 5 || in == 6)) in = in == 5 ? FES_IN_LEFT : FES_IN_RIGHT;
    /* The palette: a swatch, or a row of twenty. The shoulders and the small arrows pick which colour changes. */
    else if (v->page == FVT_PAGE_COLOR && in != FES_IN_ACCEPT && in != FVT_IN_PREV_TAB && in != FVT_IN_NEXT_TAB) {
        const FeVinylDesign *d = fvt_selected(v);
        int step = in == FES_IN_LEFT ? -1 : in == FES_IN_RIGHT ? 1 : in == 5 ? -20 : in == 6 ? 20 : 0;
        if (!step || !d || v->channel >= d->colors || v->colour_sel[v->channel] < 0) return FVT_EV_NONE;
        v->confirm = 0; v->msg = FVT_MSG_NONE;
        v->colour_sel[v->channel] = clampi(v->colour_sel[v->channel] + step, palette_count(v));
        return FVT_EV_NONE;
    }
    else if (in == 5 || in == 6) in = in == 5 ? FVT_IN_PREV_TAB : FVT_IN_NEXT_TAB;
    if ((in == FVT_IN_PREV_TAB || in == FVT_IN_NEXT_TAB) && v->page == FVT_PAGE_COLOR) {
        const FeVinylDesign *d = fvt_selected(v);
        if (!d || d->colors < 2) return FVT_EV_NONE;
        v->channel = (v->channel + (in == FVT_IN_PREV_TAB ? d->colors - 1 : 1)) % d->colors;
        v->confirm = 0; v->msg = FVT_MSG_NONE;
        return FVT_EV_NONE;
    }
    if (in == FVT_IN_PREV_TAB || in == FVT_IN_NEXT_TAB) {
        /* The category carousel retail keeps on screen at every level of the flow, so it
         * works from the layer row and from an open design list alike. Tabs the car cannot
         * fill are skipped, and a lap with nowhere to go leaves the choice alone. */
        if (!v->ncat) return FVT_EV_NONE;
        int d = in == FVT_IN_PREV_TAB ? -1 : 1;
        int start = v->cat_sel;
        for (int s = 0; s < v->ncat; s++) {
            v->cat_sel = (v->cat_sel + d + v->ncat) % v->ncat;
            design_rows(v);
            if (v->nrows) break;
        }
        if (!v->nrows) v->cat_sel = start;            /* nothing to move to */
        design_rows(v);
        v->sel = v->first = 0;
        colour_defaults(v);
        v->confirm = 0; v->msg = FVT_MSG_NONE;
        return FVT_EV_NONE;
    }
    if (in == FES_IN_LEFT || in == FES_IN_RIGHT) {
        int d = in == FES_IN_LEFT ? -1 : 1;
        v->confirm = 0; v->msg = FVT_MSG_NONE;
        if (v->page == FVT_PAGE_LAYER) {
            set_layer(v, (v->shop.layer + d + CR_VINYL_LAYERS) % CR_VINYL_LAYERS);
            colour_defaults(v);
        } else move_sel(v, d);
        return FVT_EV_NONE;
    }
    if (in != FES_IN_ACCEPT) return FVT_EV_NONE;
    if (v->page == FVT_PAGE_LAYER) {
        if (!v->ncat) { v->msg = FVT_MSG_LOCKED; return FVT_EV_NONE; }
        if (v->shop.current[0]) {
            /* The layer already wears a design, so Accept asks the retail question ("change
             * or remove"); a second Accept takes the vinyl off, which costs nothing. */
            if (!v->confirm) { v->confirm = 1; v->msg = FVT_MSG_CONFIRM; return FVT_EV_PAGE; }
            v->confirm = 0; v->msg = FVT_MSG_NONE;
            /* A removal carries no design and no colours: the layer is simply emptied, and a
             * stale invoice from an earlier browse must never ride along with it. */
            memset(&v->req, 0, sizeof v->req);
            v->req.layer = v->shop.layer; v->req.remove = 1;
            return FVT_EV_REMOVE;
        }
        v->page = FVT_PAGE_DESIGN; v->sel = v->first = 0;
        design_rows(v);
        colour_defaults(v);
        return FVT_EV_PAGE;
    }
    if (v->page == FVT_PAGE_DESIGN) {
        const FeVinylDesign *d = fvt_selected(v);
        if (!d) return FVT_EV_NONE;
        if (!d->open) { v->msg = FVT_MSG_LOCKED; v->confirm = 0; return FVT_EV_NONE; }
        if (d->refusal) { v->msg = FVT_MSG_REFUSED; v->confirm = 0; return FVT_EV_NONE; }
        if (!d->owned && d->price > v->shop.bank) { v->msg = FVT_MSG_NO_FUNDS; v->confirm = 0; return FVT_EV_NONE; }
        v->page = FVT_PAGE_COLOR; v->confirm = 0; v->channel = 0;
        colour_defaults(v);
        if (!d->colors) { arm(v); v->confirm = 1; v->msg = FVT_MSG_CONFIRM; }   /* nothing to pick: straight to the question */
        return FVT_EV_PAGE;
    }
    /* Colour page: the first Accept puts the design on the invoice, the second pays for it. */
    const FeVinylDesign *d = fvt_selected(v);
    if (!d) return FVT_EV_NONE;
    for (int c = 0; c < CR_VINYL_COLORS; c++) {
        int i = v->colour_sel[c];
        if (i >= 0 && i < v->shop.ncolor && c < d->colors && !v->shop.color[i].open) {
            v->msg = FVT_MSG_LOCKED; v->confirm = 0; return FVT_EV_NONE;
        }
    }
    for (int c = 0; c < CR_VINYL_COLORS; c++) {
        /* A channel the design does not have (or a colour the catalogue cannot name) can
         * never go on the invoice, so drop it here rather than downstream. */
        int i = v->colour_sel[c];
        if (c >= d->colors || i < 0 || i >= v->shop.ncolor) v->colour_sel[c] = -1;
    }
    arm(v);
    if (!v->confirm) { v->confirm = 1; v->msg = FVT_MSG_CONFIRM; return FVT_EV_PAGE; }
    v->confirm = 0; v->msg = FVT_MSG_NONE;
    /* The retail colour page stays put and shows the vinyl it just applied; the shopper backs
     * out of it by hand. `req` keeps the purchase for the host, which then calls fvt_refresh
     * with the snapshot that has the new state in it. */
    return FVT_EV_BUY;
}

/* Settles the visit after a completed transaction: keeps `req` (the host may still be reading
 * it) but stops this screen previewing the design it just paid for, so nothing is left half
 * applied on the car behind the screens. fvt_refresh() re-derives the rows afterwards. */
void fvt_settle(FeVinyl *v) {
    if (!v || v->page == FVT_PAGE_LAYER) return;
    v->page = FVT_PAGE_LAYER;
    v->confirm = 0;
    v->sel = v->first = 0;
    design_rows(v);
}

/* Retail browses the designs on the parts page: its list of kinds is the vinyl groups (0x546030). */
const char *fvt_package(const FeVinyl *v)
{
    /* Their colours are picked on the paint page (0x53bd85-0x53be5d). */
    return !v || v->page == FVT_PAGE_LAYER ? "UI_ChooseVinylLayer.fng"
         : v->page == FVT_PAGE_DESIGN ? "UI_GenericParts_Browser.fng" : "UI_Paint.fng";
}

static int node(GvScreen *s, uint32_t hash) {
    for (int i = 0; i < s->scene.n; i++) if (s->scene.nodes[i].obj->name_hash == hash) return i;
    return -1;
}
static void text(GvScreen *s, uint32_t hash, const char *v) {
    int i = node(s, hash);
    if (i >= 0) { s->scene.nodes[i].text_override = v; s->scene.nodes[i].app_hidden = !v; }
}
static void hide(GvScreen *s, uint32_t hash, int v) {
    int i = node(s, hash);
    if (i >= 0) {
        s->scene.nodes[i].app_hidden = v;
        if (!v) { float a = s->scene.nodes[i].obj->color.a; ug_scene_app_write(&s->scene, i, UG_P_COLOR + 3, 1, &a); }
    }
}
static int icon_texture(const UgAssets *a, uint32_t key) {
    int tex = key ? ug_texlib_find(&a->tex, key) : -1;
    return tex >= 0 && ug_texlib_pixels((UgTexLib *)&a->tex, tex) ? tex : -1;
}
/* The middle tile: the picture of the layer (its key is its label's, 0x548450) or of the design's group. */
static void show_icon(GvScreen *s, uint32_t key) {
    for (int i = 0; i < CR_VINYL_LAYERS; i++) hide(s, layer_art(i), 1);
    int plate = node(s, 0xb04669e3u);
    if (plate < 0) return;
    int tex = icon_texture(s->assets, key);
    s->scene.nodes[plate].tex_override = tex + 1;
    s->scene.nodes[plate].app_hidden = tex < 0;
}

int fvt_bind(FeVinyl *v, GvScreen *s, const UgAssets *a) {
    if (!v || !s || !gv_screen_load(s, a, fvt_package(v))) return 0;
    for (unsigned k = 0; k < sizeof fe_binding_sets / sizeof fe_binding_sets[0]; k++)
        if (!strcmp(fe_binding_sets[k].package, fvt_package(v)))
            for (int i = 0; i < fe_binding_sets[k].count; i++)
                if (fe_identity_find(s->pk, &fe_binding_sets[k].identity[i]) < 0) {
                    snprintf(s->status, sizeof s->status, "vinyl shop identity mismatch"); return 0;
                }
    if (v->page == FVT_PAGE_DESIGN) {
        gc_init(&v->carousel, GC_RAIL_PAUSE);
        if (!gv_carousel_bind_parts(&v->view, s, &v->carousel)) return 0;
        for (int i = 0; i < s->scene.n; i++)
            if (s->scene.nodes[i].obj->guid == 0xe50fe) s->scene.nodes[i].app_hidden = 1;   /* the total */
        gv_side_list_show(s);
    }
    return 1;
}

static int design_sync(FeVinyl *v, GvScreen *s, float ms) {
    const FeVinylDesign *d = fvt_selected(v);
    int capacity = v->view.nslots, first = v->cat_sel > 4 ? v->cat_sel - 4 : 0;
    if (first + capacity > v->ncat) first = v->ncat > capacity ? v->ncat - capacity : 0;
    int visible = v->ncat - first < capacity ? v->ncat - first : capacity;
    for (int i = 0; i < visible; i++) {
        int cat = v->cats[first + i];
        v->entry[i] = (GvEntry){gv_texture(s->assets, cat_icon(cat)), gv_text(s->assets, cat_key(cat), "")};
    }
    for (int i = visible; i < capacity; i++) s->scene.nodes[v->view.slot[i]].app_hidden = 1;
    gc_set_entries(&v->carousel, visible, NULL);
    gc_snap_to(&v->carousel, v->cat_sel - first);
    gc_update(&v->carousel, ms / 1000);
    snprintf(v->caption, sizeof v->caption, "%s", v->msg == FVT_MSG_SAVE ? "Could not save vinyl purchase"
             : gv_text(s->assets, KEY_APPLY_VINYL, "Apply Vinyl"));
    gv_carousel_apply(&v->view, &v->carousel, v->entry, visible, v->caption, 0, 0);
    snprintf(v->label, sizeof v->label, "%s", d ? d->name_key ? gv_text(s->assets, d->name_key, d->name) : d->name : "");
    snprintf(v->total, sizeof v->total, "$%d", pending_price(v));
    text(s, 0xeb406fecu, NULL);
    text(s, 0xeb3a688au, NULL);
    text(s, 0xd28b9316u, d ? v->label : NULL);
    text(s, 0x0380b632u, d ? v->total : NULL);
    gv_side_list(s, v->sel, v->nrows);
    int lock = node(s, 0xa2f11b13u), locked = d && !d->open;
    if (lock >= 0 && s->scene.nodes[lock].app_hidden == locked) {
        s->scene.nodes[lock].app_hidden = !locked;
        ug_scene_start_script(&s->scene, lock, ug_hash_upper(locked ? "SHOW" : "HIDE"));
    }
    ug_scene_relayout(&s->scene);
    return 1;
}

/* One icon per colour of the design; the swatches below, as in the paint shop. */
static int colour_sync(FeVinyl *v, GvScreen *s) {
    char name[24];
    snprintf(name, sizeof name, "PAINT_ICON_%d", v->channel + 1);
    int plate = node(s, 0xb04669e3u);
    if (plate >= 0) {
        s->scene.nodes[plate].tex_override = ug_assets_texture_by_name(s->assets, name) + 1;
        s->scene.nodes[plate].app_hidden = s->scene.nodes[plate].tex_override <= 0;
    }
    const FeVinylDesign *d = fvt_selected(v);
    int at = d && v->channel < d->colors ? v->colour_sel[v->channel] : -1, count = palette_count(v);
    snprintf(v->mark, sizeof v->mark, "%d / %d", v->channel + 1, d ? d->colors : 0);
    text(s, 0xef653affu, d && d->colors > 1 ? v->mark : gv_text(s->assets, KEY_CHOOSE_COLORS, ""));
    text(s, 0x0013c45eu, v->total);
    hide(s, 0xa2f11b13u, 1);
    hide(s, 0x23a43844u, at < 0 || v->shop.color[at].open);
    FePaintSwatch swatch[60];
    for (int i = 0; i < count; i++) {
        memcpy(swatch[i].rgb, v->shop.color[i].paint.rgb, sizeof swatch[i].rgb);
        swatch[i].open = v->shop.color[i].open != 0;
    }
    return fpt_palette(s, swatch, count, at, v->status, sizeof v->status);
}

int fvt_sync(FeVinyl *v, GvScreen *s, float ms) {
    if (!v || !s || !s->loaded) return 0;
    if (strcmp(s->name, fvt_package(v))) return 1;   /* the page changed; the host binds it next */
    if (v->page == FVT_PAGE_DESIGN) return design_sync(v, s, ms);
    const FeVinylDesign *d = fvt_selected(v);
    uint32_t cap = v->page == FVT_PAGE_LAYER ? KEY_CHOOSE_LAYER
                 : v->page == FVT_PAGE_COLOR ? KEY_CHOOSE_COLORS : KEY_APPLY_VINYL;
    if (v->asked) ;
    else if (fvt_question(v)) cap = fvt_question(v);
    else if (v->msg == FVT_MSG_REFUSED) cap = fvt_notice(v);
    else if (v->msg == FVT_MSG_NO_FUNDS) cap = KEY_NO_FUNDS;
    else if (v->msg == FVT_MSG_LOCKED) cap = KEY_LOCKED;
    else if (v->msg == FVT_MSG_OWNED) cap = KEY_ALREADY;
    snprintf(v->caption, sizeof v->caption, "%s",
             v->msg == FVT_MSG_SAVE ? "Could not save vinyl purchase" : gv_text(s->assets, cap, ""));
    snprintf(v->cash, sizeof v->cash, "%s $%lld", gv_text(s->assets, KEY_BANK, "Bank:"), v->shop.bank);
    snprintf(v->total, sizeof v->total, "$%d", pending_price(v));
    /* The option title names the layer, the category, or the design being coloured. */
    uint32_t lk = v->page == FVT_PAGE_LAYER ? layer_key(v->shop.layer) : v->ncat ? cat_key(v->cats[v->cat_sel]) : 0;
    const char *group = gv_text(s->assets, lk, "");
    if (d) snprintf(v->label, sizeof v->label, "%.40s: %.50s", group, d->name_key ? gv_text(s->assets, d->name_key, d->name) : d->name);
    else snprintf(v->label, sizeof v->label, "%s", group);
    int several = d && v->page == FVT_PAGE_COLOR && d->colors > 1;
    if (several) {
        size_t n = strlen(v->label);
        snprintf(v->label + n, sizeof v->label - n, " (%d/%d)", v->channel + 1, d->colors);
    }
    snprintf(v->mark, sizeof v->mark, "%s",
             d && d->owned ? gv_text(s->assets, KEY_INSTALLED, "Installed") : "");
    text(s, 0x42adb44cu, v->caption);
    text(s, 0xeb406fecu, NULL);
    text(s, 0xeb3a688au, v->cash);
    text(s, 0x1c663aa6u, gv_text(s->assets, KEY_TOTAL, "Total Cost:"));
    text(s, 0x2f5e7da3u, v->total);
    text(s, 0x5e7b09c9u, v->label[0] ? v->label : NULL);
    text(s, 0xd999b6e7u, v->page == FVT_PAGE_LAYER ? gv_text(s->assets, KEY_REORDER, "Reorder Layers") : NULL);
    text(s, 0x00480e37u, NULL);   /* the trigger hint texts are authored, not ours to fill */
    text(s, 0x76bd10f1u, NULL);
    if (v->page == FVT_PAGE_COLOR) {
        hide(s, 0xaba93d3fu, !several || v->msg == FVT_MSG_CONFIRM);
        hide(s, 0xcf6f0439u, !several || v->msg == FVT_MSG_CONFIRM);
        return colour_sync(v, s);
    }
    show_icon(s, v->page == FVT_PAGE_LAYER ? layer_key(v->shop.layer) : v->ncat ? cat_icon(v->cats[v->cat_sel]) : 0);
    int locked = v->page == FVT_PAGE_LAYER ? !v->ncat : d ? !d->open : 0;
    hide(s, 0xa2f11b13u, !locked);
    hide(s, 0x687fda31u, 0);
    hide(s, 0xdf422345u, 0);
    /* The arrows beside the title: not where they do nothing, nor over the question. */
    int arrows = v->msg != FVT_MSG_CONFIRM && several;
    hide(s, 0xaba93d3fu, !arrows);
    hide(s, 0xcf6f0439u, !arrows);
    ug_scene_relayout(&s->scene);
    return 1;
}

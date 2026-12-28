#include "decal_shop.h"
#include "settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static CareerData cd;
static CareerState state, loaded;
static int fails;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x); fails++; } } while (0)

static int texture_present(const unsigned char *data, long len, uint32_t key)
{
    N2Tex texture = {0};
    int ok = key && n2_load_car_tex_by_key(data, len, key, &texture);
    free(texture.rgb); free(texture.alpha); free(texture.dxt);
    return ok;
}

int main(int argc, char **argv)
{
    if (argc != 2 || !cd_load(&cd, argv[1])) return 2;
    cr_new(&state, &cd, "350Z");
    state.bank = 100000;
    int shop = -1;
    for (int i = 0; i < cd.nshop; i++)
        if (cd.shop[i].type == CD_SHOP_PAINT) { shop = i; break; }
    CHECK(shop >= 0);
    if (shop < 0) return 1;
    cd.shop[shop].open_stage = 0; cd.shop[shop].known = 0; cd.shop[shop].hidden = 0;
    CHECK(cr_shop_open(&state, &cd, shop));

    DecalCatalog catalog;
    CHECK(decal_catalog_load(argv[1], "350Z", &cd, &catalog));
    const DecalLayout *medium = NULL, *small = NULL, *wide = NULL;
    for (int i = 0; i < catalog.count; i++) {
        const DecalLayout *p = &catalog.entries[i];
        if (p->zone != 5) continue;
        if (!p->widebody && p->slot_mask == 1) medium = p;
        if (!p->widebody && p->slot_mask == 3) small = p;
        if (p->widebody == 2) wide = p;
    }
    CHECK(medium && small && wide);
    if (!medium || !small || !wide) return 1;
    for (unsigned zone = 0; zone < CR_DECAL_ZONES; zone++) {
        const DecalLayout *legacy = decal_layout_selected(&catalog, "350Z", zone, 0, 0);
        CHECK(legacy && legacy->model == cr_visual_decal_model("350Z", zone, 0));
    }
    char texpath[1024]; long texlen = 0;
    snprintf(texpath, sizeof texpath, "%s/CARS/TEXTURES.BIN", argv[1]);
    unsigned char *textures = n2_read_file(texpath, &texlen);
    CHECK(textures != NULL);
    if (!textures) return 1;
    int total = 0, missing = 0, missing_header = 0;
    static const int groups[CR_DECAL_ZONES] = {CR_VIS_HOOD_DECALS, CR_VIS_WINDSHIELD,
        CR_VIS_REAR_WINDOW, CR_VIS_LEFT_DOOR, CR_VIS_RIGHT_DOOR, CR_VIS_LEFT_QUARTER, CR_VIS_RIGHT_QUARTER};
    CrVisualOffer scan[CR_VIS_MAX_OFFERS];
    for (unsigned zone = 0; zone < CR_DECAL_ZONES; zone++) {
        unsigned slot = CR_DECAL_FIRST + 8 * zone;
        int nscan = cr_visual_offers(&state, &cd, groups[zone], slot, scan);
        for (int i = 1; i < nscan; i++) {
            N2SlotHdr header;
            uint32_t key = cr_visual_decal_texture(scan[i].part, slot);
            total++;
            if (!texture_present(textures, texlen, key)) missing++;
            if (!key || !n2_car_slot_header(textures, texlen, key, &header)) missing_header++;
        }
    }
    fprintf(stderr, "decal texture offers: %d checked, %d missing, %d missing indexed header\n", total, missing, missing_header);
    int64_t bank = state.bank;
    CHECK(decal_shop_buy(&state, &cd, argv[1], shop, CR_VIS_LEFT_QUARTER,
                         CR_DECAL_LAYOUT_FIRST + 5, medium->key) == CR_PERF_OK);
    CHECK(state.bank == bank && state.decal_layout[0][5] == medium->key);
    CHECK(decal_layout_selected(&catalog, "350Z", 5, 2, medium->key) == wide);
    CHECK(decal_layout_selected(&catalog, "350Z", 5, 0, medium->key) == medium);
    CHECK(decal_shop_buy(&state, &cd, argv[1], shop, CR_VIS_LEFT_QUARTER,
                         CR_DECAL_FIRST + 5 * 8 + 1, 123) == CR_PERF_E_ARG);
    CHECK(decal_shop_buy(&state, &cd, argv[1], shop, CR_VIS_LEFT_QUARTER,
                         CR_DECAL_LAYOUT_FIRST + 5, small->key) == CR_PERF_OK);

    CrVisualOffer offers[CR_VIS_MAX_OFFERS];
    unsigned placement = 5 * 8;
    int n = cr_visual_offers(&state, &cd, CR_VIS_LEFT_QUARTER, CR_DECAL_FIRST + placement, offers);
    CHECK(n > 1);
    if (n <= 1) return 1;
    const CdVisualPart *part = NULL;
    for (int i = 1; i < n; i++) {
        uint32_t texture = cr_visual_decal_texture(offers[i].part, CR_DECAL_FIRST + placement);
        if (texture_present(textures, texlen, texture)) { part = offers[i].part; break; }
    }
    int unlock = cd_find_ulk(&cd, 76);
    CHECK(part && part->level && part->level <= 3 && unlock >= 0);
    if (!part || !part->level || part->level > 3 || unlock < 0) return 1;
    uint32_t old_layouts[CR_DECAL_ZONES] = {0}, old_parts[CR_DECAL_SLOTS] = {0};
    uint32_t old_colours[CR_DECAL_SLOTS] = {0}; DecalSelection old_selection;
    old_parts[placement] = part->key;
    decal_selection(&cd, &catalog, "350Z", 0, old_layouts, old_parts, old_colours, &old_selection);
    CHECK(old_selection.model[5] == cr_visual_decal_model("350Z", 5, 0));
    CHECK(old_selection.texture[placement] == cr_visual_decal_texture(part, CR_DECAL_FIRST + placement));
    CHECK(old_selection.colour[placement] == 0);
    CdUnlockLvl *rule = &cd.ulk[unlock].l[part->level - 1];
    uint8_t previous_type = rule->type;
    rule->type = 255;
    CHECK(decal_shop_buy(&state, &cd, argv[1], shop, CR_VIS_LEFT_QUARTER,
                         CR_DECAL_FIRST + placement, part->key) == CR_PERF_E_LOCKED);
    rule->type = CD_ULK_START;
    n = cr_visual_offers(&state, &cd, CR_VIS_LEFT_QUARTER, CR_DECAL_FIRST + placement, offers);
    int price = -1;
    for (int i = 0; i < n; i++) if (offers[i].part && offers[i].part->key == part->key) price = offers[i].price;
    CHECK(price > 0);
    state.bank = price - 1;
    CHECK(decal_shop_buy(&state, &cd, argv[1], shop, CR_VIS_LEFT_QUARTER,
                         CR_DECAL_FIRST + placement, part->key) == CR_PERF_E_FUNDS);
    state.bank = bank;
    CHECK(decal_shop_buy(&state, &cd, argv[1], shop, CR_VIS_LEFT_QUARTER,
                         CR_DECAL_FIRST + placement, part->key) == CR_PERF_OK);
    CHECK(state.bank == bank - price && state.extra_visual[0][CR_DECAL_FIRST + placement] == part->key);
    rule->type = previous_type;
    free(textures);

    int paint = -1;
    for (int i = 0; i < cd.npaint; i++)
        if (cd.paint[i].group == CD_PAINT_VINYL && cd.paint[i].level >= 1 && cd.paint[i].level <= 3) { paint = i; break; }
    CHECK(paint >= 0);
    if (paint < 0) return 1;
    int paint_unlock = cd_find_ulk(&cd, (uint32_t)cr_paint_unlock_id(CD_PAINT_VINYL));
    CHECK(paint_unlock >= 0);
    if (paint_unlock < 0) return 1;
    rule = &cd.ulk[paint_unlock].l[cd.paint[paint].level - 1];
    previous_type = rule->type; rule->type = 255;
    CHECK(decal_shop_buy(&state, &cd, argv[1], shop, CR_VIS_LEFT_QUARTER,
                         CR_DECAL_COLOUR_FIRST + placement, cd.paint[paint].key) == CR_PERF_E_LOCKED);
    rule->type = CD_ULK_START;
    CHECK(decal_shop_buy(&state, &cd, argv[1], shop, CR_VIS_LEFT_QUARTER,
                         CR_DECAL_COLOUR_FIRST + placement, cd.paint[paint].key) == CR_PERF_OK);
    CHECK(state.bank == bank - price);
    uint8_t bytes[16384]; size_t size = cr_serialize(&state, bytes, sizeof bytes);
    CHECK(size && cr_parse(&loaded, bytes, size) == ST_OK);
    CHECK(loaded.decal_layout[0][5] == small->key && loaded.decal_colour[0][placement] == cd.paint[paint].key);
    CHECK(decal_shop_buy(&state, &cd, argv[1], shop, CR_VIS_LEFT_QUARTER,
                         CR_DECAL_FIRST + placement, 0) == CR_PERF_OK);
    CHECK(!state.extra_visual[0][CR_DECAL_FIRST + placement] && !state.decal_colour[0][placement]);
    rule->type = previous_type;
    fprintf(stderr, "decal_shop_test: %d failures\n", fails);
    return fails ? 1 : 0;
}

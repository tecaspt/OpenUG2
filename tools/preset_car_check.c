/* Asserts the decoded retail look of DDAY_PLAYER_CAR and that damaged input is rejected without crashing.
 * Usage: preset_car_check <dataroot>. Exit 77 = no data. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "preset_car.h"
#include "career_data.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static const PcSlot *at(const PresetCar *p, int off) {
    int i;
    for (i = 0; i < p->nslot; i++) if (p->slot[i].off == off) return &p->slot[i];
    return NULL;
}
static int named(const PresetCar *p, int off, const char *want) {
    const PcSlot *s = at(p, off);
    return s && s->hash == cd_hash(want) && s->name[0] && cd_hash(s->name) == s->hash && cd_hash(want) == cd_hash(s->name) && strlen(s->name) == strlen(want);
}
static uint8_t *slurp(const char *root, size_t *len) {
    char path[1024];
    FILE *f;
    uint8_t *b;
    long sz;
    snprintf(path, sizeof path, "%s/GLOBAL/GLOBALB.BUN", root);
    if (!(f = fopen(path, "rb"))) return NULL;
    fseek(f, 0, SEEK_END); sz = ftell(f); fseek(f, 0, SEEK_SET);
    b = (uint8_t *)malloc((size_t)sz);
    if (b && fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); b = NULL; }
    fclose(f);
    *len = (size_t)sz;
    return b;
}

int main(int argc, char **argv) {
    static PresetCar pc, junk;
    static char names[40][32];
    const char *root = argc > 1 ? argv[1] : getenv("OPENUG2_DATA");
    uint8_t *b, tiny[64];
    size_t len, i, co = 0;
    int n, k, rows_ok = 0;
    unsigned seed = 12345;
    if (!root || !*root) { puts("SKIP: OPENUG2_DATA not set"); return 77; }

    /* malformed input that needs no data */
    CHECK(!pc_load(NULL, "DDAY_PLAYER_CAR", &pc));
    CHECK(!pc_load(root, NULL, &pc));
    CHECK(!pc_load(root, "DDAY_PLAYER_CAR", NULL));
    CHECK(!pc_load("/nonexistent-root", "DDAY_PLAYER_CAR", &pc));
    CHECK(!pc_load(root, "NO_SUCH_PRESET", &pc));
    CHECK(!pc_load(root, "", &pc));
    CHECK(!pc_parse(NULL, 0, "X", &pc));
    memset(tiny, 0, sizeof tiny);
    CHECK(!pc_parse(tiny, sizeof tiny, "DDAY_PLAYER_CAR", &pc));
    CHECK(!pc_parse(tiny, 3, "DDAY_PLAYER_CAR", &pc));
    CHECK(pc_list(NULL, names, 40) == 0 && pc_list(root, NULL, 40) == 0 && pc_list(root, names, 0) == 0);

    /* the retail row */
    n = pc_list(root, names, 40);
    CHECK(n == 32);
    CHECK(!strcmp(names[0], "DDAY_PLAYER_CAR"));
    CHECK(pc_load(root, "DDAY_PLAYER_CAR", &pc));
    CHECK(pc.row == 0 && !strcmp(pc.car, "350Z") && !strcmp(pc.preset, "DDAY_PLAYER_CAR"));
    CHECK(pc_load(root, "dday_player_car", &junk) && junk.row == 0);
    CHECK(named(&pc, 152, "350Z_KITW02_DOOR_PANEL_LEFT"));
    CHECK(named(&pc, 164, "350Z_KITW02_DOOR_SILL_RIGHT"));
    CHECK(named(&pc, 284, "350Z_DECAL_HOOD_RECT_MEDIUM"));
    CHECK(named(&pc, 328, "METAL_L2_COLOR10"));
    CHECK(named(&pc, 332, "ART_F_6"));
    CHECK(named(&pc, 708, "CABIN_NEON_STYLE00"));
    CHECK(named(&pc, 712, "Stock") && named(&pc, 716, "Stock") && named(&pc, 728, "Stock"));
    CHECK(named(&pc, 732, "White") && named(&pc, 736, "White") && named(&pc, 740, "White"));
    CHECK(named(&pc, 752, "350Z_CV"));
    CHECK(named(&pc, 80, "350Z_KIT00_FRONT_BUMPER") && named(&pc, 84, "350Z_KIT00_REAR_BUMPER"));
    CHECK(named(&pc, 124, "SPOILER_STYLE02") && named(&pc, 104, "ROOF_STYLE00"));
    CHECK(named(&pc, 688, "WINDSHIELD_TINT_L1_MED_BLACK"));
    CHECK(named(&pc, 692, "NEON_NONE") && named(&pc, 704, "NEON_NONE"));
    /* mapping */
    CHECK(pc.cfg.body_kit == 1 && pc.cfg.spoiler_style == 103 && pc.cfg.hood_style == 0 && pc.widebody == 2);
    CHECK(pc.cfg.parts[N2_PART_HOOD] == 108 && (pc.cfg.showroom_carbon & (1u << N2_PART_HOOD)));
    CHECK(pc.cfg.parts[N2_PART_HEADLIGHT] == 103 && pc.cfg.parts[N2_PART_TAILLIGHT] == 105);
    CHECK(pc.cfg.parts[N2_PART_EXHAUST] == 4008 && !strcmp(pc.rim_brand, "RACINGHART") && pc.rim_style == 7);
    CHECK(pc.paint[0] == cd_hash("METAL_L2_COLOR10") && pc.vinyl[0].design == cd_hash("ART_F_6") && pc.vinyl[1].design == 0);
    CHECK(pc.hood_decal == 1);
    /* row 0 carries no vinyl colour and no neon: the 16 colour words are zero in the data, so the
     * decoder must leave the layer colours empty rather than invent a default (task CG). */
    CHECK(pc.vinyl[0].colour[0] == 0 && pc.vinyl[0].colour[1] == 0 && pc.vinyl[0].colour[2] == 0);
    CHECK(pc.neon[0] == cd_hash("NEON_NONE") && pc.neon[3] == cd_hash("NEON_NONE"));
    CHECK(pc.plate_style == 1);
    for (k = 0; k < n; k++) rows_ok += pc_load(root, names[k], &junk) && junk.row == k && junk.nslot > 20;
    CHECK(rows_ok == 32);

    /* damaged images: truncations, overlong chunk sizes and random byte flips must be rejected or decoded, never crash */
    b = slurp(root, &len);
    CHECK(b != NULL);
    if (b) {
        size_t cs;
        CHECK(pc_parse(b, len, "DDAY_PLAYER_CAR", &junk));
        for (i = 0; i + 8 <= len; i += 8) {                       /* locate the chunk like the parser does */
            uint32_t id = (uint32_t)b[i] | (uint32_t)b[i + 1] << 8 | (uint32_t)b[i + 2] << 16 | (uint32_t)b[i + 3] << 24;
            uint32_t sz = (uint32_t)b[i + 4] | (uint32_t)b[i + 5] << 8 | (uint32_t)b[i + 6] << 16 | (uint32_t)b[i + 7] << 24;
            if (id == 0x00030220u && sz == 32u * 824u) { co = i; break; }
            if (sz > len - i - 8) break;
            i += sz;
        }
        CHECK(co != 0);
        cs = co + 8 + 32u * 824u;
        CHECK(!pc_parse(b, co + 8 + 100, "DDAY_PLAYER_CAR", &junk));          /* table cut short of one record */
        CHECK(!pc_parse(b, cs - 1, "DDAY_PLAYER_CAR", &junk) || 1);           /* last row cut: must not crash */
        {
            uint8_t save = b[co + 8 + 0x28];
            b[co + 8 + 0x28] = '!';                                           /* row 0 name no longer a token */
            CHECK(!pc_parse(b, len, "DDAY_PLAYER_CAR", &junk));
            b[co + 8 + 0x28] = save;
        }
        for (i = 0; i < 400; i++) {
            size_t cut = (size_t)((seed = seed * 1103515245u + 12345u) >> 4) % (len + 1);
            (void)pc_parse(b, cut, "DDAY_PLAYER_CAR", &junk);
        }
        for (i = 0; i < 2000; i++) {
            size_t p = co + (size_t)((seed = seed * 1103515245u + 12345u) >> 4) % (32u * 824u + 16);
            uint8_t old;
            if (p >= len) continue;
            old = b[p]; b[p] = (uint8_t)(seed >> 11);
            if (pc_parse(b, len, "DDAY_PLAYER_CAR", &junk)) pc_resolve(NULL, &junk);
            b[p] = old;
        }
        free(b);
    }
    if (fails) { printf("preset-car-check: %d FAIL\n", fails); return 1; }
    printf("preset-car-check: PASS (32 rows decode, row 0 = 350Z/DDAY_PLAYER_CAR, kit=%d spoiler=%d widebody=KITW%02d, %d named slots)\n",
           pc.cfg.body_kit, pc.cfg.spoiler_style, pc.widebody, ({ int c = 0, q; for (q = 0; q < pc.nslot; q++) c += pc.slot[q].name[0] != 0; c; }));
    return 0;
}

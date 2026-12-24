/* Unit test of src/scenery_cull.h: every reason a view may skip a placement,
 * batches of several placements, zones, cells and when the bits are recomputed. */
#include "scenery_cull.h"

#undef NDEBUG
#include <assert.h>

static const float square[8] = { 0, 0, 100, 0, 100, 100, 0, 100 };
static const float next_square[8] = { 100, 0, 200, 0, 200, 100, 100, 100 };
static const unsigned char lists[8] = { 10, 0, 11, 0, 0xff, 0xff, 0xff, 0x7f };   /* 10, 11, -1, 32767 */

static void test_views(void) {
    static const struct { unsigned flags; int second, third; unsigned want; } t[] = {
        { 0x000, 1, 1, SCV_MAIN },                                       /* most pieces */
        { 0x040, 1, 1, SCV_MAIN | SCV_REFLECTION | SCV_CUBE },
        { 0x060, 1, 1, SCV_ALL },
        { 0x020, 1, 1, SCV_MAIN },                                       /* 0x20 alone is not enough */
        { 0x042, 1, 1, SCV_REFLECTION | SCV_CUBE },
        { 0x060, 1, 0, SCV_MAIN },                                       /* no third model */
        { 0x460, 1, 0, SCV_MAIN | SCV_MIRROR | SCV_CUBE },               /* road: second model, never reflected */
        { 0x460, 0, 1, SCV_MAIN },
        { 0x070, 1, 1, SCV_ALL },                                        /* group switch: decided by the loader */
    };
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++)
        assert(scenery_views(t[i].flags, t[i].second, t[i].third) == t[i].want);
}

static void hide_from(unsigned char row[SCENERY_ROW], float x, float y) {
    int bit = scenery_row_bit(scenery_cell(x, y));
    row[bit >> 3] |= (unsigned char)(1 << (bit & 7));
}

static void test_batches(void) {
    SceneryRecords r = {0};
    assert(scenery_add_zone(&r, 7, square, 4, lists, 4));
    assert(scenery_add_zone(&r, 8, next_square, 4, lists + 2, 1));   /* section 11 only */
    unsigned char row[SCENERY_ROW] = {0};
    hide_from(row, 40, 40);
    int listed = scenery_add_placement(&r, 10, SCV_ALL, NULL);
    int unlisted = scenery_add_placement(&r, 12, SCV_ALL, NULL);
    int always = scenery_add_placement(&r, 2600, SCV_ALL, NULL);
    int hidden = scenery_add_placement(&r, 11, SCV_ALL, row);
    int main_only = scenery_add_placement(&r, 10, SCV_MAIN, NULL);
    /* mesh -> list, batch */
    int l_listed = scenery_add_node(&r, listed, 0), l_unlisted = scenery_add_node(&r, unlisted, 0);
    int l_always = scenery_add_node(&r, always, 0), l_hidden = scenery_add_node(&r, hidden, 0);
    int l_main = scenery_add_node(&r, main_only, 0);
    int l_joined = scenery_join(&r, scenery_add_node(&r, unlisted, 0), scenery_add_node(&r, listed, 0));
    assert(l_joined && !scenery_join(&r, 0, l_listed) && !scenery_join(&r, l_listed, 0));
    const int list[]  = { l_listed, l_unlisted, l_always, l_hidden, l_main, l_joined, l_unlisted, l_listed, l_unlisted, 0, l_hidden };
    const int batch[] = { 0,        1,          2,        3,        4,      5,        6,          6,        7,          7, -1 };
    const int nidx[]  = { 3, 6, 3, 3, 3, 3, 6, 9, 3, 12, 3 };
    SceneryBatches s;
    assert(scenery_batches_build(&s, &r, list, batch, nidx, 11, 8));
    assert(s.nrange == 10 && s.untracked == 1);
    assert(s.start[5] == 5 && s.start[6] == 6 && s.start[7] == 8);   /* batches 6 and 7 hold two pieces each */
    assert(s.first[6] - s.first[5] == 2);                            /* one mesh, two placements */
    assert(s.range[6].first == 0 && s.range[6].count == 6 && s.range[7].first == 6 && s.range[7].count == 9);
    assert(s.range[8].first == 0 && s.range[8].count == 3 && s.range[9].first == 3 && s.range[9].count == 12);

    assert(!scenery_batches_update(&s, &r, SCE_MAIN, 40, 40, 0));   /* off: nothing hidden, nothing to do */
    for (int b = 0; b < 8; b++) assert(!s.hidden[b]);
    assert(scenery_batches_update(&s, &r, SCE_MAIN, 40, 40, 1));
    const unsigned both = SCV_MAIN | SCV_REFLECTION;
    const unsigned want[8] = { 0, both, 0, both, SCV_REFLECTION, 0, 0, 0 };
    for (int b = 0; b < 8; b++) assert(s.hidden[b] == want[b] && s.partial[b] == (b >= 6 ? both : 0));
    assert(s.range[6].hidden == both && !s.range[7].hidden);         /* only the unlisted piece goes */
    assert(s.range[8].hidden == both && !s.range[9].hidden);
    assert(!scenery_batches_update(&s, &r, SCE_MAIN, 45, 50, 1));   /* same cell */
    assert(scenery_batches_update(&s, &r, SCE_MAIN, 70, 40, 1));    /* next cell: the row no longer hides */
    assert(!s.hidden[3] && s.hidden[1] == both);
    assert(scenery_batches_update(&s, &r, SCE_MAIN, 101, 40, 1));   /* next zone lists 11, not 10 */
    assert(s.hidden[0] == both && !s.hidden[3] && !s.hidden[2]);

    /* Eyes are independent. */
    assert(scenery_batches_update(&s, &r, SCE_CUBE, 40, 40, 1));
    assert(s.hidden[0] == both && s.hidden[3] == SCV_CUBE && s.hidden[4] == (both | SCV_CUBE));
    assert(scenery_batches_update(&s, &r, SCE_MIRROR, 40, 40, 1));
    assert(s.hidden[1] == SCV_ALL && !s.hidden[7]);

    /* Outside every zone, and with a position that is no number, everything is drawn. */
    assert(scenery_batches_update(&s, &r, SCE_MAIN, 500, 40, 1));
    for (int b = 0; b < 8; b++) assert(!((s.hidden[b] | s.partial[b]) & both));
    assert(!scenery_batches_update(&s, &r, SCE_MAIN, NAN, 40, 1));
    assert(!scenery_batches_update(&s, &r, SCE_MAIN, 1e30f, 40, 1));

    /* A listed cell ignores the hidden bits, not the section list. */
    static const char script[] = "// comment\r\nBOOBOO:  L4RA B4   SET  Pos =-1085.43, 1407.98, 112.86   Dir=0\r\n"
        "BOOBOO:  L4RB B4   SET  Pos = 70.0, 40.0, 1\nBOOBOO:  L4RA B4   SET  Pos = 40.0, 40.0, 1\nBOOBOO:  L4RA B4   SET  Pos = broken\n";
    scenery_read_ignored(&r, script, (long)sizeof script - 1, "L4RA");
    assert(scenery_batches_update(&s, &r, SCE_MAIN, 40, 40, 1));
    assert(!(s.hidden[3] & both) && (s.hidden[1] & both) == both);
    int marked = 0;
    for (size_t i = 0; i < sizeof r.ignore_rows; i++) for (int b = 0; b < 8; b++) marked += r.ignore_rows[i] >> b & 1;
    assert(marked == 2);
    static const char clear[] = "BOOBOO:  L4RA B4   CLR  Pos = 40.0, 40.0, 1";
    scenery_read_ignored(&r, clear, (long)sizeof clear - 1, "L4RA");
    assert(!(r.ignore_rows[scenery_cell(40, 40) >> 3] >> (scenery_cell(40, 40) & 7) & 1));
    scenery_batches_free(&s);

    /* No placements, or no batches: nothing is ever hidden. */
    SceneryRecords none = {0};
    int zero = 0;
    assert(scenery_batches_build(&s, &none, &zero, &zero, &zero, 1, 1));
    assert(!scenery_batches_update(&s, &none, SCE_MAIN, 40, 40, 1));
    scenery_batches_free(&s);
    scenery_records_free(&r);
}

/* Slices of one piece make one range; the same piece again after another does not. */
static void test_ranges(void) {
    SceneryRecords r = {0};
    int a = scenery_add_placement(&r, 1, SCV_ALL, NULL), b = scenery_add_placement(&r, 2, SCV_ALL, NULL);
    int list[4] = { scenery_add_node(&r, a, 0), scenery_add_node(&r, a, 0), scenery_add_node(&r, b, 0), scenery_add_node(&r, a, 0) };
    const int batch[4] = { 0, 0, 0, 0 }, nidx[4] = { 3, 6, 9, 12 };
    SceneryBatches s;
    assert(scenery_batches_build(&s, &r, list, batch, nidx, 4, 1));
    assert(s.nrange == 3 && s.range[0].count == 9 && s.range[1].first == 9 && s.range[2].first == 18 && s.range[2].count == 12);
    scenery_batches_free(&s);
    scenery_records_free(&r);
}

static void test_zones(void) {
    SceneryRecords r = {0};
    assert(scenery_add_zone(&r, 1, square, 4, lists, 1) && scenery_add_zone(&r, 2, next_square, 4, lists, 1));
    assert(scenery_find_zone(&r, 50, 50, -1) == 0 && scenery_find_zone(&r, 150, 50, 0) == 1);
    assert(scenery_find_zone(&r, 100.05f, -0.05f, -1) >= 0);   /* within the slack of an edge */
    assert(scenery_find_zone(&r, 50, -0.5f, -1) == -1 && scenery_find_zone(&r, 250, 50, 1) == -1);
    /* Overlap: the current zone wins, otherwise the first. */
    assert(scenery_add_zone(&r, 3, square, 4, lists, 1));
    assert(scenery_find_zone(&r, 50, 50, 2) == 2 && scenery_find_zone(&r, 50, 50, -1) == 0);
    assert(scenery_cell(-10.5f, 40) == ((1 << 7) | 127) && scenery_cell(-0.5f, 0) == 0);
    assert(scenery_row_bit(scenery_cell(1024 + 33, 65)) == (2 << 5 | 1));   /* the table repeats every 1024 m */
    scenery_records_free(&r);
}

/* An animated piece: main view only, from any known zone and any cell. */
static void test_animated(void) {
    SceneryRecords r = {0};
    unsigned char row[SCENERY_ROW];
    memset(row, 0xff, sizeof row);
    int a = scenery_add_placement(&r, 999, SCENERY_ANIMATED_VIEWS, row), b = scenery_add_placement(&r, 999, SCV_ALL, NULL);
    int list[2] = { scenery_add_node(&r, a, 0), scenery_add_node(&r, b, 0) };
    const int batch[2] = { 0, 1 }, nidx[2] = { 3, 3 };
    SceneryBatches s;
    assert(scenery_add_zone(&r, 1, square, 4, lists, 1) && scenery_batches_build(&s, &r, list, batch, nidx, 2, 2));
    assert(scenery_batches_update(&s, &r, SCE_MAIN, 50, 50, 1));
    assert(s.hidden[0] == SCV_REFLECTION && s.hidden[1] == (SCV_MAIN | SCV_REFLECTION));
    scenery_batches_free(&s);
    scenery_records_free(&r);
}

/* Window sheets listed without their building: the body returns to the main view
 * when asked for, and only there; a building with a listed body is left alone. */
static void test_keep_bodies(void) {
    SceneryRecords r = {0};
    int sheet = scenery_add_placement(&r, 10, SCV_ALL, NULL), body = scenery_add_placement(&r, 999, SCV_ALL, NULL);
    int sheet2 = scenery_add_placement(&r, 10, SCV_ALL, NULL), near2 = scenery_add_placement(&r, 10, SCV_ALL, NULL);
    int far2 = scenery_add_placement(&r, 999, SCV_ALL, NULL), lone = scenery_add_placement(&r, 999, SCV_ALL, NULL);
    assert(scenery_add_part(&r, far2, "XB_B_1b", 5, 6, 7) && scenery_add_part(&r, sheet, "XB_AWindow_1a", 1, 2, 3));
    assert(scenery_add_part(&r, near2, "XB_B_1a", 5, 6, 7) && scenery_add_part(&r, body, "XB_A_1a", 1.01f, 2, 3));
    assert(scenery_add_part(&r, sheet2, "XB_BWindow_1a", 5, 6, 7) && scenery_add_part(&r, lone, "XB_C_1a", 8, 8, 8));
    assert(scenery_add_part(&r, lone, "TRN_Window", 1, 2, 3) && scenery_add_part(&r, lone, "XB_D", 0, 0, 0));
    scenery_pair_parts(&r);
    assert(r.npart == 5);
    int list[6], batch[6]; const int nidx[6] = { 3, 3, 3, 3, 3, 3 };
    for (int i = 0; i < 6; i++) { list[i] = scenery_add_node(&r, i, 0); batch[i] = i; }
    SceneryBatches s;
    assert(scenery_add_zone(&r, 1, square, 4, lists, 1) && scenery_batches_build(&s, &r, list, batch, nidx, 6, 6));
    assert(scenery_batches_update(&s, &r, SCE_MAIN, 50, 50, 1) && s.hidden[body] == (SCV_MAIN | SCV_REFLECTION));
    assert(scenery_batches_update(&s, &r, SCE_MAIN, 50, 50, 1 | SCV_KEEP_BODIES) && s.hidden[body] == SCV_REFLECTION);
    assert(!scenery_batches_update(&s, &r, SCE_MAIN, 50, 50, 1 | SCV_KEEP_BODIES));
    assert(!s.hidden[sheet] && !s.hidden[sheet2] && !s.hidden[near2]);
    assert(s.hidden[far2] == (SCV_MAIN | SCV_REFLECTION) && s.hidden[lone] == (SCV_MAIN | SCV_REFLECTION));
    scenery_batches_free(&s);
    scenery_records_free(&r);
}

int main(void) {
    test_views();
    test_animated();
    test_keep_bodies();
    test_zones();
    test_batches();
    test_ranges();
    puts("scenery_cull_test: PASS");
    return 0;
}

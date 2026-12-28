#include "nfsu2.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>

static N2Mesh tier(unsigned id, unsigned lod, int score) {
    N2Mesh m = {0};
    m.tierid = id; m.car_lod = (unsigned char)lod; m.namekey = 1;
    m.nidx = score; m.nverts = 2;
    m.verts = (float *)calloc(10, sizeof(float));
    assert(m.verts);
    m.verts[5] = m.verts[6] = m.verts[7] = 1;
    return m;
}
static void check(int low, unsigned a, unsigned b, unsigned c, unsigned expected) {
    N2Scene s = {0};
    s.count = 3; s.meshes = (N2Mesh *)calloc(3, sizeof(N2Mesh)); assert(s.meshes);
    s.meshes[0] = tier(1, a, 300);
    s.meshes[1] = tier(2, b, 200);
    s.meshes[2] = tier(3, c, 100);
    n2_car_dedupe_lod_policy(&s, low);
    assert(s.count == 1 && s.meshes[0].tierid == expected);
    free(s.meshes[0].verts); free(s.meshes);
}
int main(void) {
    /* Keep the tag in the pre-existing gap so world byte budgets stay fixed. */
    assert(offsetof(N2Mesh, car_lod) == offsetof(N2Mesh, car_material_flags_valid) + 1);
    assert(offsetof(N2Mesh, car_material) == offsetof(N2Mesh, car_material_flags) + 4);
    check(0, 1, 2, 3, 1);
    check(1, 1, 2, 3, 2);
    check(1, 1, 3, 4, 2);
    check(1, 0, 0, 0, 1);
    /* Slices from a chosen source object must survive together. */
    N2Scene split = {0};
    split.count = 4; split.meshes = (N2Mesh *)calloc(4, sizeof(N2Mesh)); assert(split.meshes);
    split.meshes[0] = tier(10, 1, 200);
    split.meshes[1] = tier(11, 2, 100);
    split.meshes[2] = tier(11, 2, 20);
    split.meshes[2].namekey = 42; /* a material slice has its own derived key */
    split.meshes[3] = tier(12, 3, 60);
    n2_car_dedupe_lod_policy(&split, 1);
    assert(split.count == 2 && split.meshes[0].tierid == 11 && split.meshes[1].tierid == 11);
    for (int i = 0; i < split.count; i++) free(split.meshes[i].verts);
    free(split.meshes);
    /* Different body extents, floor, tyre extents and wheel sources must not
       be allowed to change driving dimensions or wheel preparation. */
    N2Mesh hi = tier(20, 1, 200), lo = tier(21, 2, 100);
    N2Scene hs = {0}, ls = {0};
    hs.meshes = &hi; hs.count = 1; ls.meshes = &lo; ls.count = 1;
    assert(n2_car_lod_bounds_match(&hs, &ls));
    lo.verts[5] = 2;
    assert(!n2_car_lod_bounds_match(&hs, &ls));
    lo.verts[5] = 1;
    lo.verts[2] = -1;
    assert(!n2_car_lod_bounds_match(&hs, &ls));
    lo.verts[2] = 0;
    lo.cat = N2_CAR_TIRE;
    assert(!n2_car_lod_bounds_match(&hs, &ls));
    lo.cat = hi.cat;
    hi.cat = lo.cat = N2_CAR_TIRE;
    unsigned char fixture[64] = {0};
    hi.car_source = 10; lo.car_source = 20;
    assert(!n2_car_lod_sources_safe(fixture, sizeof fixture, &hs, &ls));
    hi.cat = lo.cat = 0;
    assert(n2_car_lod_sources_safe(fixture, sizeof fixture, &hs, &ls));
    hi.car_mount = lo.car_mount = N2_MOUNT_WHEEL;
    hi.car_source = 10; lo.car_source = 20;
    assert(!n2_car_lod_sources_safe(NULL, 0, &hs, &ls));
    lo.car_source = hi.car_source;
    assert(n2_car_lod_sources_safe(NULL, 0, &hs, &ls));
    free(hi.verts); free(lo.verts);
    puts("display car LOD: ok");
    return 0;
}

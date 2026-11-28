/* Prints every retail preset car's decoded look. Usage: preset_car_dump <dataroot> [preset [-v]] */
#include <stdio.h>
#include <string.h>
#include "preset_car.h"

static const char *nm(const PresetCar *p, const char *role) {
    int i;
    for (i = 0; i < p->nslot; i++) if (!strcmp(p->slot[i].role, role)) return p->slot[i].name[0] ? p->slot[i].name : "?";
    return "-";
}
int main(int argc, char **argv) {
    static char names[40][32];
    static PresetCar pc;
    int n, i, only = argc > 2, verbose = argc > 3;
    if (argc < 2) { fprintf(stderr, "usage: %s <dataroot> [preset [-v]]\n", argv[0]); return 2; }
    n = pc_list(argv[1], names, 40);
    if (n <= 0) { fprintf(stderr, "cannot read the preset table\n"); return 1; }
    for (i = 0; i < n; i++) {
        if (only && strcmp(names[i], argv[2])) continue;
        if (!pc_load(argv[1], names[i], &pc)) { fprintf(stderr, "decode failed: %s\n", names[i]); return 1; }
        printf("[%2d] %-12s %-26s kit=%d wide=%d hood=%d spoiler=%d scoop=%d head=%d tail=%d eng=%d\n",
               pc.row, pc.car, pc.preset, pc.cfg.body_kit, pc.widebody, pc.cfg.hood_style, pc.cfg.spoiler_style,
               pc.cfg.parts[N2_PART_SCOOP], pc.cfg.parts[N2_PART_HEADLIGHT], pc.cfg.parts[N2_PART_TAILLIGHT], pc.cfg.parts[N2_PART_ENGINE]);
        printf("     paint body=%s rims=%s caliper=%s muffler=%s vinyl1=%s tint=%s neon=%s,%s,%s,%s cabin=%s\n",
               nm(&pc, "paint_body"), nm(&pc, "paint_rim_a"), nm(&pc, "paint_caliper"), nm(&pc, "paint_muffler"),
               nm(&pc, "vinyl_design_1"), nm(&pc, "window_tint"), nm(&pc, "neon_0"), nm(&pc, "neon_1"), nm(&pc, "neon_2"), nm(&pc, "neon_3"),
               nm(&pc, "cabin_neon"));
        if (verbose) {
            int k;
            for (k = 0; k < pc.nslot; k++) printf("     +%-4d %08x %-18s %s\n", pc.slot[k].off, pc.slot[k].hash, pc.slot[k].role, pc.slot[k].name);
        }
    }
    return 0;
}

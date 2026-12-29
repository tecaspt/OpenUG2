/* vinyl_catalog_check DATAROOT: every car's VINYLS.BIN against the parts list that sells it.
 * Each group-0..27 design must have its picture and mask, a group, a price for levels 1-3, and fit the shop's list. */
#include "nfsu2.h"
#include "career.h"
#include "fe_vinyl.h"
#include <dirent.h>

static CareerData cd;
static CdVinylPart parts[1024];
static int fails;

static int has(const uint32_t *keys, int n, const char *name)
{
    uint32_t key = cd_hash(name);
    for (int i = 0; i < n; i++) if (keys[i] == key) return 1;
    return 0;
}

int main(int argc, char **argv)
{
    char path[1024];
    if (argc < 2 || !cd_load(&cd, argv[1])) { fprintf(stderr, "usage: vinyl_catalog_check DATAROOT\n"); return 2; }
    snprintf(path, sizeof path, "%s/GLOBAL/GLOBALB.BUN", argv[1]);
    long len = 0;
    unsigned char *data = n2_read_file(path, &len);
    int count = data ? cd_parse_vinyl_parts(parts, 1024, data, (size_t)len) : 0, cars = 0;
    free(data);
    static CareerState s;
    s.started = s.stage = s.nowned = 1;
    snprintf(path, sizeof path, "%s/CARS", argv[1]);
    DIR *dir = opendir(path);
    for (struct dirent *e; dir && (e = readdir(dir));) {
        static uint32_t keys[4096];
        snprintf(path, sizeof path, "%s/CARS/%s/VINYLS.BIN", argv[1], e->d_name);
        data = n2_read_file(path, &len);
        if (!data) continue;
        int n = n2_car_tex_keys(data, len, keys, 4096), sold = 0, rewards = 0, price[4] = {0}, bad = 0;
        free(data);
        if (!n) continue;                             /* parts folders and traffic */
        int playable = 0;
        for (int i = 0; i < count; i++) {
            char name[72], mask[80];
            snprintf(name, sizeof name, "%.20s_%s", e->d_name, parts[i].texture);
            snprintf(mask, sizeof mask, "%s_MASK", name);
            if (!has(keys, n, name)) continue;
            const CdVisualPart *part = cr_vinyl_part(&cd, name, e->d_name);
            if (!part) continue;                      /* the debug and sponsor-film group */
            if (part->level == 4 || part->variant == 22) { rewards++; continue; }
            sold++; playable = 1;
            for (int u = 0; u < cd.nulk; u++) for (int l = 0; l < 3; l++) cd.ulk[u].l[l].type = CD_ULK_START;
            int cost = cr_vinyl_price(&s, &cd, name, e->d_name);
            if (cost <= 0 || !part->name[0] || strlen(name) >= sizeof ((FeVinylDesign *)0)->token ||
                (parts[i].remap && (!part->colours || !has(keys, n, mask))) || (!parts[i].remap && part->colours)) {
                if (bad++ < 5) printf("  %s: price %d colours %d\n", name, cost, part->colours);
            }
            price[part->level] = cost;
        }
        if (!playable) continue;                      /* a rival-only car without art */
        printf("%-12s %d for sale, %d rewards, prices $%d $%d $%d\n", e->d_name, sold, rewards, price[1], price[2], price[3]);
        fails += bad || sold > FEV_MAX;
        cars++;
    }
    if (dir) closedir(dir);
    printf("vinyl_catalog_check: %d cars, %s\n", cars, fails || !cars ? "FAIL" : "PASS");
    return fails || !cars;
}

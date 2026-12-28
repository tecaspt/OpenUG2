#include "decal_layout.h"
#include "settings.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int failed;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); failed++; } } while (0)
static CareerData cd;

static void save_test(void)
{
    CareerState a = {0}, b = {0};
    uint8_t bytes[16384], old[16384];
    a.nowned = 1; strcpy(a.car, "350Z"); strcpy(a.owned[0], "350Z");
    memset(a.tuning, 100, sizeof a.tuning);
    size_t n = cr_serialize(&a, bytes, sizeof bytes);
    CHECK(n > 0);
    StContainerView v;
    CHECK(st_container_parse(bytes, n, &v) == ST_OK);
    uint8_t header[8]; memcpy(header, v.a, sizeof header); header[4] = 12;
    size_t oldn = st_container_build(old, sizeof old, header, sizeof header, v.b, v.size_b);
    CHECK(oldn > 0 && cr_parse(&b, old, oldn) == ST_OK);
    CHECK(b.decal_layout[0][3] == 0 && b.decal_colour[0][24] == 0);
    a.extra[0] = 19; a.extra[4] = 1; a.extra[8] = 42; a.nextra = 9;
    n = cr_serialize(&a, bytes, sizeof bytes);
    CHECK(n > 0 && cr_parse(&b, bytes, n) == ST_OK);
    CHECK(b.nextra == 9 && b.extra[8] == 42);
    CHECK(cr_decal_layout_set(&a, 3, 0x1234) == ST_OK);
    CHECK(cr_serialize(&a, bytes, sizeof bytes) == 0);
    a.nextra = 0;
    CHECK(cr_decal_layout_set(&a, 3, 0x1234) == ST_OK);
    CHECK(cr_decal_colour_set(&a, 24, 0x5678) == ST_OK);
    CHECK(cr_decal_layout_set(&a, CR_DECAL_ZONES, 1) == ST_E_ARG);
    CHECK(cr_decal_colour_set(&a, CR_DECAL_SLOTS, 1) == ST_E_ARG);
    n = cr_serialize(&a, bytes, sizeof bytes);
    CHECK(n > 0 && cr_parse(&b, bytes, n) == ST_OK);
    CHECK(b.decal_layout[0][3] == 0x1234 && b.decal_colour[0][24] == 0x5678);
}

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    CHECK(cd_load(&cd, argv[1]));
    CHECK(cd.nvisual_part < CD_MAX_VISUAL_PARTS);
    DecalCatalog cat;
    unsigned char bad[8] = {0, 0, 0, 0, 8, 0, 0, 0};
    CHECK(!decal_catalog_parse(&cd, bad, sizeof bad, &cat) && !cat.count);
    CHECK(!decal_catalog_load(argv[1], "../BAD", &cd, &cat) && !cat.count);
    save_test();
    char folder[1024]; snprintf(folder, sizeof folder, "%s/CARS", argv[1]);
    DIR *dir = opendir(folder); CHECK(dir != NULL);
    if (!dir) return 1;
    printf("car\tzone\tlayout\tpart_key\tmodel\tslots\twidebody\tprice\tunlock\tname\n");
    struct dirent *entry; int cars = 0, rows = 0;
    while ((entry = readdir(dir))) {
        char path[1200]; struct stat st;
        if (entry->d_name[0] == '.' || strlen(entry->d_name) > 31) continue;
        snprintf(path, sizeof path, "%s/%s/TEXTURES.BIN", folder, entry->d_name);
        if (stat(path, &st) || st.st_size == 0) continue;
        snprintf(path, sizeof path, "%s/%s/GEOMETRY.BIN", folder, entry->d_name);
        if (stat(path, &st)) continue;
        if (!decal_catalog_load(argv[1], entry->d_name, &cd, &cat)) continue;
        if (!cat.count) continue;
        cars++;
        int zones[CR_DECAL_ZONES] = {0};
        for (int i = 0; i < cat.count; i++) {
            const DecalLayout *x = &cat.entries[i];
            CHECK(x->zone < CR_DECAL_ZONES && x->slot_mask && x->model && x->key);
            CHECK(decal_catalog_find(&cat, x->key, x->zone, x->widebody) != NULL);
            if (!x->widebody) zones[x->zone]++;
            printf("%s\t%u\t%u\t%08x\t%08x\t%02x\t%u\t0\t0\t%s\n", entry->d_name,
                   x->zone, x->number, x->key, x->model, x->slot_mask, x->widebody, x->name);
            rows++;
        }
        for (int i = 0; i < CR_DECAL_ZONES; i++) CHECK(zones[i] > 0);
    }
    closedir(dir);
    CHECK(cars > 0 && rows > 0);
    fprintf(stderr, "decal_layout_test: %d cars, %d layouts, %d failures\n", cars, rows, failed);
    return failed ? 1 : 0;
}

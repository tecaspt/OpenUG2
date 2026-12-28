/* Compare career marker positions read from installed city data by both readers.
 * Usage: career_lines_check DATAROOT. Does not modify installed data. */
#include "career_data.h"
#include "shop.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static CareerData data;
static ShopCareer incoming;

static unsigned char *read_file(const char *root, const char *name, long *length) {
    char path[2048];
    if (snprintf(path, sizeof path, "%s/%s", root, name) >= (int)sizeof path) return NULL;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) || (*length = ftell(f)) <= 0 || fseek(f, 0, SEEK_SET)) {
        fclose(f); return NULL;
    }
    unsigned char *bytes = malloc((size_t)*length);
    if (!bytes || fread(bytes, 1, (size_t)*length, f) != (size_t)*length) {
        free(bytes); fclose(f); return NULL;
    }
    fclose(f); return bytes;
}

int main(int argc, char **argv) {
    if (argc != 2) { fprintf(stderr, "usage: %s DATAROOT\n", argv[0]); return 2; }
    if (!cd_load(&data, argv[1])) { fprintf(stderr, "career load: %s\n", data.error); return 1; }
    long global_length = 0, city_length = 0;
    unsigned char *global = read_file(argv[1], "GLOBAL/GLOBALB.BUN", &global_length);
    unsigned char *city = read_file(argv[1], "TRACKS/ROUTESL4RA/PathsFreeRoam.bin", &city_length);
    if (!global || !city || !shop_career_read(global, global_length, &incoming)) {
        fprintf(stderr, "cannot read comparison data\n"); free(global); free(city); return 1;
    }
    int count = 0, backwards = 0, missing = 0, named = 0;
    double max = 0;
    for (int i = 0; i < incoming.nev; i++) {
        const ShopCareerEvent *event = &incoming.ev[i];
        if (event->stage < 1 || event->stage > 5 || event->mode == 3) continue;
        int race = cd_find(&data, event->hash);
        int zone = cd_find_zone(&data, event->place);
        float pos[3], road[2];
        if (race < 0 || zone < 0 || !shop_event_place(city, city_length, event->place, pos, road)) {
            fprintf(stderr, "missing career event or trigger: %s\n", event->name); missing++; continue;
        }
        const CdRace *ours = &data.race[race];
        if (ours->locator_hash != event->place || !ours->nheat ||
            (ours->heat[0].dir & 1) != event->backward[0]) {
            fprintf(stderr, "career event mismatch: %s\n", event->name); missing++; continue;
        }
        int marker = cd_find_marker(&data, ours->name_hash);
        float x = marker >= 0 ? data.marker[marker].x : data.zone[zone].cx;
        float y = marker >= 0 ? data.marker[marker].y : data.zone[zone].cy;
        float z = marker >= 0 ? data.marker[marker].z : data.zone[zone].z;
        double delta = hypot(hypot((double)x-pos[0], (double)y-pos[1]), (double)z-pos[2]);
        if (delta > max) max = delta;
        if (delta > 0.001) { fprintf(stderr, "position mismatch %s: %.6f m\n", event->name, delta); missing++; }
        count++; backwards += event->backward[0];
        if (!strcmp(event->name, "S2_URL_2") || !strcmp(event->name, "S3_URL_8") ||
            !strcmp(event->name, "S4_URL_7")) {
            printf("%s: %.6f %.6f %.6f, reverse %d, difference %.6f m\n",
                   event->name, pos[0], pos[1], pos[2], event->backward[0], delta);
            named++;
        }
    }
    printf("career rows compared: %d; backward first heats: %d; missing/mismatched: %d; largest 3D difference: %.6f m\n",
           count, backwards, missing, max);
    free(global); free(city);
    return missing || named != 3 || count == 0;
}

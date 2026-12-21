#include "data_path.h"
#ifndef OPENUG2_CAR_REGION_H
#define OPENUG2_CAR_REGION_H

#include <stdio.h>
#include <string.h>

typedef enum { CAR_REGION_US, CAR_REGION_ROW } CarRegion;

static inline int car_region_has_file(const char *root, const char *name)
{
    char path[1100];
    int n = snprintf(path, sizeof path, "%s/LANGUAGES/%s", root, name);
    if (n < 0 || (size_t)n >= sizeof path) return 0;
    FILE *f = n2_data_fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

static inline CarRegion car_region_from_root(const char *root)
{
    static const char *const languages[] = { "Dutch", "Danish", "Japanese", "Korean", "Chinese", "Thailand" };
    if (!root || !*root || car_region_has_file(root, "agree.usa")) return CAR_REGION_US;
    for (size_t i = 0; i < sizeof languages / sizeof languages[0]; i++) {
        char name[32];
        snprintf(name, sizeof name, "%s.bin", languages[i]);
        if (car_region_has_file(root, name)) return CAR_REGION_ROW;
        snprintf(name, sizeof name, "%s.bin.bacc", languages[i]);
        if (car_region_has_file(root, name)) return CAR_REGION_ROW;
    }
    return CAR_REGION_US;
}

/* PC v1.2 at 0x5022C0. Use the data names for the car types in the two tables. */
static inline int car_region_allows(CarRegion region, const char *car)
{
    if (region == CAR_REGION_US) return strcmp(car, "CORSA") && strcmp(car, "PEUGOT106");
    return strcmp(car, "CIVIC") && strcmp(car, "RSX");
}

#endif

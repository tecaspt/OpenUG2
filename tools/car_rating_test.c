/* car_rating: checks the rating bars against the retail check values and the verified Python model output. */
#include "car_rating.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
static const struct { const char *n; float v[3]; } K[] = {
    {"PEUGOT",{0.127,0.030,0.318}},
    {"FOCUS",{0.086,0.030,0.330}},
    {"COROLLA",{0.030,0.030,0.355}},
    {"240SX",{0.124,0.046,0.347}},
    {"MIATA",{0.093,0.030,0.405}},
    {"CIVIC",{0.091,0.030,0.351}},
    {"PEUGOT106",{0.100,0.146,0.399}},
    {"CORSA",{0.090,0.119,0.381}},
    {"HUMMER",{0.030,0.030,0.041}},
    {"NAVIGATOR",{0.030,0.030,0.030}},
    {"ESCALADE",{0.047,0.030,0.096}},
    {"TIBURON",{0.144,0.110,0.295}},
    {"SENTRA",{0.139,0.092,0.255}},
    {"CELICA",{0.207,0.046,0.337}},
    {"IS300",{0.189,0.128,0.257}},
    {"SUPRA",{0.178,0.229,0.227}},
    {"GOLF",{0.143,0.055,0.256}},
    {"A3",{0.268,0.275,0.321}},
    {"RSX",{0.163,0.183,0.338}},
    {"ECLIPSE",{0.166,0.110,0.345}},
    {"TT",{0.250,0.275,0.433}},
    {"RX8",{0.276,0.210,0.403}},
    {"350Z",{0.333,0.275,0.309}},
    {"G35",{0.274,0.238,0.277}},
    {"3000GT",{0.303,0.311,0.327}},
    {"GTO",{0.291,0.275,0.197}},
    {"MUSTANGGT",{0.275,0.275,0.214}},
    {"SKYLINE",{0.249,0.275,0.509}},
    {"LANCEREVO8",{0.323,0.275,0.421}},
    {"RX7",{0.308,0.275,0.361}},
    {"IMPREZAWRX",{0.369,0.275,0.320}},
};
/* Expected values from the retail rating routines replayed on the captured PC image. */
static const struct {
    const char *name;
    int ids[20]; /* terminated by -1 */
    unsigned unique;
    float expected[3];
} upgraded[] = {
    {"GOLF", {15, 16, 17, 18, -1}, 0, {0.203135f, 0.054900f, 0.256146f}},
    {"GOLF", {8, -1}, 0, {0.145895f, 0.054900f, 0.256146f}},
    {"SKYLINE", {6, 7, -1}, 0, {0.275426f, 0.274500f, 0.508860f}},
    {"SUPRA", {45, -1}, 0, {0.178284f, 0.366001f, 0.226956f}},
    {"GOLF", {12, 38, 39, 40, -1}, CRAT_UNIQUE_NITROUS, {0.205567f, 0.108025f, 0.269452f}},
    {"GOLF", {56, 65, -1}, 0, {0.143067f, 0.054900f, 0.271653f}},
    {"240SX", {0, 1, 6, 7, 10, 11, 30, 31, 32, 36, 45, 48, 49, 50, 53, -1},
     0, {0.258495f, 0.283651f, 0.520494f}},
    {"IMPREZAWRX", {11, 14, 28, 35, 37, 51, 55, -1}, 0, {0.650566f, 0.768000f, 0.511385f}},
    {"MIATA", {-1}, CRAT_UNIQUE_WEIGHT | CRAT_UNIQUE_TRANSMISSION | CRAT_UNIQUE_NITROUS |
                    CRAT_UNIQUE_ENGINE | CRAT_UNIQUE_TURBO | CRAT_UNIQUE_BRAKES |
                    CRAT_UNIQUE_ECU | CRAT_UNIQUE_TIRES,
     {0.203054f, 0.030000f, 0.486299f}},
};

int main(int argc, char **argv) {
    const char *root = argc > 1 ? argv[1] : (getenv("OPENUG2_DATA") ? getenv("OPENUG2_DATA") : "data");
    CratData *d;
    int bad = 0;
    if (!crat_load(&d, root)) { fprintf(stderr, "car_rating_test: crat_load failed\n"); return 1; }
    const CratParts stock = {0};
    for (size_t i = 0; i < sizeof K / sizeof *K; i++) {
        float r[3];
        if (!crat_rating(d, K[i].n, r)) { printf("FAIL %s unknown\n", K[i].n); bad++; continue; }
        float empty[3];
        if (!crat_rating_parts(d, K[i].n, &stock, empty) ||
            empty[0] != r[0] || empty[1] != r[1] || empty[2] != r[2]) {
            printf("FAIL %s empty parts differ from stock\n", K[i].n);
            bad++;
        }
        for (int k = 0; k < 3; k++)
            if (fabsf(r[k] - K[i].v[k]) > 0.002f) {
                printf("FAIL %s[%d] got %.4f want %.3f\n", K[i].n, k, r[k], K[i].v[k]);
                bad++;
            }
    }
    for (size_t i = 0; i < sizeof upgraded / sizeof *upgraded; i++) {
        CratParts parts = {0};
        parts.unique = upgraded[i].unique;
        for (size_t j = 0; upgraded[i].ids[j] >= 0; j++) {
            int id = upgraded[i].ids[j];
            parts.components[id / 32] |= UINT32_C(1) << (id % 32);
        }
        float r[3];
        if (!crat_rating_parts(d, upgraded[i].name, &parts, r)) {
            printf("FAIL upgraded vector %zu (%s) unavailable\n", i, upgraded[i].name);
            bad++;
            continue;
        }
        for (int k = 0; k < 3; k++) {
            if (!(fabsf(r[k] - upgraded[i].expected[k]) <= 0.00001f)) {
                printf("FAIL upgraded vector %zu (%s)[%d] got %.6f want %.6f\n",
                       i, upgraded[i].name, k, r[k], upgraded[i].expected[k]);
                bad++;
            }
        }
    }
    float r[3];
    if (crat_rating_parts(d, "NOSUCHCAR", &stock, r)) { printf("FAIL unknown car accepted\n"); bad++; }
    crat_free(d);
    if (bad) return 1;
    printf("car_rating_test: PASS\n");
    return 0;
}

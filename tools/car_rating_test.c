/* car_rating: checks the rating bars against the retail check values and the verified Python model output. */
#include "car_rating.h"
#include "data_path.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

/* A broken optional score table must not disable the existing rating bars. */
static int malformed_score_table(const char *root) {
    char path[1024];
    unsigned char *buf = NULL;
    CratData *data = NULL;
    CratParts selected = {{1u, 2u, 4u}, CRAT_UNIQUE_ENGINE};
    float rating[3];
    int ok = 0;
    snprintf(path, sizeof path, "%s/GLOBAL/GLOBALB.BUN", root);
    FILE *f = n2_data_fopen(path, "rb");
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) goto done;
    long length = ftell(f);
    if (length <= 0 || fseek(f, 0, SEEK_SET) != 0) goto done;
    buf = malloc((size_t)length);
    if (!buf || fread(buf, 1, (size_t)length, f) != (size_t)length) goto done;
    static const unsigned char marker[] = {0x30, 0x4a, 0x03, 0x80, 0x80, 0x51, 0x00, 0x00,
                                           0x31, 0x4a, 0x03, 0x00};
    size_t i;
    for (i = 0; i + sizeof marker + 8 <= (size_t)length; i++)
        if (memcmp(buf + i, marker, sizeof marker) == 0) break;
    if (i + sizeof marker + 8 > (size_t)length) goto done;
    memset(buf + i + 16, 0xff, 4); /* invalid first child count */
    if (!crat_parse(&data, buf, (size_t)length)) goto done;
    ok = crat_rating(data, "350Z", rating) &&
         !crat_package_for_score(data, "350Z", 320.0f, &selected) &&
         !crat_apply_package_for_score(data, "350Z", 320.0f, &selected) &&
         selected.components[0] == 1u && selected.components[1] == 2u &&
         selected.components[2] == 4u && selected.unique == CRAT_UNIQUE_ENGINE;
done:
    crat_free(data);
    free(buf);
    fclose(f);
    return ok;
}

/* Change two real package descriptors to exercise ordering and a failed
 * prerequisite without relying on the inspected catalogue's equal ranks. */
static int custom_aero_packages(const char *root) {
    char path[1024];
    unsigned char *buf = NULL;
    CratData *data = NULL;
    int ok = 0;
    snprintf(path, sizeof path, "%s/GLOBAL/GLOBALB.BUN", root);
    FILE *f = n2_data_fopen(path, "rb");
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) || ftell(f) <= 0) goto done;
    long length = ftell(f);
    if (fseek(f, 0, SEEK_SET)) goto done;
    buf = malloc((size_t)length);
    if (!buf || fread(buf, 1, (size_t)length, f) != (size_t)length) goto done;
    static const unsigned char marker[] = {0x15, 0x4a, 0x03, 0x00, 0x88, 0x2c, 0x00, 0x00};
    size_t off;
    for (off = 0; off + sizeof marker + 30u * 380u <= (size_t)length; ++off)
        if (!memcmp(buf + off, marker, sizeof marker)) break;
    if (off + sizeof marker + 30u * 380u > (size_t)length) goto done;
    unsigned char *group = buf + off + 8 + 27 * 380;
    float smaller = 0.1f, larger = 0.3f;
    memcpy(group + 12 + 48, &smaller, sizeof smaller);
    memcpy(group + 12 + 92 + 48, &larger, sizeof larger);
    if (!crat_parse(&data, buf, (size_t)length)) goto done;
    CratParts selected = {{1u, 0, 0}, CRAT_UNIQUE_ENGINE};
    if (!crat_aero_package(data, 0.15f, &selected) ||
        selected.components[0] != 1u || selected.components[1] != (UINT32_C(1) << (59 - 32)) ||
        selected.components[2] || selected.unique != CRAT_UNIQUE_ENGINE) goto done;
    crat_free(data); data = NULL;
    int32_t required = 67;
    memcpy(group + 12 + 92 + 84, &required, sizeof required);
    if (!crat_parse(&data, buf, (size_t)length)) goto done;
    CratParts before = {{1u, 2u, 4u}, CRAT_UNIQUE_ENGINE};
    selected = before;
    if (crat_aero_package(data, 0.15f, &selected) ||
        memcmp(selected.components, before.components, sizeof before.components) ||
        selected.unique != before.unique) goto done;
    crat_free(data); data = NULL;
    required = -1;
    int32_t excluded = 12;
    memcpy(group + 12 + 92 + 84, &required, sizeof required);
    memcpy(group + 12 + 92 + 64, &excluded, sizeof excluded);
    if (!crat_parse(&data, buf, (size_t)length)) goto done;
    selected = (CratParts){{1u | (UINT32_C(1) << 12), 0, 0}, CRAT_UNIQUE_ENGINE};
    if (!crat_aero_package(data, 0.15f, &selected) || selected.components[0] != 1u ||
        selected.components[1] != (UINT32_C(1) << (59 - 32)) || selected.components[2]) goto done;
    ok = 1;
done:
    crat_free(data);
    free(buf);
    fclose(f);
    return ok;
}

static int road_profile_tests(const char *root) {
    CratRoadProfile profile = {.cap_mps = 63};
    for (int i = 0; i < 64; i++) profile.acceleration[i] = (float)i * 2;
    if (crat_road_acceleration(&profile, -5) != 0 || crat_road_acceleration(&profile, 1.5f) != 3 ||
        crat_road_acceleration(&profile, 100) != 126 || !isnan(crat_road_acceleration(NULL, 1)) ||
        !isnan(crat_road_acceleration(&profile, NAN))) return 0;
    profile.acceleration[5] = -1;
    if (!isnan(crat_road_acceleration(&profile, 1))) return 0;
    char path[1024];
    snprintf(path, sizeof path, "%s/GLOBAL/GLOBALB.BUN", root);
    FILE *f = n2_data_fopen(path, "rb");
    if (!f) return 0;
    unsigned char *buf = NULL;
    CratData *data = NULL;
    int ok = 0;
    if (fseek(f, 0, SEEK_END)) goto done;
    long len = ftell(f);
    if (len <= 0 || fseek(f, 0, SEEK_SET)) goto done;
    buf = malloc((size_t)len);
    if (!buf || fread(buf, 1, (size_t)len, f) != (size_t)len) goto done;
    const unsigned char marker[] = {0x33, 0x4a, 0x03, 0x00, 0x30, 0x04, 0x00, 0x00};
    size_t off;
    for (off = 0; off + 8 + 1072 <= (size_t)len; off++)
        if (!memcmp(buf + off, marker, sizeof marker)) break;
    if (off + 8 + 1072 > (size_t)len) goto done;
    for (int c = 0; c < 4; c++) {
        unsigned char *row = buf + off + 8 + c * 268;
        float cap = 63;
        memcpy(row, &cap, 4);
        for (int i = 0; i < 64; i++) {
            float value = (float)(c * 100 + i * 2);
            memcpy(row + 12 + i * 4, &value, 4);
        }
    }
    if (!crat_parse(&data, buf, (size_t)len)) goto done;
    for (int c = 0; c < 4; c++) {
        const CratRoadProfile *p = crat_road_profile(data, c);
        if (!p || crat_road_acceleration(p, 1.5f) != c * 100 + 3) goto done;
    }
    if (crat_road_profile(data, -1) || crat_road_profile(data, 4)) goto done;
    crat_free(data); data = NULL;
    float invalid = NAN;
    memcpy(buf + off + 8 + 268 + 12, &invalid, 4);
    if (!crat_parse(&data, buf, (size_t)len)) goto done;
    float rating[3];
    if (!crat_road_profile(data, 0) || crat_road_profile(data, 1) ||
        !crat_road_profile(data, 2) || !crat_rating(data, "350Z", rating)) goto done;
    crat_free(data); data = NULL;
    /* A missing optional leaf must leave the existing selectors available. */
    buf[off] = 0xfe;
    if (!crat_parse(&data, buf, (size_t)len) || crat_road_profile(data, 0) ||
        !crat_rating(data, "350Z", rating)) goto done;
    crat_free(data); data = NULL;
    buf[off] = marker[0];
    buf[off + 4]--;
    if (!crat_parse(&data, buf, (size_t)len) || crat_road_profile(data, 0) ||
        !crat_rating(data, "350Z", rating)) goto done;
    ok = 1;
done:
    crat_free(data);
    free(buf);
    fclose(f);
    return ok;
}

int main(int argc, char **argv) {
    const char *root = argc > 1 ? argv[1] : (getenv("OPENUG2_DATA") ? getenv("OPENUG2_DATA") : "data");
    CratData *d;
    int bad = 0;
    if (!road_profile_tests(root)) { printf("FAIL road profiles\n"); bad++; }
    if (!crat_load(&d, root)) { fprintf(stderr, "car_rating_test: crat_load failed\n"); return 1; }
    for (int c = 0; c < 4; c++) {
        const CratRoadProfile *p = crat_road_profile(d, c);
        if (!p || !isfinite(crat_road_acceleration(p, p->cap_mps * .5f))) {
            printf("FAIL installed road profile %d\n", c);
            bad++;
        }
    }
    const CratParts stock = {0};
    for (size_t i = 0; i < sizeof K / sizeof *K; i++) {
        float r[3];
        if (!crat_rating(d, K[i].n, r)) { printf("FAIL %s unknown\n", K[i].n); bad++; continue; }
        float score, first, last;
        if (!crat_stock_opponent_score(d, K[i].n, &score) ||
            !crat_package_score_bounds(d, K[i].n, &first, &last) ||
            fabsf(score-(first-144.121399f)/(613.896545f-144.121399f))>0.00001f) {
            printf("FAIL %s stock opponent score\n", K[i].n); bad++;
        }
        float empty[3];
        if (!crat_rating_parts(d, K[i].n, &stock, empty) ||
            empty[0] != r[0] || empty[1] != r[1] || empty[2] != r[2]) {
            printf("FAIL %s empty parts differ from stock\n", K[i].n);
            bad++;
        }
        /* 0x5b53a0, 0x5b6a20 and 0x5b5490 clamp each rating to
         * [0.03, 1]. Reject NaNs as well as out-of-range results. */
        for (int k = 0; k < 3; k++)
            if (!isfinite(r[k]) || r[k] < .03f || r[k] > 1.f ||
                fabsf(r[k] - K[i].v[k]) > 0.002f) {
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
    for (size_t i = 0; i < sizeof K / sizeof *K; i++) {   /* engine peaks: a bigger engine never lowers them */
        CratParts engine = stock;
        engine.unique = CRAT_UNIQUE_ENGINE | CRAT_UNIQUE_TURBO;
        CratParts weight = stock;
        weight.unique = CRAT_UNIQUE_WEIGHT;
        float a[2], b[2], c[2], bar[2], more[2], same[2];
        if (!crat_engine_peaks(d, K[i].n, &stock, a, bar) || !crat_engine_peaks(d, K[i].n, &engine, b, more) ||
            !crat_engine_peaks(d, K[i].n, &weight, c, same) ||
            a[0] < 80 || a[0] > 900 || a[1] < 50 || a[1] > 500 || b[0] < a[0] || b[1] < a[1] ||
            c[0] != a[0] || c[1] != a[1] || more[0] < bar[0] || more[1] < bar[1] ||
            bar[0] < 0 || more[0] > 1 || bar[1] < 0 || more[1] > 1) {
            printf("FAIL %s engine peaks %.1f Nm %.1f kW, with parts %.1f %.1f\n", K[i].n, a[0], a[1], b[0], b[1]);
            bad++;
        }
    }
    float r[3];
    if (crat_rating_parts(d, "NOSUCHCAR", &stock, r)) { printf("FAIL unknown car accepted\n"); bad++; }
    float opponent_score=0;
    if (!crat_stock_opponent_score(d, "350Z", &opponent_score) ||
        fabsf(opponent_score-0.3672489f)>0.00001f ||
        crat_stock_opponent_score(d, "NOSUCHCAR", &opponent_score) ||
        crat_stock_opponent_score(d, "TAXI", &opponent_score)) {
        printf("FAIL stock opponent score\n"); bad++;
    }
    /* 350Z: the first two retail rows are 316.64581298828125 (empty)
     * and 320.28826904296875 (ID 48). Their midpoint is exactly representable. */
    CratParts selected = {{0}, 0};
    float low = 0, high = 0;
    if (!crat_package_score_bounds(d, "350Z", &low, &high) ||
        low != 316.64581298828125f || high != 583.816650390625f ||
        crat_package_score_bounds(d, "NOSUCHCAR", &low, &high)) {
        printf("FAIL package score bounds\n"); bad++;
    }
    float target_score, target_handling;
    if (!crat_package_targets(d, "350Z", -1.0f, &target_score, &target_handling) ||
        target_score != low || fabsf(target_handling - 0.03f) > 1e-6f ||
        !crat_package_targets(d, "350Z", 5.0f, &target_score, &target_handling) ||
        fabsf(target_score - (low + high) * 0.5f) > 1e-4f ||
        fabsf(target_handling - (0.03f + 0.92363745f) * 0.5f) > 1e-6f ||
        !crat_package_targets(d, "350Z", 11.0f, &target_score, &target_handling) ||
        fabsf(target_score - high) > 1e-4f || fabsf(target_handling - 0.92363745f) > 1e-6f ||
        crat_package_targets(d, "350Z", NAN, &target_score, &target_handling)) {
        printf("FAIL package targets\n"); bad++;
    }
    if (!crat_package_for_score(d, "350Z", 300.0f, &selected) ||
        selected.components[0] || selected.components[1] || selected.components[2]) {
        printf("FAIL package lower bound\n"); bad++;
    }
    selected.unique = CRAT_UNIQUE_ENGINE;
    if (!crat_package_for_score(d, "350Z", 318.467041015625f, &selected) ||
        selected.components[0] || selected.components[1] != (UINT32_C(1) << 16) ||
        selected.components[2] || selected.unique != CRAT_UNIQUE_ENGINE) {
        printf("FAIL package midpoint and bit order\n"); bad++;
    }
    if (!crat_package_for_score(d, "350Z", 1000.0f, &selected) ||
        selected.components[0] != UINT32_C(0x53f94cff) ||
        selected.components[1] != UINT32_C(0x929fbcb8) ||
        selected.components[2] != UINT32_C(0x4)) {
        printf("FAIL package upper bound\n"); bad++;
    }
    if (crat_package_for_score(d, "NOSUCHCAR", 1.0f, &selected) ||
        crat_package_for_score(d, "350Z", NAN, &selected)) {
        printf("FAIL invalid package request\n"); bad++;
    }
    selected.components[0] = 1u; /* listed ID 0 is cleared */
    selected.components[1] = 2u; /* unlisted ID 33 is retained */
    selected.components[2] = 0;
    selected.unique = CRAT_UNIQUE_ENGINE;
    if (!crat_apply_package_for_score(d, "350Z", 300.0f, &selected) ||
        selected.components[0] || selected.components[1] != 2u ||
        selected.components[2] || selected.unique != CRAT_UNIQUE_ENGINE ||
        !crat_apply_package_for_score(d, "350Z", 318.467041015625f, &selected) ||
        selected.components[1] != (2u | (UINT32_C(1) << 16))) {
        printf("FAIL package group clearing\n"); bad++;
    }
    CratParts corrected = {{0, 2u, 0}, CRAT_UNIQUE_ENGINE};
    CratParts expected_correction = corrected;
    if (!crat_apply_package_for_score(d, "350Z", 450.0f, &expected_correction) ||
        !crat_apply_handling_correction(d, "350Z", 300.0f, 1.0f, 0.0f, &corrected) ||
        memcmp(corrected.components, expected_correction.components, sizeof corrected.components) ||
        corrected.unique != CRAT_UNIQUE_ENGINE || !(corrected.components[1] & 2u)) {
        printf("FAIL handling correction selection\n"); bad++;
    }
    CratParts before_correction = corrected;
    if (!crat_apply_handling_correction(d, "350Z", 300.0f, -1.0f, NAN, &corrected) ||
        memcmp(corrected.components, before_correction.components, sizeof corrected.components) ||
        crat_apply_handling_correction(d, "350Z", 300.0f, 0.5f, NAN, &corrected) ||
        crat_apply_handling_correction(d, "350Z", INFINITY, 0.5f, 0.2f, &corrected) ||
        memcmp(corrected.components, before_correction.components, sizeof corrected.components)) {
        printf("FAIL handling correction skip or invalid input\n"); bad++;
    }
    static const struct { float target; int ids[5]; } aero[] = {
        {0.0f, {-1}}, {0.049f, {-1}}, {0.05f, {56, -1}},
        {0.1f, {56, -1}}, {0.2f, {56, 59, -1}},
        {0.3f, {56, 59, 62, 65, -1}}, {0.4f, {57, 59, 62, 65, -1}},
        {0.5f, {57, 60, 62, 65, -1}}, {0.6f, {57, 60, 63, 65, -1}},
        {0.7f, {57, 60, 63, 66, -1}}, {0.8f, {58, 61, 63, 66, -1}},
        {0.9f, {58, 61, 64, 66, -1}}, {1.0f, {58, 61, 64, 67, -1}}
    };
    for (size_t i = 0; i < sizeof aero / sizeof *aero; ++i) {
        CratParts actual = {{1u, UINT32_C(1) << (58 - 32), 0}, CRAT_UNIQUE_ENGINE};
        uint32_t expected[3] = {1u, 0, 0};
        for (int j = 0; aero[i].ids[j] >= 0; ++j) {
            unsigned id = (unsigned)aero[i].ids[j];
            expected[id / 32] |= UINT32_C(1) << (id % 32);
        }
        if (!crat_aero_package(d, aero[i].target, &actual) ||
            memcmp(actual.components, expected, sizeof expected) || actual.unique != CRAT_UNIQUE_ENGINE) {
            printf("FAIL aero selection %.2f: %08x %08x %08x\n", aero[i].target,
                   actual.components[0], actual.components[1], actual.components[2]);
            bad++;
        }
    }
    {
        CratParts previous = {{1u, UINT32_C(1) << (53 - 32), 0}, CRAT_UNIQUE_ENGINE};
        CratParts before = previous;
        CratParts edited = {{1u, (UINT32_C(1) << (55 - 32)) | (UINT32_C(1) << (58 - 32)), 0}, CRAT_UNIQUE_ENGINE};
        uint32_t expected = (UINT32_C(1) << (55 - 32)) | (UINT32_C(1) << (56 - 32)) |
                            (UINT32_C(1) << (59 - 32));
        if (!crat_aero_preview(d, &previous, &edited) || edited.components[0] != 1u ||
            edited.components[1] != expected || edited.components[2] ||
            edited.unique != CRAT_UNIQUE_ENGINE || memcmp(&previous, &before, sizeof previous)) {
            printf("FAIL aero preview uses prior cache\n"); bad++;
        }
    }
    {
        CratParts actual = {{1u, 2u, 4u}, CRAT_UNIQUE_ENGINE}, before = actual;
        if (crat_aero_package(d, NAN, &actual) || crat_aero_package(d, -0.1f, &actual) ||
            crat_aero_package(d, 1.1f, &actual) || memcmp(&actual, &before, sizeof actual)) {
            printf("FAIL invalid aero target\n"); bad++;
        }
    }
    if (!custom_aero_packages(root)) { printf("FAIL custom aero packages\n"); bad++; }
    if (!malformed_score_table(root)) { printf("FAIL malformed optional score table\n"); bad++; }
    crat_free(d);
    if (bad) return 1;
    printf("car_rating_test: PASS\n");
    return 0;
}

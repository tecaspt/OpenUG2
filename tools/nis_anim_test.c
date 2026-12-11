/* NIS car path decode on the installed ShopEnter1/ShopExit1 bundles (skips when the data root is absent). */
#include "nis_anim.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
static unsigned char *slurp(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long l = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *b = malloc((size_t)l); *n = fread(b, 1, (size_t)l, f); fclose(f); return b;
}
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
static void at(const NisCarPath *p, int frame, float x, float y, float yawdeg) {
    float pos[3], yaw; nis_car_path_sample(p, frame * 2, pos, &yaw);
    float d = yaw * 57.29578f - yawdeg; while (d > 180) d -= 360; while (d < -180) d += 360;
    printf("  f%-3d (%.4f %.4f %.4f) yaw %.2f\n", frame, pos[0], pos[1], pos[2], yaw * 57.29578f);
    CHECK(fabsf(pos[0] - x) < 2e-3f && fabsf(pos[1] - y) < 2e-3f && fabsf(d) < 0.2f);
}
int main(int argc, char **argv) {
    const char *root = argc > 1 ? argv[1] : getenv("OPENUG2_DATA");
    char path[1024]; size_t n; unsigned char *b; NisCarPath p;
    if (!root) { puts("nis_anim_test: SKIP (no data root)"); return 0; }
    snprintf(path, sizeof path, "%s/NIS/Scene_ShopEnter1_BundleB.bun", root);
    if (!(b = slurp(path, &n))) { puts("nis_anim_test: SKIP (no ShopEnter1)"); return 0; }
    CHECK(nis_car_path_load(&p, b, n, 1) && p.nkeys == 71 && p.frames == 140);
    at(&p, 0, 1.9690f, -5.2318f, 151.10f); at(&p, 70, 0.0376f, -3.5393f, 122.8f); at(&p, 140, 0.9343f, 6.1551f, 76.7f);
    CHECK(!nis_car_path_load(&p, b, n, 2));                    /* no second car */
    CHECK(!nis_car_path_load(&p, b, n / 2, 1));                /* truncated */
    free(b);
    snprintf(path, sizeof path, "%s/NIS/Scene_ShopExit1_BundleB.bun", root);
    if ((b = slurp(path, &n))) {
        CHECK(nis_car_path_load(&p, b, n, 1) && p.frames == 120);
        at(&p, 0, -1.3455f, 4.2638f, -59.8f); at(&p, 60, 0.0952f, -0.6369f, -86.8f); at(&p, 120, 0.0384f, -4.7785f, -90.6f);
        free(b);
    }
    {   /* event track parse + door controller on the installed ShopEnter1/ShopExit1 tracks */
        static const char demo[] = "// c\r\nEVENT: 0.0f WORLD_MESSAGE DOOR_POSITION 0.0f 0.0f\r\n"
            "EVENT: 21.0f WORLD_MESSAGE DOOR_POSITION 1.0f 140.0f\r\nEVENT: 35.0 CAR_AUDIO_PATTERN \t1 \t3 1.0f\r\n";
        NisEventTrack t; NisDoor d = {0.5f, 0, 0};
        CHECK(nis_events_parse(&t, demo, sizeof demo - 1) == 3);
        CHECK(t.ev[2].kind == NIS_EV_CAR_AUDIO && t.ev[2].car == 1 && t.ev[2].pattern == 3 && t.ev[2].param == 1);
        nis_door_step(&d, &t, -1, 0); CHECK(d.pos == 0.0f);            /* frame-0 snap closed */
        nis_door_step(&d, &t, 0, 21); CHECK(d.pos == 0.0f);
        nis_door_step(&d, &t, 21, 91); CHECK(fabsf(d.pos - 0.5f) < 1e-4f);
        nis_door_step(&d, &t, 91, 300); CHECK(d.pos == 1.0f);
        snprintf(path, sizeof path, "%s/NIS/Scene_ShopExit1_EvtTrk.txt", root);
        if ((b = slurp(path, &n))) {
            CHECK(nis_events_parse(&t, (const char *)b, n) >= 2);
            NisDoor x = {0, 0, 0}; nis_door_step(&x, &t, -1, 0); CHECK(x.pos == 1.0f);   /* exit starts open */
            nis_door_step(&x, &t, 0, 75); CHECK(fabsf(x.pos - 0.5f) < 1e-4f);           /* close at 40 over 70 */
            free(b);
        }
    }
    printf("nis_anim_test: %s\n", fails ? "FAIL" : "PASS"); return fails != 0;
}

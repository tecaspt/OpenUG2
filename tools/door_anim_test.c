#include "door_anim.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int near(int panel, const char *what, float got, float want, float tolerance) {
    if (fabsf(got - want) <= tolerance) return 1;
    fprintf(stderr, "door-anim-test: panel %c %s got %.6f, expected %.6f\n",
            'A' + panel, what, got, want);
    return 0;
}

static int check_panels(const DoorAnim *d) {
    const uint32_t models[] = {0x10246183, 0x142ef2a4, 0x183983c5, 0x1c4414e6};
    const float dy[] = {8.74f, 7.25f, 5.75f, 4.26f};
    const float dz[] = {0.02f, 1.52f, 3.01f, 4.51f};
    const float z[] = {23.673f, 22.179f, 20.685f, 19.191f};
    /* Closed world origins from the STREAML4RA placement rows in M9-NIS.
     * Local X/Y axes from the car-lot matrix at L4RA offset 0x56050. */
    const float x_axis[] = {0.019248003f, -0.999815047f};
    const float y_axis[] = {0.999815047f, 0.019248003f};

    if (door_anim_panel_count(d) != 4 ||
        door_open_to_key(0) != 0 || door_open_to_key(0.5f) != 45 ||
        door_open_to_key(1) != 90) return 0;

    int ok = 1;
    for (int i = 0; i < 4; i++) {
        const float pivot[] = {-719.997f, -876.376f, z[i]};
        float m[16], delta[3];
        if (door_anim_panel_model(d, i) != models[i]) return 0;
        door_anim_pose(d, i, 0, m);
        for (int j = 0; j < 16; j++)
            ok &= near(i, "key-zero identity", m[j], j % 5 == 0 ? 1 : 0, 0);

        /* Anchors have no factor 2 (0x6e7967-0x6e798c): no jumps at 8-key block boundaries. */
        float prev[3] = {pivot[0], pivot[1], pivot[2]}, step = 0;
        for (int k = 0; k <= 90; k++) {
            float s = 0;
            door_anim_pose(d, i, (float)k, m);
            for (int row = 0; row < 3; row++) {
                float p = m[row] * pivot[0] + m[4 + row] * pivot[1] +
                          m[8 + row] * pivot[2] + m[12 + row];
                s += (p - prev[row]) * (p - prev[row]);
                prev[row] = p;
            }
            if (sqrtf(s) > step) step = sqrtf(s);
        }
        ok &= near(i, "largest step", step < 0.2f ? 0 : step, 0, 0);

        door_anim_pose(d, i, 90, m);
        for (int row = 0; row < 3; row++)
            delta[row] = m[row] * pivot[0] + m[4 + row] * pivot[1] +
                         m[8 + row] * pivot[2] + m[12 + row] - pivot[row];
        ok &= near(i, "local pivot delta X", delta[0] * x_axis[0] + delta[1] * x_axis[1], 0, 0.01f);
        ok &= near(i, "local pivot delta Y", delta[0] * y_axis[0] + delta[1] * y_axis[1], dy[i], 0.01f);
        ok &= near(i, "local pivot delta Z", delta[2], dz[i], 0.01f);

        /* A -90 degree fold leaves X fixed, sends Y to -Z and Z to Y. */
        for (int row = 0; row < 3; row++) {
            ok &= near(i, "folded X", m[row] * x_axis[0] + m[4 + row] * x_axis[1],
                       row < 2 ? x_axis[row] : 0, 0.01f);
            ok &= near(i, "folded Y", m[row] * y_axis[0] + m[4 + row] * y_axis[1],
                       row == 2 ? -1 : 0, 0.01f);
            ok &= near(i, "folded Z", m[8 + row], row < 2 ? y_axis[row] : 0, 0.01f);
        }
    }
    return ok;
}

int main(void) {
    const char *root = getenv("OPENUG2_DATA") ? getenv("OPENUG2_DATA") : "data";
    char path[1024];
    snprintf(path, sizeof path, "%s/TRACKS/L4RA.BUN", root);
    FILE *f = fopen(path, "rb");
    if (!f) {
        if (errno == ENOENT) {
            puts("door-anim-test: SKIP (L4RA.BUN absent)");
            return 0;
        }
        perror(path);
        return 1;
    }

    long len = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
    unsigned char *bun = len > 0 && fseek(f, 0, SEEK_SET) == 0 ? malloc((size_t)len) : NULL;
    DoorAnim d;
    int loaded = bun && fread(bun, 1, (size_t)len, f) == (size_t)len &&
                 door_anim_load(&d, bun, (size_t)len);
    free(bun);
    fclose(f);
    if (!loaded || !check_panels(&d)) {
        fputs("door-anim-test: FAIL\n", stderr);
        return 1;
    }
    puts("door-anim-test: PASS");
    return 0;
}

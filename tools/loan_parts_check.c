/* CPU assembly check against the installed retail assets. */
#include "car_mod.h"
#include "preset_car.h"
#include <assert.h>
int main(int argc, char **argv) {
    if (argc != 2) return 77;
    PresetCar pc;
    if (!pc_load(argv[1], "DDAY_PLAYER_CAR", &pc)) return 1;
    N2CarConfig cfg = pc.cfg;
    cfg.body_kit--;
    cfg.widebody = pc.widebody + 1;
    cfg.parts[N2_PART_SPOILER] = 1000 + cfg.spoiler_style - 101;
    cfg.spoiler_style = 0;
    char path[1024];
    snprintf(path, sizeof path, "%s/CARS/350Z/GEOMETRY.BIN", argv[1]);
    long len = 0; unsigned char *data = n2_read_file(path, &len);
    N2Scene scene = {0};
    int ok = data && n2_load_car(data, len, &scene, NULL, 0, &cfg) > 0 &&
             n2_mod_assemble(argv[1], data, len, &cfg, &scene);
    float socket[16];
    int left = data ? n2_car_socket(data, len, &scene, 0xbcf8a18bu, socket) : 0;
    int right = data ? n2_car_socket(data, len, &scene, 0xbd7cf15eu, socket) : 0;
    int exhaust = 0;
    for (int i = 0; i < scene.count; i++) exhaust += scene.meshes[i].car_part == N2_PART_EXHAUST + 1;
    ok = ok && left == 1 && right == 1 && exhaust >= 2 && !strcmp(pc.rim_brand, "RACINGHART") && pc.rim_style == 7;
    n2_free_scene(&scene); free(data);
    snprintf(path, sizeof path, "%s/CARS/WHEELS/GEOMETRY_%s.BIN", argv[1], pc.rim_brand);
    data = n2_read_file(path, &len);
    long tlen = 0; char texpath[1024];
    snprintf(texpath, sizeof texpath, "%s/CARS/WHEELS/TEXTURES.BIN", argv[1]);
    unsigned char *tex = n2_read_file(texpath, &tlen);
    uint32_t keys[512]; int nk = tex ? n2_car_tex_keys(tex, tlen, keys, 512) : 0;
    scene = (N2Scene){0};
    ok = ok && data && tex && n2_mod_rim_scene(data, len, tex, tlen, keys, nk, pc.rim_style, &scene);
    n2_free_scene(&scene); free(data); free(tex);
    printf("loan_parts_check: %s (exhaust meshes %d)\n", ok ? "PASS" : "FAIL", exhaust);
    return !ok;
}

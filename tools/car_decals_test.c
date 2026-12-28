#include "car_decals.h"
#include "decal_layout.h"
#include <dirent.h>
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

static uint32_t hash_name(const char *s) {
    uint32_t h = 0xffffffffu;
    for (; *s; s++) h = h * 33u + (unsigned char)*s;
    return h;
}

int main(void) {
    const char *root = getenv("OPENUG2_DATA");
    if (!root || !*root) root = getenv("DATA");
    CHECK(root && *root);
    static CareerData career;
    CHECK(cd_load(&career,root));
    char path[1024]; long texture_length = 0;
    snprintf(path, sizeof path, "%s/CARS/TEXTURES.BIN", root);
    unsigned char *texture_data = n2_read_file(path, &texture_length);
    CHECK(texture_data && texture_length > 0);
    const uint32_t rect = 0x10fd70deu, wide = 0x11003fd9u;
    N2Tex check = {0};
    CHECK(n2_load_car_tex_by_key(texture_data, texture_length, rect, &check));
    free(check.rgb); free(check.alpha); free(check.dxt);
    snprintf(path, sizeof path, "%s/CARS", root);
    DIR *dirs = opendir(path); CHECK(dirs);
    int cars = 0, before = 0, after = 0, triangles = 0, missing_checked = 0, layouts = 0;
    struct dirent *entry;
    static const char *const names[7] = {"HOOD_RECT_SMALL", "FRONT_WINDOW_WIDE_MEDIUM",
        "REAR_WINDOW_WIDE_MEDIUM", "LEFT_DOOR_RECT_MEDIUM", "RIGHT_DOOR_RECT_MEDIUM",
        "LEFT_QUARTER_RECT_SMALL", "RIGHT_QUARTER_RECT_SMALL"};
    while ((entry = readdir(dirs))) {
        char geometry_path[1024];
        if (snprintf(geometry_path, sizeof geometry_path, "%s/CARS/%s/GEOMETRY.BIN", root, entry->d_name) >= (int)sizeof geometry_path) continue;
        long length = 0; unsigned char *geometry = n2_read_file(geometry_path, &length);
        if (!geometry) continue;
        uint32_t models[7], textures[56], colours[56] = {0};
        for (int z = 0; z < 7; z++) {
            char name[384]; snprintf(name, sizeof name, "%s_DECAL_%s_A", entry->d_name, names[z]);
            models[z] = hash_name(name);
            for (int j = 0; j < 8; j++) textures[z * 8 + j] = z == 1 || z == 2 ? wide : rect;
        }
        CarDecalBuild build = {0};
        CHECK(car_decals_build(&build, geometry, length, texture_data, texture_length, models, textures, colours));
        if (build.scene.count) {
            CHECK(build.scene.count <= 7 && build.before_meshes >= build.scene.count);
            int ntri = 0;
            for (int i = 0; i < build.scene.count; i++) {
                const N2Mesh *m = &build.scene.meshes[i];
                CHECK(m->texkey == CAR_DECAL_ATLAS_KEY && m->verts && m->idx && m->nidx % 3 == 0);
                for (int v = 0; v < m->nverts; v++) CHECK(m->verts[v * 5 + 3] >= 0 && m->verts[v * 5 + 3] <= 1 && m->verts[v * 5 + 4] >= 0 && m->verts[v * 5 + 4] <= 1);
                ntri += m->nidx / 3;
            }
            CHECK(ntri == build.before_triangles && build.atlas.rgb && build.atlas.alpha);
            cars++; before += build.before_meshes; after += build.scene.count; triangles += ntri;
            if (!missing_checked) {
                CarDecalBuild missing = {0};
                uint32_t absent[56];
                for (int i = 0; i < 56; i++) absent[i] = 0x7fffffffu;
                CHECK(car_decals_build(&missing, geometry, length, texture_data, texture_length, models, absent, colours));
                CHECK(!missing.scene.count && !missing.atlas.rgb);
                car_decals_free(&missing);
                missing_checked = 1;
            }
        }
        car_decals_free(&build);
        memset(models, 0, sizeof models);
        CHECK(car_decals_build(&build, geometry, length, texture_data, texture_length, models, textures, colours));
        CHECK(build.scene.count == 0 && !build.atlas.rgb); car_decals_free(&build);
        DecalCatalog catalog;
        CHECK(decal_catalog_parse(&career,geometry,length,&catalog));
        for(int i=0;i<catalog.count;i++) {
            const DecalLayout *layout=&catalog.entries[i];
            memset(models,0,sizeof models);memset(textures,0,sizeof textures);
            models[layout->zone]=layout->model;
            for(unsigned j=0;j<8;j++)if(layout->slot_mask&(1u<<j))
                textures[layout->zone*8+j]=layout->zone==1 || layout->zone==2?wide:rect;
            CHECK(car_decals_build(&build,geometry,length,texture_data,texture_length,models,textures,colours));
            CHECK(build.scene.count==1 && build.before_triangles==build.scene.meshes[0].nidx/3);
            car_decals_free(&build);layouts++;
        }
        free(geometry);
    }
    closedir(dirs); free(texture_data);
    CHECK(cars > 0 && before >= after && triangles > 0 && missing_checked);
    uint32_t models[7] = {1}, textures[56] = {1}, colours[56] = {0};
    CarDecalBuild empty = {0};
    CHECK(car_decals_build(&empty, NULL, 0, NULL, 0, models, textures, colours));
    CHECK(!empty.scene.count && !empty.atlas.rgb);
    car_decals_free(&empty);
    puts("missing input, model, and texture: pass");
    printf("cars=%d meshes=%d -> %d triangles=%d -> %d\n", cars, before, after, triangles, triangles);
    printf("authored layout atlas resolution: %d layouts passed\n",layouts);
    return 0;
}

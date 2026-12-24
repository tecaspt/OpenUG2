/* Retail shop and crib rooms. The data checks need OPENUG2_DATA; the load and
 * free cycles also need a GL context (offscreen or xvfb). */
#define GL_GLEXT_PROTOTYPES
#include "rhi_gl.h"
#include <SDL2/SDL_opengl.h>
#include <assert.h>
#include <malloc.h>
#include <stdio.h>
#include "../src/fe_showroom.c"

static const char *const rooms[] = {
    "Showroom.BIN", "CarLot01.BIN", "PartsShop01.BIN", "PaintShop01.BIN",
    "PerfShop01.BIN", "AudioShop01.BIN", "Crib01.BIN", "MegaloShop01.BIN"
};
#define NROOMS ((int)(sizeof rooms / sizeof *rooms))

static void check_light_sets(const char *root) {
    ClData data;
    assert(cl_load(&data, root));
    const ClLightSet *missing = cl_find_set(&data, "NO_SUCH_ROOM");
    for (int i = 0; i < NROOMS; i++) {
        char name[32];
        fe_showroom_light_name(rooms[i], name, sizeof name);
        if (cl_find_set(&data, name) == missing) {
            fprintf(stderr, "%s: no light set %s\n", rooms[i], name);
            exit(1);
        }
    }
    cl_free(&data);
}

typedef struct { int textures, buffers, programs; } Handles;
static Handles live_handles(void) {
    Handles h = {0};
    for (GLuint i = 1; i < 20000; i++) {
        h.textures += glIsTexture(i) != 0;
        h.buffers += glIsBuffer(i) != 0;
        h.programs += glIsProgram(i) != 0;
    }
    return h;
}

/* One frame without a car, so the shared full-window targets exist. */
static void draw_room(FeShowroom *room) {
    FeShowroomCamera camera = {0};
    FeShowroomLook look = {0};
    fe_showroom_camera_update(&camera, 0, room->is_lot, 1.0f / 60, (FeShowroomLotInput){0});
    assert(fe_showroom_draw(room, 320, 180, &camera, 1.0f / 60, NULL, NULL, 0, 0, 0,
                            NULL, 0, NULL, NULL, 0, 1, NULL, NULL, NULL, 0,
                            (RhiTexture){0}, (RhiTexture){0}, (RhiTexture){0}, 0, NULL, 0, 0,
                            1, 0, NULL, NULL, 0, (RhiTexture){0}, 0, &look));
}

/* The disc's x axis must be the car's own x axis, and its centre must stay. */
static void check_disc(void) {
    static const float center[3] = {0, 5.4f, .2f}, up[3] = {0, 0, 1};
    for (int i = 0; i < 2; i++) {
        float yaw = fe_showroom_car_yaw(i, 47.0f), disc[16], car[16];
        fe_showroom_disc_matrix(center, yaw, disc);
        mat_car(center, yaw * 3.14159265358979323846f / 180.0f, up, 0.f, car);
        for (int a = 0; a < 3; a++) {
            assert(fabsf(disc[a] - car[a]) < 1e-5f);
            float moved = disc[a] * center[0] + disc[4 + a] * center[1] +
                          disc[8 + a] * center[2] + disc[12 + a];
            assert(fabsf(moved - center[a]) < 1e-5f);
        }
    }
}

/* Where a turntable's own centre stands. */
static void place_centre(float seconds, int place, float out[2]) {
    static const float center[3] = {0, 5.4f, .2f};
    float disc[16], placed[16];
    fe_showroom_disc_matrix(center, 47, disc);
    fe_showroom_place_matrix(seconds, place, disc, placed);
    for (int a = 0; a < 2; a++)
        out[a] = placed[a] * center[0] + placed[4 + a] * center[1] + placed[8 + a] * center[2] + placed[12 + a];
}

/* The turntable makes the same way as the car on it; the one before leaves. */
static void check_arrival(void) {
    for (int i = 0; i <= 5; i++) {
        float at[2], offset[2];
        place_centre(.1f * i, 0, at);
        fe_showroom_arrival(.1f * i, 5.4f, offset);
        assert(fabsf(at[0] - offset[0]) < 1e-4f && fabsf(at[1] - 5.4f - offset[1]) < 1e-4f);
    }
    float at[2];
    place_centre(0, 2, at);
    assert(fabsf(at[0]) < 1e-4f && fabsf(at[1] - 5.4f) < 1e-4f);
}

/* The rooms stand as modelled: the walls of every shop reach the floor's edges. */
static void check_rooms_stand(const char *root) {
    for (int i = 2; i < NROOMS - 1; i++) {
        FeShowroom *room = fe_showroom_load_platform(root, rooms[i]);
        assert(room);
        float wide[2] = {0};
        for (int m = 0; m < room->scene.count; m++) {
            const N2Mesh *mesh = &room->scene.meshes[m];
            const int floor = !strcmp(mesh->sname, "BACKDROP_FLOOR");
            if (!floor && strcmp(mesh->sname, "BACKDROP")) continue;
            for (int v = 0; v < mesh->nidx; v++)
                wide[floor] = fmaxf(wide[floor], mesh->verts[(size_t)mesh->idx[v] * 5]);
        }
        if (wide[0] < .9f * wide[1]) {
            fprintf(stderr, "%s: walls %.1f, floor %.1f\n", rooms[i], wide[0], wide[1]);
            exit(1);
        }
        fe_showroom_free(room);
    }
}

static void check_cycles(const char *root) {
    FeShowroom *showroom = fe_showroom_load(root);
    assert(showroom);
    draw_room(showroom);
    for (int i = 1; i < NROOMS; i++) {
        FeShowroomSlot slot = {0};
        Handles before = {0};
        size_t bytes = 0;
        /* The first two cycles warm the driver and the path cache. */
        for (int pass = 0; pass < 22; pass++) {
            FeShowroom *room = fe_showroom_slot_set(&slot, root, rooms[i]);
            assert(room);
            assert(fe_showroom_slot_set(&slot, root, rooms[i]) == room);
            draw_room(room);
            assert(!fe_showroom_slot_set(&slot, root, NULL));
            draw_room(showroom);
            glFinish();
            if (pass == 1) {
                before = live_handles();
                bytes = mallinfo2().uordblks;
            }
        }
        Handles after = live_handles();
        long long grown = (long long)mallinfo2().uordblks - (long long)bytes;
        fprintf(stderr, "%s: textures %d->%d buffers %d->%d programs %d->%d heap %+lld bytes\n",
                rooms[i], before.textures, after.textures, before.buffers, after.buffers,
                before.programs, after.programs, grown);
        assert(after.textures == before.textures && after.buffers == before.buffers &&
               after.programs == before.programs);
        assert(grown < 512 * 1024);   /* 20 leaked rooms would be tens of MB */
    }
    /* A missing file leaves the slot empty, so the caller keeps its old view. */
    FeShowroomSlot slot = {0};
    assert(!fe_showroom_slot_set(&slot, root, "NoSuchRoom.BIN"));
    assert(!fe_showroom_slot_set(&slot, root, "NoSuchRoom.BIN"));
    assert(!fe_showroom_slot_set(&slot, root, NULL));
    draw_room(showroom);
    fe_showroom_free(showroom);
}

int main(void) {
    char name[32];
    fe_showroom_light_name("CarLot01.BIN", name, sizeof name);
    assert(!strcmp(name, "CARLOT01"));
    const char *root = getenv("OPENUG2_DATA");
    if (!root) {
        puts("fe_shoproom_test: OPENUG2_DATA not set, data checks skipped");
        return 0;
    }
    check_disc();
    check_arrival();
    check_light_sets(root);
    assert(SDL_Init(SDL_INIT_VIDEO) == 0);
    SDL_Window *window = SDL_CreateWindow("shoproom", 0, 0, 320, 180,
                                          SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    assert(window);
    SDL_GLContext context = SDL_GL_CreateContext(window);
    assert(context);
    assert(rhi_device_create(&(RhiDeviceDesc){RHI_BACKEND_DEFAULT, 0, window}) == RHI_OK);
    check_rooms_stand(root);
    check_cycles(root);
    rhi_device_destroy();
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    puts("fe_shoproom_test: ok");
    return 0;
}

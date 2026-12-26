/* Retail shop and crib rooms. The data checks need OPENUG2_DATA; the load and
 * free cycles also need a GL context (offscreen or xvfb). */
#define GL_GLEXT_PROTOTYPES
#include "rhi_gl.h"
#include <SDL2/SDL_opengl.h>
#include <assert.h>
#include <stdio.h>
#ifdef __GLIBC__
#include <malloc.h>
#endif
#include "fe_alloc_tracker.h"
#include "../src/fe_showroom.h"
static int tracked_reads,tracked_decodes;
static unsigned char *tracked_read(const char *path,long *len) {
    tracked_reads++;return n2_read_file(path,len);
}
static int tracked_decode(const unsigned char *data,long len,N2Tpk tpk,uint32_t key,N2Tex *tex) {
    tracked_decodes++;return n2_tpk_decode(data,len,tpk,key,tex);
}
#define n2_read_file tracked_read
#define n2_tpk_decode tracked_decode
#include "../src/fe_showroom.c"
#undef n2_read_file
#undef n2_tpk_decode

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
        FeAllocSnapshot allocations = {0};
#ifdef __GLIBC__
        size_t process_heap = 0;
#endif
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
                allocations = fe_alloc_snapshot();
#ifdef __GLIBC__
                process_heap = mallinfo2().uordblks;
#endif
            }
        }
        Handles after = live_handles();
        FeAllocSnapshot after_alloc = fe_alloc_snapshot();
        long long grown = (long long)after_alloc.bytes - (long long)allocations.bytes;
        fprintf(stderr, "%s: textures %d->%d buffers %d->%d programs %d->%d project allocations %+lld bytes, blocks %zu->%zu, untracked frees %zu->%zu\n",
                rooms[i], before.textures, after.textures, before.buffers, after.buffers,
                before.programs, after.programs, grown, allocations.blocks, after_alloc.blocks,
                allocations.unknown_frees, after_alloc.unknown_frees);
#ifdef __GLIBC__
        fprintf(stderr, "  process heap (diagnostic): %+lld bytes\n",
                (long long)mallinfo2().uordblks - (long long)process_heap);
#endif
        assert(after.textures == before.textures && after.buffers == before.buffers &&
               after.programs == before.programs);
        assert(after_alloc.bytes == allocations.bytes && after_alloc.blocks == allocations.blocks);
        assert(after_alloc.unknown_frees == allocations.unknown_frees);
    }
    /* A missing file leaves the slot empty, so the caller keeps its old view. */
    FeShowroomSlot slot = {0};
    assert(!fe_showroom_slot_set(&slot, root, "NoSuchRoom.BIN"));
    assert(!fe_showroom_slot_set(&slot, root, "NoSuchRoom.BIN"));
    assert(!fe_showroom_slot_set(&slot, root, NULL));
    draw_room(showroom);
    fe_showroom_free(showroom);
}

typedef struct {
    const char *root, *file;
    FeShowroomPrepared *prepared;
} PrepareCheck;

static int prepare_without_gl(void *data) {
    PrepareCheck *check=data;
    assert(SDL_GL_GetCurrentContext()==NULL);
    check->prepared=fe_showroom_prepare_platform(check->root,check->file);
    return 0;
}

static void check_prepared(const char *root) {
    for(int i=0;i<NROOMS;i++) {
        PrepareCheck check={root,rooms[i],NULL};
        SDL_Thread *thread=SDL_CreateThread(prepare_without_gl,"room-prepare",&check);
        assert(thread);SDL_WaitThread(thread,NULL);
        FeShowroomPrepared *p=check.prepared;
        assert(p && p->room && p->room->scene.count>0);
        int reads=tracked_reads,decodes=tracked_decodes;
        FeShowroom *room=fe_showroom_finish_platform(p);
        assert(room && tracked_reads==reads && tracked_decodes==decodes);
        fe_showroom_free(room);
        p=fe_showroom_prepare_platform(root,rooms[i]);
        assert(p);fe_showroom_prepared_free(p);
        Handles before=live_handles();
        p=fe_showroom_prepare_platform(root,rooms[i]);assert(p);
        int steps=p->room->scene.count+9;
        for(int step=0;step<steps;step++) {
            FeShowroom *incomplete=NULL;
            assert(fe_showroom_finish_step(&p,&incomplete)==0 && !incomplete);
        }
        fe_showroom_finish_cancel(p);
        Handles after=live_handles();
        assert(before.textures==after.textures && before.buffers==after.buffers &&
               before.programs==after.programs);
    }
    assert(!fe_showroom_prepare_platform(root,"NoSuchRoom.BIN"));
}

static void check_shadow_data(const char *root) {
    static const char *cars[]={"RSX","ECLIPSE","COROLLA"};
    for(size_t i=0;i<sizeof cars/sizeof *cars;i++) {
        char path[1024];long geometry_len=0,textures_len=0;
        snprintf(path,sizeof path,"%s/CARS/%s/GEOMETRY.BIN",root,cars[i]);
        unsigned char *geometry=n2_read_file(path,&geometry_len);
        snprintf(path,sizeof path,"%s/CARS/%s/TEXTURES.BIN",root,cars[i]);
        unsigned char *textures=n2_read_file(path,&textures_len);
        assert(geometry && textures && geometry_len>0 && textures_len>0);
        CarShadow from_file={0},from_data={0};
        car_shadow_load(&from_file,root,cars[i]);
        car_shadow_load_data(&from_data,cars[i],geometry,geometry_len,textures,textures_len);
        assert(!memcmp(from_file.box,from_data.box,sizeof from_file.box));
        assert(from_file.tex.id && from_data.tex.id);
        GLint old=0,width=0,height=0,other_width=0,other_height=0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&old);
        glBindTexture(GL_TEXTURE_2D,rhi_texture_native_id(from_file.tex));
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&width);
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&height);
        assert(width>0 && height>0);
        size_t bytes=(size_t)width*height*4;
        unsigned char *a=malloc(bytes),*b=malloc(bytes);assert(a && b);
        glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,a);
        glBindTexture(GL_TEXTURE_2D,rhi_texture_native_id(from_data.tex));
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&other_width);
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&other_height);
        assert(width==other_width && height==other_height);
        glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,b);
        assert(!memcmp(a,b,bytes));
        glBindTexture(GL_TEXTURE_2D,(GLuint)old);
        free(a);free(b);free(geometry);free(textures);
        free_car_shadow(&from_file);free_car_shadow(&from_data);
    }
    CarShadow missing={0};
    car_shadow_load_data(&missing,"NO_SUCH_CAR",NULL,0,NULL,0);
    assert(!missing.tex.id && missing.box[0]==0 && missing.box[1]==0);
    free_car_shadow(&missing);
}

int main(void) {
    fe_alloc_self_test();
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
    check_prepared(root);
    check_shadow_data(root);
    check_rooms_stand(root);
    check_cycles(root);
    rhi_device_destroy();
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    puts("fe_shoproom_test: ok");
    return 0;
}

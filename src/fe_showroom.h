#ifndef OPENUG2_FE_SHOWROOM_H
#define OPENUG2_FE_SHOWROOM_H
#include "render.h"
#include "career_data.h"
#include "car_aux_paint.h"
#include <math.h>
#include "nis_anim.h"
#include "shop_view.h"

typedef struct FeShowroom FeShowroom;

#define FE_SHOWROOM_VINYL_LAYERS 4

typedef struct {
    uint32_t artwork, mask;
    int remap;
    unsigned char colors[3][4];
} FeShowroomVinylSlot;

typedef struct {
    const unsigned char *data;
    long len;
    FeShowroomVinylSlot slot[FE_SHOWROOM_VINYL_LAYERS];
} FeShowroomVinyl;

/* Owned by the caller and cleared on a car change. */
typedef struct {
    RhiTexture texture;
    uint32_t key;
    FeShowroomVinyl vinyl;
    int attempted;
} FeShowroomPaintAtlas;

RhiTexture fe_showroom_build_paint_atlas(const CdPaint *paint, const char *car,
                                        const unsigned char *data, long len, float anisotropy);
RhiTexture fe_showroom_select_paint_atlas(FeShowroomPaintAtlas *cache,
                                         const CdPaint *paint, const CdPaint *stock,
                                         RhiTexture stock_atlas, RhiTexture decal,
                                         FeShowroomVinyl vinyl,
                                         const char *car, const unsigned char *data,
                                         long len, float anisotropy);

typedef struct {
    float eye[3], target[3], fov;
    float projection_mix;
} FeShowroomPose;

typedef struct {
    FeShowroomPose current, start, end;
    float elapsed, duration;
    float lot_yaw, lot_steer;
    float yaw_start, yaw_arc, steer_start, steer_target;
    float yaw_elapsed, yaw_duration;
    double idle_seconds;
    unsigned step_ticks;
    float step_clock_remainder;
    unsigned idle_row;
    int initialized, suv, lot, idle_armed, wheel_active;
    int shop, part;   /* in a shop room or the garage; key of the part view, 0 for the whole car */
    float arrival;    /* seconds since the car came into the shop */
} FeShowroomCamera;

/* GarageMain uses half the mouse delta (0x4a5e16), integrates at 60
 * degrees/s per input unit (0x4d8a60), and wraps at 360 (0x4d8b2a). */
static inline float fe_showroom_spin_yaw(float yaw, int mouse_dx, float frame_seconds) {
    yaw += 30.0f * mouse_dx * frame_seconds;
    /* 0x4d8b2a–0x4d8b6e performs at most one correction in each direction. */
    if (yaw >= 360.0f) yaw -= 360.0f;
    if (yaw < 0.0f) yaw += 360.0f;
    return yaw;
}

/* 0x4455d0 treats vectors within .001 on every axis as equal. */
static inline float fe_showroom_vector_distance(const float a[3], const float b[3]) {
    float x = b[0] - a[0], y = b[1] - a[1], z = b[2] - a[2];
    if (fabsf(x) <= .001f && fabsf(y) <= .001f && fabsf(z) <= .001f) return 0;
    return sqrtf(x*x + y*y + z*z);
}

/* Mover +0x150: 0x4532cb caps the move into a part view (0x787118), 0x45332f
 * and 0x44cd72 every other one (0x787114). */
#define FE_SHOWROOM_PART_CAP .3f
#define FE_SHOWROOM_MOVE_CAP 2.5f

/* 0x44d190 takes the max of the requested time and the travel terms.
 * The two unused scalar channels have the same rate as FOV. */
static inline float fe_showroom_duration(float requested, float angular_delta,
                                         float eye_distance, float target_distance, float frame_seconds,
                                         float cap) {
    float move = fabsf(requested);
    /* 0x44d1e0 divides nonzero scalar travel by the frame delta, while
     * 0x4455f4 rejects vector travel at zero speed. The scalar infinity
     * is capped at 0x44d361–0x44d374. */
    if (frame_seconds == 0 && angular_delta != 0) return cap;
    if (frame_seconds > 0) {
        move = fmaxf(move, fabsf(angular_delta) / (50.0f * frame_seconds));
        move = fmaxf(move, fmaxf(eye_distance, target_distance) / (2.2f * frame_seconds));
    }
    return fminf(cap, .0055f * move);
}

static inline float fe_showroom_ease(float elapsed, float duration) {
    if (duration <= 0 || elapsed >= duration) return 1;
    if (elapsed <= 0) return 0;
    return .5f * (1.0f - cosf(3.14159265358979323846f * elapsed / duration));
}

/* The short way round, the decreasing one when both are equal (0x4a5c76-0x4a5d3a,
 * 0x4c1de6-0x4c1ea4). */
static inline float fe_showroom_yaw_arc(float from, float to) {
    return to - from - 360.0f * floorf((to - from + 180.0f) / 360.0f);
}

/* Offset of an arriving car from the turntable. GarageMain keeps three places
 * 120 degrees apart round the room's origin (0x7f45ac) and turns them by 120
 * degrees (0x78af80) in half a second at a steady rate (0x4d861f, 0x4d85c2), so
 * the car swings in from the right. Its own yaw does not take part. */
#define FE_SHOWROOM_ARRIVAL .5f
static inline float fe_showroom_arrival_left(float seconds) {
    return seconds >= FE_SHOWROOM_ARRIVAL ? 0 :
           (1.0f - seconds / FE_SHOWROOM_ARRIVAL) * (2.0f * 3.14159265358979323846f / 3.0f);
}
static inline void fe_showroom_arrival(float seconds, float radius, float offset[2]) {
    const float left = fe_showroom_arrival_left(seconds);
    offset[0] = radius * sinf(left);
    offset[1] = radius * (cosf(left) - 1.0f);
}

typedef struct {
    int middle_held, middle_dx, middle_dy;
    int wheel_delta, dialog_open;
    /* 0x4a56b5–0x4a56cd supplies signed vertical orbit to the mover. */
    int orbit_active;
    float orbit_vertical;
    /* TODO(0x4a5660–0x4a5740, 0x579410–0x579490): identify retail
     * device bindings for the in/out channel and its global enable byte. */
    int zoom_gate;
    float zoom_input;
} FeShowroomLotInput;

union SDL_Event;
void fe_showroom_lot_mouse_event(FeShowroomLotInput *input, const union SDL_Event *event);

void fe_showroom_camera_update_sim(FeShowroomCamera *camera, int suv, int lot, float frame_seconds,
                                   float simulation_seconds, FeShowroomLotInput input);
static inline void fe_showroom_camera_update(FeShowroomCamera *camera, int suv, int lot, float frame_seconds,
                                             FeShowroomLotInput input) {
    fe_showroom_camera_update_sim(camera, suv, lot, frame_seconds, frame_seconds, input);
}
/* The same camera in a shop room or the garage. `part` names the open part view
 * and `view` is its framing, read only when `part` changes; 0 is the whole car.
 * `steer` is the whole-car record's front steer. */
void fe_showroom_camera_update_shop(FeShowroomCamera *camera, int suv, float steer, int part,
                                    const ShopView *view, float frame_seconds, FeShowroomLotInput input);
/* The whole-car view of a class as a shop view, stock yaw and steer included. */
ShopView fe_showroom_whole_view(int suv);
int fe_showroom_camera_class(const unsigned char *data, long length, const char *car);

/* Retail keys a room's light set by its file name without extension, upper
 * case (0x4eae2e-0x4eae82). */
static inline void fe_showroom_light_name(const char *file, char *out, size_t cap) {
    size_t i = 0;
    for (; file[i] && file[i] != '.' && i + 1 < cap; i++)
        out[i] = (char)(file[i] >= 'a' && file[i] <= 'z' ? file[i] - 32 : file[i]);
    out[i] = 0;
}

/* The parked car's yaw in degrees: the lot and the shops turn it, every other
 * room holds the stock angle. */
static inline float fe_showroom_car_yaw(int turns, float yaw) {
    return turns ? yaw : 305.772888f;
}

/* DISC01 turns with the car about its own centre (0x4a74ef-0x4a7520). */
static inline void fe_showroom_disc_matrix(const float center[3], float yaw_degrees, float out[16]) {
    float to[16], turn[16], from[16], turned[16];
    mat_trans(center[0], center[1], center[2], to);
    mat_rotz(yaw_degrees * 3.14159265358979323846f / 180.0f, turn);
    mat_trans(-center[0], -center[1], -center[2], from);
    mat_mul(to, turn, turned);
    mat_mul(turned, from, out);
}

/* The turntable of place 0, 1 or 2 during an arrival: `disc` turned about the
 * room's origin with its place (0x4a75a1, 0x8363f0). */
static inline void fe_showroom_place_matrix(float seconds, int place, const float disc[16], float out[16]) {
    float swing[16];
    mat_rotz(-fe_showroom_arrival_left(seconds) - place * (2.0f * 3.14159265358979323846f / 3.0f), swing);
    mat_mul(swing, disc, out);
}

FeShowroom *fe_showroom_load(const char *root);
/* The part views in the user's own speed2.exe, or in shop_views.bin beside it
 * (tools/shop_views_extract.py) where the disc's protection covers them. */
int fe_showroom_load_views(const char *root, ShopViews *out);
/* Height of the body origin of the car last drawn. */
float fe_showroom_car_height(const FeShowroom *room);
typedef struct FeShowroomPrepared FeShowroomPrepared;
/* Preparation and synchronous loads must not overlap another showroom preparation. */
FeShowroomPrepared *fe_showroom_prepare_platform(const char *root, const char *file);
/* Finishing runs on the render thread. Step consumes on completion/failure;
 * cancellation of a partially finished object must use finish_cancel. */
int fe_showroom_finish_step(FeShowroomPrepared **prepared,FeShowroom **room);
void fe_showroom_finish_cancel(FeShowroomPrepared *prepared);
/* Finish consumes the prepared object and must run on the render thread. */
FeShowroom *fe_showroom_finish_platform(FeShowroomPrepared *prepared);
void fe_showroom_prepared_free(FeShowroomPrepared *prepared);
FeShowroom *fe_showroom_load_platform(const char *root, const char *file);
void fe_showroom_free(FeShowroom *room);
/* The one shop, crib or lot room: loaded on entry, freed on exit. */
typedef struct { FeShowroom *room; char file[32]; } FeShowroomSlot;
FeShowroom *fe_showroom_slot_set(FeShowroomSlot *slot, const char *root, const char *file /* NULL frees */);
typedef struct {
    uint32_t glass, neon_floor;
    CdNeonColour neon[4];
    int neon_enabled, cabin_frame, widebody;
    int bulb_preview, hydraulics;
    float suspension[2];
    uint8_t bulb_rgb[3];
    int split_hood;
    const char *modes;       /* authored draw mode of each car texture (N2_DRAW_*) */
    int floor_reflections;   /* road reflection level 2 and up */
    const char *car_name;
    int fitted_valid;
    float wheel_brake;   /* brake origin outward of the wheel centre */
    float fitted_radius[4], fitted_mount_z[4];
    unsigned moving_panels;
    float trunk_open; /* sampled trunk animation progress, from zero to one */
    float panel[CAR_PANEL_COUNT][16];
    const N2Scene *decal_scene;
    const unsigned char *neon_car_textures;
    long neon_car_texture_length;
    const CdPaint *part[N2_PART_COUNT];
    const CdPaint *rim, *spinner_paint, *mirror_paint;
    CarAuxPaint aux;
    RhiTexture spinner_texture;
    int spinner_first, spinner_mode;
    float *spinner_degrees;  /* shared by the room and its reflected car pass */
    int spinner_hold;
    const GpuMesh *decals;
    int ndecal, ntextures;
    const uint32_t *decal_keys;
    const RhiTexture *decal_textures;
} FeShowroomLook;

int fe_showroom_draw(FeShowroom *room, int width, int height,
                     const FeShowroomCamera *camera, float frame_seconds,
                     const N2Scene *car, const GpuMesh *gpu, int stock_wheel, int stock_rsx_preview,
                     int eclipse_preview,
                     const float wheel[4][16], float wheel_ride, const float bounds[6], const float paint[3],
                     uint32_t paint_material /* light-material hash of the body paint; 0 = DEFAULT */,
                     float paint_alpha /* selected paint GLOSS / 255, or 1 for an override */,
                     const uint32_t *keys, const RhiTexture *textures, const char *alpha,
                     int ntextures, RhiTexture paint_atlas, RhiTexture vinyl, RhiTexture restore_environment, int headlights_on,
                     const unsigned char *geometry, long geometry_length, int headlight_flares,
                     int light_glow, int reflections,
                     const N2Scene *rims, const GpuMesh *rim_gpu, int rim_count,
                     RhiTexture rim_texture, int rim_mode, const FeShowroomLook *look);
#endif

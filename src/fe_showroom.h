#ifndef OPENUG2_FE_SHOWROOM_H
#define OPENUG2_FE_SHOWROOM_H
#include "render.h"
#include "career_data.h"
#include <math.h>
#include "nis_anim.h"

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

/* 0x44d190 takes the max of the requested time and the travel terms.
 * The two unused scalar channels have the same rate as FOV. */
static inline float fe_showroom_duration(float requested, float angular_delta,
                                         float eye_distance, float target_distance, float frame_seconds) {
    float move = fabsf(requested);
    /* 0x44d1e0 divides nonzero scalar travel by the frame delta, while
     * 0x4455f4 rejects vector travel at zero speed. The scalar infinity
     * is capped at 0x44d361–0x44d374. */
    if (frame_seconds == 0 && angular_delta != 0) return 2.5f;
    if (frame_seconds > 0) {
        move = fmaxf(move, fabsf(angular_delta) / (50.0f * frame_seconds));
        move = fmaxf(move, fmaxf(eye_distance, target_distance) / (2.2f * frame_seconds));
    }
    return fminf(2.5f, .0055f * move);
}

static inline float fe_showroom_ease(float elapsed, float duration) {
    if (duration <= 0 || elapsed >= duration) return 1;
    if (elapsed <= 0) return 0;
    return .5f * (1.0f - cosf(3.14159265358979323846f * elapsed / duration));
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
int fe_showroom_camera_class(const unsigned char *data, long length, const char *car);

/* Retail keys a room's light set by its file name without extension, upper
 * case (0x4eae2e-0x4eae82). */
static inline void fe_showroom_light_name(const char *file, char *out, size_t cap) {
    size_t i = 0;
    for (; file[i] && file[i] != '.' && i + 1 < cap; i++)
        out[i] = (char)(file[i] >= 'a' && file[i] <= 'z' ? file[i] - 32 : file[i]);
    out[i] = 0;
}

/* The parked car's yaw in degrees: the lot spins it, every other room holds
 * the stock angle. */
static inline float fe_showroom_car_yaw(int lot, float lot_yaw) {
    return lot ? lot_yaw : 305.772888f;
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

FeShowroom *fe_showroom_load(const char *root);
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
    const char *car_name;
    unsigned moving_panels;
    float panel[CAR_PANEL_COUNT][16];
    const N2Scene *decal_scene;
    const unsigned char *neon_car_textures;
    long neon_car_texture_length;
    const CdPaint *part[N2_PART_COUNT];
    const CdPaint *rim, *spinner_paint, *mirror_paint;
    RhiTexture spinner_texture;
    int spinner_first, spinner_mode;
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

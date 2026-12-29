#ifndef NIS_FLYOVER_H
#define NIS_FLYOVER_H
#include <stddef.h>
#include <math.h>

#define NIS_FLYOVER_TICKS 600
#define NIS_FLYOVER_MAX_KEYS 127

typedef struct { float center, extent; } NisFocus;
typedef struct { float eye[3], look[3], fov; NisFocus focus; } NisFlyoverPose;
typedef struct {
    float time, tangent[2], eye[2][3], look[2][3], lens[2];
    unsigned char eye_curve, look_curve, eye_space, look_space;
    float near_clip[2];
    float focus_distance[2];
    unsigned char aperture[2];
} NisFlyoverKey;

/* Sample the lens focus interval at the same normalized time as the pose. */
static inline NisFocus nis_key_focus(const NisFlyoverKey *key, float u, float fov) {
    NisFocus focus = {0};
    if (!key || !isfinite(u) || !isfinite(fov) || fov <= 0.0f || fov >= 3.14159265f)
        return focus;
    float t = u*u*(3.0f - 2.0f*u);
    float aperture = key->aperture[0] + t*(key->aperture[1] - key->aperture[0]);
    if (aperture >= 37.0f) return focus;
    float distance = key->focus_distance[0] + t*(key->focus_distance[1] - key->focus_distance[0]);
    if (!isfinite(distance)) return focus;
    int index = (int)(aperture + 0.5f);
    if (index < 0) index = 0;
    if (index > 36) index = 36;
    float d = 1000.0f * fmaxf(distance, 0.01f);
    float f = 15.96f / tanf(fov * 0.5f);
    float n = exp2f(index / 6.0f);
    float h = f*f / (0.03f*n) + f;
    float q = (h-f)*d;
    float near = 0.001f*q/(h+d-2.0f*f);
    float far = h-d > 0.00001f ? 0.001f*q/(h-d) : 100000.0f;
    if (!isfinite(near) || !isfinite(far) || near < 0.0f || far < near) return focus;
    focus.center = 0.5f*(far+near);
    focus.extent = far-near;
    if (!isfinite(focus.center) || !isfinite(focus.extent)) return (NisFocus){0};
    return focus;
}
typedef struct {
    NisFlyoverKey keys[NIS_FLYOVER_MAX_KEYS];
    int count, ticks;
    int local;      /* keys are in space 3: relative to the scene anchor (shop scenes), not world space 1 */
} NisFlyoverTrack;
/* Scene anchor for space-3 tracks: world position and heading (radians, CCW about +Z). */
typedef struct { float pos[3], yaw; } NisAnchor;

/* Returns zero for missing, unsupported or malformed data. */
int nis_flyover_load(NisFlyoverTrack *track, const unsigned char *camera, size_t camera_size,
                     const unsigned char *scene, size_t scene_size);
/* Same for a named scene (e.g. "ShopEnter1"): the camera group whose hash is the scene name's
 * (h = h*33 + c, seed ~0) and the scene record of that name in the NIS bundle. Accepts space 1 or 3. */
int nis_scene_camera_load(NisFlyoverTrack *track, const char *scene_name, const unsigned char *camera, size_t camera_size,
                          const unsigned char *scene, size_t scene_size);
/* The same for "Track <track>" (0..9). */
int nis_scene_camera_load_track(NisFlyoverTrack *track, const char *scene_name, const unsigned char *camera,
                                size_t camera_size, const unsigned char *scene, size_t scene_size, int track_no);
/* Samples a track; space-3 keys are rotated by anchor->yaw and offset by anchor->pos (anchor may be NULL for space 1). */
void nis_scene_camera_sample(const NisFlyoverTrack *track, float tick, const NisAnchor *anchor, NisFlyoverPose *out);
/* Scene time to draw, in ticks: the same instant the cars are drawn at, `alpha` of the way between the last two
 * simulation ticks. `tick` is the scene clock before this frame's `steps` are added. Whole ticks alone repeat or
 * skip a pose whenever the display and the 60 Hz simulation drift apart. */
float nis_scene_time(int tick, int steps, float alpha);
int nis_flyover_ticks(const NisFlyoverTrack *track);
void nis_flyover_sample_track(const NisFlyoverTrack *track, float tick,
                              const NisFlyoverPose *end, NisFlyoverPose *out);
/* Sample the optional near plane at the same shot time as the pose. Defaults to 0.1 m. */
float nis_flyover_sample_near(const NisFlyoverTrack *track, float tick);
void nis_flyover_sample(float tick, const NisFlyoverPose *end, NisFlyoverPose *out);
#endif

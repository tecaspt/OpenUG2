#ifndef NIS_FLYOVER_H
#define NIS_FLYOVER_H
#include <stddef.h>

#define NIS_FLYOVER_TICKS 600
#define NIS_FLYOVER_MAX_KEYS 127

typedef struct { float eye[3], look[3], fov; } NisFlyoverPose;
typedef struct {
    float time, tangent[2], eye[2][3], look[2][3], lens[2];
    unsigned char eye_curve, look_curve, eye_space, look_space;
    float near_clip[2];
} NisFlyoverKey;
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

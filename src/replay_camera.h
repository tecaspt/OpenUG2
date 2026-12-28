#ifndef REPLAY_CAMERA_H
#define REPLAY_CAMERA_H
#include <stddef.h>
#include <stdint.h>
#include "nis_flyover.h"

/* Authored replay shots and road geometry are decoded before playback. */
typedef struct {
    NisFlyoverKey curve;
    unsigned char enabled, transition;
} ReplayCameraKey;
typedef struct {
    uint32_t group;
    float duration;
    unsigned count;
    int road;
    ReplayCameraKey *keys;
} ReplayCameraTrack;
typedef struct {
    uint16_t id;
    unsigned count, direction;
    float (*point)[3], *distance, *authored, length, start, end;
} ReplayCameraRoad;
typedef struct {
    ReplayCameraTrack *tracks;
    size_t count;
    ReplayCameraRoad *roads;
    size_t road_count;
} ReplayCameraData;
typedef struct { float pos[3], forward[3], left[3], up[3]; } ReplayCameraTransform;
typedef struct {
    const ReplayCameraTrack *track;
    unsigned key;
    int valid, cut;
    ReplayCameraTransform anchor;
} ReplayCameraSampleState;
typedef struct {
    uint16_t road;
    int reverse;
    uint32_t group;
    float progress, remaining, distance;
} ReplayCameraRoadHit;
/* Append complete camera groups or roads transactionally. */
int replay_camera_read(ReplayCameraData *data, const unsigned char *bytes, size_t size);
int replay_camera_routes_read(ReplayCameraData *data, const unsigned char *bytes, size_t size);
/* Loads authored groups and route geometry at startup. Missing files are tolerated. */
int replay_camera_load(ReplayCameraData *data, const char *root);
void replay_camera_free(ReplayCameraData *data);
/* Find nearest road in 3D. Group and progress follow its authored direction. */
int replay_camera_find_route(const ReplayCameraData *data, const float pos[3], const float direction[3],
                             ReplayCameraRoadHit *hit);
/* Position is normalized to [0,1]. Changing key captures space-2's car transform.
 * Returns zero when the key is disabled. Pass a zero-initialized state at a cut. */
int replay_camera_sample(const ReplayCameraTrack *track, float position, const ReplayCameraTransform *car,
                         ReplayCameraSampleState *state, int mirror, NisFlyoverPose *out);
#endif

#ifndef OPENUG2_CRASH_CAMERA_H
#define OPENUG2_CRASH_CAMERA_H

#include "camera.h"
#include "gps_retail.h"

/* A fixed roadside shot. Distances are in metres. Side is -1 on the
 * left of the stored tangent and +1 on the right. Outputs are unchanged
 * on failure. The caller handles road selection, visibility and ground. */
int crash_camera_eye(const RoadSegment *road, float along, int side, float eye[3]);
int crash_camera_frame(const float eye[3], const float player[3], int side, CamPose *out);

typedef struct {
    RoadSegment road;
    float along, station;
    GpsRetailStep step;
    float adjustment; /* metres right of the directed driving line */
} CrashRoadSample;
typedef struct { size_t first, last, chosen; int side; float eye[3]; } CrashCameraShot;
enum { CRASH_ROAD_CAP = 40 };
typedef struct { CrashRoadSample path[CRASH_ROAD_CAP]; size_t count; } CrashRoadTracker;
enum { CRASH_TRACK_NONE, CRASH_TRACK_KEPT, CRASH_TRACK_NEW };
/* Metres and metres per second. Forward speed is signed in the car's
 * frame. A zero loop length denotes an open course. Reverse describes
 * the event, independent of both gear and the current road direction. */
typedef struct {
    float player[3], velocity[3], forward_mps, race_distance, loop_length;
    int reverse;
} CrashRoadMotion;
/* Absolute speed is in m/s. Forward is the XY part of the unit body
 * vector, including the effect of grade. Returns 0 or 1, or -1 on error. */
int crash_camera_direction(const GpsRetailNetwork *network, GpsRetailStep current,
                           const CrashRoadMotion *motion, float speed_mps, const float forward[2]);
/* Probe sector_hint first. Use -1 at the start or after a rejected sign.
 * The wider search tests stored road bounds in both travel directions.
 * Only a successful search returns 1 and writes the new reference. */
int crash_camera_locate(const GpsRetailNetwork *network, int sector_hint, int direction,
                        const CrashRoadMotion *motion, GpsRetailStep *out);
/* KEEP retains the current approach. RELOCATE discards it and requires
 * a new road search. Only CHANGE writes the new starting reference. */
enum { CRASH_ROAD_KEEP, CRASH_ROAD_RELOCATE, CRASH_ROAD_CHANGE };
int crash_camera_signpost(const GpsRetailNetwork *network, GpsRetailStep current,
                          const CrashRoadMotion *motion, GpsRetailStep *out);

/* Sample the event graph from a known approach point at first_along
 * metres. Smooth complete spans only. Speed sets the forward range.
 * A dead end returns a prefix. */
size_t crash_camera_road(const GpsRetailNetwork *network, GpsRetailStep start,
                         float first_along, float speed_mps,
                         CrashRoadSample path[CRASH_ROAD_CAP]);

/* Retain the nearest sample if the car remains within the road and the
 * path's station range. Half-width is in metres. Output is unchanged on
 * failure. */
int crash_camera_retain(const CrashRoadSample *path, size_t count,
                        const float player[3], float half_width, size_t *first);

/* Zero the tracker before first use or on a change of network. Set snapshot
 * when recording a replay checkpoint before this update. A search returns
 * NEW, reuse returns KEPT and failure returns NONE with an empty list. */
int crash_camera_track(const GpsRetailNetwork *network, CrashRoadTracker *state,
                       const CrashRoadMotion *motion, float speed_mps,
                       const float forward[2], float half_width, int snapshot);

/* Path samples run forward in travel direction. The caller handles ground
 * height and visibility after selection. Output is unchanged on failure. */
int crash_camera_pick(const CrashRoadSample *path, size_t count,
                      const float player[3], const float velocity[3],
                      CrashCameraShot *out);

#endif

#ifndef RACE_ENDING_H
#define RACE_ENDING_H
#include <stddef.h>
#include <stdint.h>
#include "nis_anim.h"
#include "nis_flyover.h"
#include "nis_char.h"
#include "nis_render.h"
#include "speech.h"

#define RACE_ENDING_SCENES 4
#define RACE_ENDING_ROWS 16
#define RACE_ENDING_PATHS 2

typedef struct {
    int scene, track, flags, player_local, player_other;
    NisFlyoverTrack camera;
    int camera_ready;
    Speech *speech;
} RaceEndingRow;
typedef struct {
    int loaded, frames, npath;
    NisCarPath path[RACE_ENDING_PATHS];
    NisEventTrack events;
    NisSceneChars *chars;
    NisRender *render;
} RaceEndingScene;
typedef struct {
    RaceEndingRow row[RACE_ENDING_ROWS];
    int nrow;
    RaceEndingScene scene[RACE_ENDING_SCENES];
    int active, playing, tick, selected_row;
    NisAnchor anchor;
    size_t cpu_bytes, gpu_bytes, peak_estimate_bytes; /* estimates; excludes driver overhead */
} RaceEnding;
typedef struct {
    int network, split, local_player, suv;
    float rear_share;
    size_t available_bytes;
} RaceEndingEligibility;

/* Returns 0 or 1 from the installed car record, -1 if data is unavailable. */
int race_ending_suv(const char *root, const char *car);
/* Offline single-player downhill events use the finish marker without an ending scene. */
int race_ending_marker_only(int event_id);
/* State 7 replaces XY and heading. Wheel placement still needs the old height. */
int race_ending_stop_pose(const NisAnchor *marker, float height, float pos[3], float *heading);
/* Load this region's start or finish marker at race setup. */
int race_ending_anchor(const char *track_root, const char *region, int event_id, int reverse,
                       int point_to_point, NisAnchor *out);
/* Prepare at race setup. All file reads, decoding and renderer allocation happen here.
 * Zero-initialize before first use; destroy before the GL context is closed. */
int race_ending_load(RaceEnding *ending, const char *root, int event_id,
                     const RaceEndingEligibility *eligibility, unsigned random_value);
void race_ending_free(RaceEnding *ending);
/* Parse candidates from the installed common bundle. Exposed for data/logic tests. */
int race_ending_candidates(RaceEnding *ending, const uint8_t *common, size_t size, int event_id);
/* Select a row independently of availability; -1 means no eligible ending. */
int race_ending_select(const RaceEnding *ending, const RaceEndingEligibility *eligibility, unsigned random_value);
/* No file reads or allocation. Returns zero if selected resources or anchor are missing. */
int race_ending_start(RaceEnding *ending, const RaceEndingEligibility *eligibility,
                      unsigned random_value, const NisAnchor *anchor);
/* Stop at the last authored frame; the scene stays active until freed. */
void race_ending_skip(RaceEnding *ending);
/* Advance the playback clock, returning nonzero only while it is playing. */
int race_ending_step(RaceEnding *ending);
int race_ending_car_pose(const RaceEnding *ending, int car, float pos[3], float *heading);
int race_ending_player_path(const RaceEnding *ending, const RaceEndingEligibility *eligibility);
const RaceEndingScene *race_ending_scene(const RaceEnding *ending);
/* Horizontal angle in radians to driving-camera units. Zero selects the fallback projection. */
int race_ending_fov_bau(float angle, int width, int height);
const NisFlyoverTrack *race_ending_camera(const RaceEnding *ending);
/* Transfers ownership to the audio host, or returns NULL. */
Speech *race_ending_take_speech(RaceEnding *ending);
#endif

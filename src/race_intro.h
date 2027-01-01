#ifndef RACE_INTRO_H
#define RACE_INTRO_H
/* Retail race intro ("IntroNisNN"): scene selection, start-line anchor, scripted camera, car paths and the
 * pre-race hold. Formats and sequence: docs/parity/RACE-INTRO.md. Frames are 1/30 s; ticks are 1/60 s. */
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "nis_anim.h"
#include "nis_flyover.h"

#define RACE_INTRO_CARS 6
#define RACE_INTRO_FALLBACK_B 81   /* no scene: 162 ticks = 3 x 0.9 s */

enum { RACE_INTRO_CINEMATIC, RACE_INTRO_COUNTDOWN, RACE_INTRO_GO, RACE_INTRO_DONE };

typedef struct {
    int ready;              /* a scene with all its data was loaded */
    int running;            /* the hold before GO is in progress */
    int scene, track;       /* IntroNis number, camera track */
    int a, b, c;            /* scene record: end, GO, StartCountdown (frames) */
    int cars;               /* declared count at +0x24, which can be less than npath */
    int tick;               /* scene playhead in ticks */
    NisAnchor anchor;       /* start-line marker, set by the host */
    NisFlyoverTrack camera;
    int npath;
    NisCarPath path[RACE_INTRO_CARS];   /* ZPM_Car1..npath; car k+1 stands in grid slot k */
} RaceIntro;

typedef struct {
    unsigned slots;       /* one bit per local human grid slot */
    int primary_slot;     /* one-based */
    int views;            /* local view count */
    int suv_event;
    int hydraulics_level;
    int alternate_masks;
} RaceIntroContext;

/* Select an opening from the first table using the player's one-based grid slot.
 * `seed` selects among eligible rows. Returns zero if there is no candidate. */
int race_intro_select(RaceIntro *ri, const uint8_t *common, size_t size, int event_id, int type, int cars,
                      int slot1, unsigned seed);
/* slots is a bit mask of all human grid slots; players is the local player count. */
int race_intro_select_players(RaceIntro *ri, const uint8_t *common, size_t size, int event_id, int type, int cars,
                              const RaceIntroContext *ctx, unsigned seed);
/* Existing second-table selection, used when an opening cannot be loaded. */
int race_intro_select_fallback(RaceIntro *ri, const uint8_t *common, size_t size, int event_id, int type, int cars,
                               int slot1, unsigned seed);
/* Record 0x37030 of the selected scene: a, b, c and cars. */
int race_intro_timing(RaceIntro *ri, const uint8_t *scene, size_t size);
/* Reads every file of the selected scene from `dataroot` and sets ready. 0 when anything is missing. */
int race_intro_load(RaceIntro *ri, const char *dataroot, int event_id, int type, int cars, int slot1,
                    unsigned seed);
/* opening selects the first table; zero directly selects the existing fallback. */
int race_intro_load_players(RaceIntro *ri, const char *dataroot, int event_id, int type, int cars, int slot1,
                            const RaceIntroContext *ctx, int opening, unsigned seed);
/* Reload a previously selected scene during race preparation. */
int race_intro_reload(RaceIntro *ri, const char *dataroot, int scene, int track);
/* Starts the hold. A restart begins at StartCountdown. Works without a scene (162 ticks). */
void race_intro_start(RaceIntro *ri, int restart);
/* Seeks to StartCountdown; never shortens the countdown itself. */
void race_intro_skip(RaceIntro *ri);
/* Advances one tick. GO is returned once, at tick 2*b. */
int race_intro_step(RaceIntro *ri);
/* Evaluate the live scene after GO. The caller supplies the current scene tick
 * and running travel in metres. A negative result means the actors are gone. */
int race_intro_tail_tick(const RaceIntro *ri, int tick, float speed_mps,
                         float dt, float *travel);
/* 1 while the scripted camera and car paths are in control (tick < 2*c). */
int race_intro_cinematic(const RaceIntro *ri);
/* The crowd may remain on screen after GO. Vehicle and screen cues stop at skip or GO. */
static inline int race_intro_cues_enabled(const RaceIntro *ri, int skipped, int scene_tick) {
    return ri->ready && ri->running && !skipped && scene_tick >= 0;
}
/* World position and heading of path car `car` (0-based) at the current tick; z is the anchor's. */
int race_intro_car_pose(const RaceIntro *ri, int car, float pos[3], float *heading);

/* StartLine or FinishLine record of one event in a TrackPosMarkers file (chunk 0x34146, 8 filler bytes then 48-byte
 * records: +8 name hash, +16 xyz, +32 u16 heading, +36 event id). Header-only so world.c needs no new object. */
static inline uint32_t race_intro_u32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
enum { RACE_LINE_START, RACE_LINE_FINISH };
/* line: RACE_LINE_START or, only in point-to-point events, RACE_LINE_FINISH. */
static inline int race_line_marker(const uint8_t *d, size_t n, int depth, int event_id, int reverse, int line,
                                   NisAnchor *out) {
    uint32_t want = line == RACE_LINE_FINISH ? reverse ? 0xdbe66fa7u : 0xc96cd7fdu    /* Backward/ForwardFinishLine */
                                             : reverse ? 0xeec70374u : 0x6a56b90au;   /* Backward/ForwardStartLine */
    if (depth > 16) return 0;
    for (size_t at = 0; at + 8 <= n; ) {
        uint32_t tag = race_intro_u32(d+at), size = race_intro_u32(d+at+4);
        at += 8;
        if (size > n - at) return 0;
        if (tag == 0x00034146u) {
            for (size_t off = 8; off + 48 <= size; off += 48) {
                const uint8_t *r = d + at + off;
                if (race_intro_u32(r+8) != want || race_intro_u32(r+36) != (uint32_t)event_id) continue;
                float pos[3];
                memcpy(pos, r+16, sizeof pos);
                if (!isfinite(pos[0]) || !isfinite(pos[1]) || !isfinite(pos[2])) continue;
                memcpy(out->pos, pos, sizeof pos);
                out->yaw = (float)(r[32] | r[33]<<8) * (6.28318530718f/65536.0f);
                return 1;
            }
        } else if ((tag & 0x80000000u) && race_line_marker(d+at, size, depth+1, event_id, reverse, line, out))
            return 1;
        at += size;
    }
    return 0;
}
static inline int race_intro_marker(const uint8_t *d, size_t n, int depth, int event_id, int reverse, NisAnchor *out) {
    return race_line_marker(d, n, depth, event_id, reverse, RACE_LINE_START, out);
}
#endif

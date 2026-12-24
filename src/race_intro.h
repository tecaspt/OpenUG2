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
#define RACE_INTRO_FALLBACK_B 81   /* no scene: 162 ticks = 3 x 0.9 s (0x7a5688) */

enum { RACE_INTRO_CINEMATIC, RACE_INTRO_COUNTDOWN, RACE_INTRO_GO, RACE_INTRO_DONE };

typedef struct {
    int ready;              /* a scene with all its data was loaded */
    int running;            /* the hold before GO is in progress */
    int scene, track;       /* IntroNis number, camera track */
    int a, b, c;            /* scene record: end, GO, StartCountdown (frames) */
    int cars;               /* cars the scene record is authored for */
    int tick;               /* scene playhead in ticks */
    NisAnchor anchor;       /* start-line marker, set by the host */
    NisFlyoverTrack camera;
    int npath;
    NisCarPath path[RACE_INTRO_CARS];   /* ZPM_Car1..npath; car k+1 stands in grid slot k */
} RaceIntro;

/* Selector 0x436d20: candidates of InGameCommon.bun chunk 0x37070 filtered by the per-event mask, car count and
 * event type (GLOBALB record +0xf6). slot1 = the player's 1-based driver slot, which picks the camera track
 * (row byte +0x0b+slot, 0x436fdd-0x436fe9). `seed` picks between several candidates [inferred]. Sets
 * scene and track; returns 0 when the event has no intro. */
int race_intro_select(RaceIntro *ri, const uint8_t *common, size_t size, int event_id, int type, int cars,
                      int slot1, unsigned seed);
/* Record 0x37030 of the selected scene: a, b, c and cars. */
int race_intro_timing(RaceIntro *ri, const uint8_t *scene, size_t size);
/* Reads every file of the selected scene from `dataroot` and sets ready. 0 when anything is missing. */
int race_intro_load(RaceIntro *ri, const char *dataroot, int event_id, int type, int cars, int slot1,
                    unsigned seed);
/* Starts the hold. A restart begins at StartCountdown (0x43b9a0). Works without a scene (162 ticks). */
void race_intro_start(RaceIntro *ri, int restart);
/* Seeks to StartCountdown (0x603c50-0x603c7d); never shortens the countdown itself. */
void race_intro_skip(RaceIntro *ri);
/* Advances one tick. GO is returned once, at tick 2*b. */
int race_intro_step(RaceIntro *ri);
/* 1 while the scripted camera and car paths are in control (tick < 2*c). */
int race_intro_cinematic(const RaceIntro *ri);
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

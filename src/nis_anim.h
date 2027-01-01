#ifndef NIS_ANIM_H
#define NIS_ANIM_H
#include <stddef.h>

/* NIS car path from a scene bundle's EAGL animation bank (ELF32 relocatable inside chunk 0x00e34010).
 * Facts: docs/parity/M9-NIS.md "Animation bank decode". Channels ZPM_Car<n>_t (vec3, type 0x0a) and
 * ZPM_Car<n>_q (quaternion, type 0x0b) are delta-quantised: key 0 = init, key k+1 = key k + dmin + dscale*code.
 * The NIS car player runs at rate 0.5 (key time = scene frame / 2; scene frames are 1/30 s). */
#define NIS_CAR_MAX_KEYS 512

typedef struct {
    int nkeys, frames;                       /* key count, scene length in frames (scene record +0x28) */
    float t[NIS_CAR_MAX_KEYS][3];            /* local position, z up, car forward = local +x */
    float q[NIS_CAR_MAX_KEYS][4];            /* local rotation quaternion x, y, z, w */
} NisCarPath;

/* Returns 1 when ZPM_Car<car>_t and _q decode from `bun`; 0 for missing or malformed data. */
int nis_car_path_load(NisCarPath *path, const unsigned char *bun, size_t size, int car);
/* Samples at `tick` (60 Hz simulation ticks from the scene start): position and yaw (radians, CCW about +z). */
void nis_car_path_sample(const NisCarPath *path, int tick, float pos[3], float *yaw);

/* ZAM clips from a car's PARTS_ANIMATIONS.BIN. */
typedef struct {
    int frames;
    float pivot[3];
    float q[64][4], t[64][3];
    int translations;
} CarPanelClip;

enum { CAR_HOOD, CAR_HOOD_LEFT, CAR_HOOD_RIGHT, CAR_TRUNK,
       CAR_DOOR_LEFT, CAR_DOOR_RIGHT, CAR_PANEL_COUNT };
typedef struct {
    CarPanelClip clip[CAR_PANEL_COUNT];
    float time[CAR_PANEL_COUNT];
} CarPanelAnimation;

void car_panel_load(CarPanelAnimation *animation, const unsigned char *data,
                    size_t size, const char *car, int split, int door_style, int widebody, int front_hood);
int car_panel_step(const CarPanelClip *clip, float *time, int open, float dt, float matrix[16]);

/* NIS event tracks (NIS/Scene_<name>_EvtTrk.txt): "EVENT: <frame> <type> <args>", frames at 30/s.
 * Retail parser 0x432d00; WORLD_MESSAGE DOOR_POSITION (event 12 subtype 1) and CAR_AUDIO_PATTERN (event 13);
 * docs/parity/M9-NIS.md section 8. Intro car effects and sequence cues are retained; other kinds are skipped. */
#define NIS_MAX_EVENTS 128
enum { NIS_EV_DOOR = 1, NIS_EV_CAR_AUDIO = 2, NIS_EV_NITRO, NIS_EV_EFFECT, NIS_EV_BURNOUT,
       NIS_EV_HYD_BOUNCE, NIS_EV_HYD_EXTEND, NIS_EV_FLASH, NIS_EV_BURNOUT_ADDITIVE, NIS_EV_BRAKE_LOCK };
enum { NIS_FX_NITRO = 10, NIS_FX_NOS_BLOWOFF = 13 };
typedef struct {
    float frame; int kind; float target, duration; int car, pattern, param;
    int effect, wheel; float value; /* intensity or sequence parameter, without integer truncation */
} NisEvent;
typedef struct { int n; NisEvent ev[NIS_MAX_EVENTS]; } NisEventTrack;
/* Parses bounded text, including a final line without a newline. Keeps file order
 * (intro tracks are not chronological); returns the number of supported events kept. */
int nis_events_parse(NisEventTrack *t, const char *text, size_t size);

/* Fixed-size, seekable scene inputs. Car indices are zero-based; wheels are FL, FR, RL, RR. */
#define NIS_SCENE_CARS 6
typedef struct {
    unsigned pattern;
    int pattern_tick;
    float bounce[4], extend[4], burnout_additive, brake_lock;
    float nitro, blowoff;
} NisSceneCarCues;
typedef struct { NisSceneCarCues car[NIS_SCENE_CARS]; int flash_tick; } NisSceneCues;
/* SCREEN_FLASH: how much brighter the picture is `ticks` 60 Hz steps after the event, 0 when over. */
float nis_flash_gain(int ticks);
void nis_scene_cues_sample(const NisEventTrack *track, int tick, NisSceneCues *out);
/* Door controller (0x435660/0x435140): a zero duration snaps to the target endpoint, otherwise the
 * door moves toward it at 1/duration per frame. State is the open fraction 0..1. */
typedef struct { float pos, target, rate; } NisDoor;
/* Applies every DOOR_POSITION event with prev_frame < frame <= now_frame (frame 0 fires when prev < 0)
 * and advances the door by now_frame - prev_frame frames. */
void nis_door_step(NisDoor *d, const NisEventTrack *t, float prev_frame, float now_frame);
static inline int nis_shop_skip_ready(int tick, int end_tick) {
    return tick > 30 && tick < end_tick;
}
/* One new shop skip/engage press. On success the caller places the car at
 * the returned tick and completes the scene without replaying audio cues. */
int nis_shop_seek(NisDoor *door, const NisEventTrack *events, float *door_frame,
                  int *tick, int end_tick);
#endif

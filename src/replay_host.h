/* replay_host.h - records the cars of a race and shows them again from the pause menu (docs/parity/REPLAY.md).
 * Playback supplies presentation inputs; the paused race itself never changes. */
#ifndef OPENUG2_REPLAY_HOST_H
#define OPENUG2_REPLAY_HOST_H
#include <SDL.h>
#include "ai.h"
#include "replay.h"
#include "drive_presentation.h"
#include "replay_screen.h"
#include "replay_director.h"
typedef struct ReplayHost ReplayHost;
typedef struct {
    AiCar *player; DrivePresentation *body;     /* the player's pose; body is filled when it was recorded */
    AiCar *cars; int count;                     /* the other cars, in the caller's slots */
    int braking, nitrous, lights;               /* the player's */
    ReplayFx fx;
    float spinner_phase[4];                    /* player hubs, unwrapped radians */
    float rpm, load, nitro_glow; int gear;                  /* the player's engine, for its sound */
} ReplayPose;
ReplayHost *rh_create(const char *data_root);
void rh_destroy(ReplayHost *h);
/* One tick of a running race. event identifies the race; a lower tick or another event starts a new recording. */
void rh_record(ReplayHost *h, int event, int tick, int lap, const ReplayPose *pose, const char *present);
void rh_forget(ReplayHost *h);
void rh_flame(ReplayHost *h, float burst);
int rh_available(const ReplayHost *h);
int rh_open(ReplayHost *h, int laps, int from_start);   /* from the last marker, or from the first */
void rh_close(ReplayHost *h);
int rh_is_open(const ReplayHost *h);
int rh_playing(const ReplayHost *h);
int rh_slow(const ReplayHost *h);
void rh_event(ReplayHost *h, const SDL_Event *e, SDL_Window *win);
ReplayAction rh_take_action(ReplayHost *h);     /* RS_CAMERA and RS_EXIT are the caller's; the rest is done here */
/* Advances the clock. Returns the ticks the picture moved; *jumped is set after a seek. */
int rh_update(ReplayHost *h, double seconds, int *jumped);
/* Fills the poses to draw now, or, with ahead, those of the tick being approached (for the camera). The records in
 * pose must hold live values: only what was recorded is replaced. */
int rh_pose(ReplayHost *h, int ahead, ReplayPose *pose);
/* Presence from the last successful displayed pose; unrecorded slots use live presence. */
int rh_present(const ReplayHost *h, int slot, int live_present);
/* offset 0..n-1 enumerates consumed ticks of the last update, in order; views may read them again. */
int rh_effect_tick(ReplayHost *h, size_t offset, ReplayFrame *frame);
void rh_effect_body(const ReplayHost *h, const ReplayFrame *frame, DrivePresentation *body);
float rh_alpha(const ReplayHost *h);
/* Candidate clearance callback is borrowed only until the next update. */
void rh_camera_visibility(ReplayHost *h, ReplayCameraVisible visible, void *user);
void rh_camera_begin(ReplayHost *h, int driver_option);
void rh_camera_cycle(ReplayHost *h);
int rh_camera_option(const ReplayHost *h);
int rh_camera_pose(ReplayHost *h, NisFlyoverPose *pose, int *cut);
void rh_draw(ReplayHost *h, int w, int hgt);
#endif

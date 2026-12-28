#ifndef REPLAY_DIRECTOR_H
#define REPLAY_DIRECTOR_H
#include "replay_camera.h"
#include "replay.h"
typedef int (*ReplayCameraVisible)(void *user, const ReplayFrame *frame, const NisFlyoverPose *pose);
typedef struct {
    size_t shot, recent[3];
    unsigned random;
    int selector, option, active, mirror, cut, initial, manual_return;
    double started, changed, input_clock;
    ReplayCameraSampleState sample;
} ReplayDirector;
void replay_director_reset(ReplayDirector *d, double time);
void replay_director_cycle(ReplayDirector *d);
void replay_director_tick(ReplayDirector *d, const ReplayCameraData *data,
                          const ReplayFrame *frame, float yaw_rate, double input_seconds,
                          ReplayCameraVisible visible, void *user);
int replay_director_pose(ReplayDirector *d, const ReplayCameraData *data,
                         const ReplayFrame *frame, NisFlyoverPose *pose);
#endif

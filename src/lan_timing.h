#ifndef OPENUG2_LAN_TIMING_H
#define OPENUG2_LAN_TIMING_H

#include "lan_layout.h"
#include "lan_standings.h"

#include "lan_drift.h"

/* Replay each contiguous scoring tick before announcing banked points.
 * Returns follow the same contract as a timed crossing. */
typedef int (*LanReplayDrift)(void *ctx,int slot,const LanDriftProfile *profile,
        const LanDriftSample *sample,uint32_t tick,double elapsed,uint32_t *score);
int lan_host_drift_course(Lan *l,const LanLayout *layout,LanReplayDrift replay,void *ctx);
int lan_record_drift(Lan *l,uint32_t tick,const LanDriftProfile *profile,const LanDriftSample *sample);

/* The simulation owns the prepared course. Replay returns 1 for a gate,
 * 2 for the finish, 0 to wait and -1 for a rejected report. The host
 * supplies elapsed race time and calls this only for the next serial. */
typedef int (*LanReplayCrossing)(void *ctx,int slot,const LanCrossing *event,double elapsed);
int lan_host_course(Lan *l,const LanLayout *layout,LanReplayCrossing replay,void *ctx);
/* Apply the returned planes to the local course before calling lan_loaded. */
const LanLayout *lan_loading_course(const Lan *l);
int lan_record_crossing(Lan *l,uint32_t tick,float x0,float y0,float x1,float y1);
/* Leave the classification without claiming a mechanical failure. */
void lan_withdraw(Lan *l);
/* A Drift guest about to leave from Pause keeps the room alive while
 * previously earned points are in flight. Call again on each frame. */
int lan_drift_defer_quit(Lan *l);
/* Timed and scored tables can outlive the transition back to the room. */
const LanStandings *lan_timed_results(const Lan *l,uint32_t revision);

#endif

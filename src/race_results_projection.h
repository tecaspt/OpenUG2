#ifndef OPENUG2_RACE_RESULTS_PROJECTION_H
#define OPENUG2_RACE_RESULTS_PROJECTION_H

#include "race_rules.h"
#include "drift_route_runtime.h"

typedef struct {
    RrDriftRoute *route;
    RrDriftMarkerArray markers;
    RrDriftTracker tracker[RR_MAX_CARS];
    RrDriftCrossingState crossing[RR_MAX_CARS];
    float previous[RR_MAX_CARS],progress[RR_MAX_CARS];
    int initialized[RR_MAX_CARS],count,laps,point_to_point;
} RaceResultsProjection;
typedef struct { RrRound round; float progress[RR_MAX_CARS]; int valid; } RaceResultsSnapshot;

void race_results_projection_free(RaceResultsProjection *projection);
int race_results_projection_init(RaceResultsProjection *projection,const char *tracks_root,
                                 const char *region,int event,int reverse,int point_to_point,int laps,int count);
void race_results_projection_start(RaceResultsProjection *projection);
int race_results_projection_step(RaceResultsProjection *projection,const float xy[RR_MAX_CARS][2]);
/* Query the next unnormalised route station without changing the tracker. */
int race_results_station_at(const RaceResultsProjection *projection,int player,const float xy[2],float *station);
int race_results_capture(RaceResultsSnapshot *snapshot,const RrRound *round,
                         const RaceResultsProjection *projection);
int race_results_project(const RaceResultsSnapshot *snapshot,int laps,RrRound *out);

#endif

/* Career road closures outside the renderer (0x5782b0): the scenery selection value and the old-save check. */
#ifndef OPENUG2_CAREER_CLOSURES_H
#define OPENUG2_CAREER_CLOSURES_H
#include "career_data.h"
#include "gps_retail.h"

/* Scenery selection for career free roam: -2-stage for stages 0-4, else -1 (races, stage 5, no career). */
static inline int career_closure_event(int active, int race, int stage) {
    return active && race < 0 && stage >= 0 && stage <= 4 ? -2 - stage : -1;
}

/* 1 when pos has no route to the car lot with the stage's closures but has one without them.
 * Leaves the network with no closures: the caller sets its own again. */
static inline int career_pose_shut_in(GpsRetailNetwork *n, const CareerData *cd, int stage, const float pos[3]) {
    GpsRetailBarrier b[CD_MAX_BARRIERS];
    int count = 0;
    if (!n->connections || stage < 0 || stage > 4) return 0;
    for (int i = 0; i < cd->nbarrier; i++)
        if (cd->barrier[i].stages >> stage & 1)
            b[count++] = (GpsRetailBarrier){cd->barrier[i].x0, cd->barrier[i].y0, cd->barrier[i].x1, cd->barrier[i].y1};
    const GpsRetailPoint at = {pos[0], pos[1], pos[2]}, lot = {-723, -913, 17};
    GpsRetailRoute r = {0};
    if (!count || !gps_retail_set_barriers(n, b, (size_t)count)) return 0;
    int closed = gps_retail_branch_search(n, at, lot, 0, &r, NULL);
    gps_retail_route_free(&r);
    gps_retail_set_barriers(n, b, 0);
    if (closed) return 0;
    int open = gps_retail_branch_search(n, at, lot, 0, &r, NULL);
    gps_retail_route_free(&r);
    return open;
}
#endif

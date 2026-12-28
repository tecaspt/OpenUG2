#ifndef OPENUG2_RACE_RESULTS_HOST_H
#define OPENUG2_RACE_RESULTS_HOST_H

#include "race_rules.h"

/* A route failure can be temporary. Drag and network sessions retain their
 * existing terminal handling; explicit race failure and elimination are final. */
static inline int race_results_driver_out(int failed,int eliminated,int drive_failed,
                                          int finished,int terminal_drive) {
    return failed || eliminated || (terminal_drive && drive_failed && !finished);
}

/* The GO tick starts the round at zero. Its first elapsed tick comes next. */
static inline int race_results_round_step(RrRound *round,int ticks,const int *finished,
        const int *failed,const float *progress,double dt,double grace) {
    return ticks > 0 ? rr_round_step_grace(round,finished,failed,progress,dt,grace) : 0;
}

/* An elimination or failure may happen after this tick's collector ran. */
static inline void race_results_settle_failure(RrRound *round,int entrant,int failed) {
    if(!failed || entrant<0 || entrant>=round->count)return;
    round->failed[entrant]=1;
    if(!round->done[entrant]) {
        round->done[entrant]=1;
        round->finish_time[entrant]=round->seconds;
    }
}
#endif

#ifndef OPENUG2_CAREER_URL_RESULT_H
#define OPENUG2_CAREER_URL_RESULT_H

#include "career.h"
#include "race_rules.h"

/* Apply the completed series outcome to the career result. */
static inline void career_url_result(CrResult *result, const RrUrl *series)
{
    result->place = rr_url_place(series, 0);
    result->failed = rr_url_winner(series) != 0 ||
        series->finishes[0] != (unsigned)series->races;
    result->winner_metric = series->points[0];
    result->runner_up_metric = 0;
    for (int k = 1; k < series->count; ++k)
        if (series->points[k] > result->runner_up_metric)
            result->runner_up_metric = series->points[k];
}

#endif

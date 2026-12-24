#ifndef OPENUG2_CAREER_HEATS_H
#define OPENUG2_CAREER_HEATS_H
#include <stdio.h>
#include "career_data.h"
#include "race_rules.h"

/* Career race record -> rules of one heat (retail PC 1.2). A heat is a track, a direction and laps; the setup
 * copies the current heat's three fields into the race (0x532310-0x53232d). */

/* 0x532ee4-0x532f0d: bit 0 of the heat's direction byte; other values run forward. */
static inline int career_heat_reverse(const CdRace *race, int heat)
{
    return race && heat >= 0 && heat < race->nheat && heat < 4 && (race->heat[heat].dir & 1);
}

/* 0x4c0050, 0x4c00c0, 0x4f3f20: round results, points standings and the next heat exist only with several heats.
 * A URL race with one heat is an ordinary race: finish order decides (0x5288d6-0x528964). */
static inline int career_is_series(const CdRace *race) { return race && race->nheat > 1; }

/* The options of a career heat: its direction and the record's opponent count (+0x7C, 0x5260db). */
static inline RrOptions career_heat_options(const CdRace *race, int heat)
{
    RrOptions options = {-1, -1, -1, 0, 0};
    if (!race) return options;
    if (race->nai < RR_MAX_CARS) options.opponents = race->nai;
    options.reverse = career_heat_reverse(race, heat);
    return options;
}

/* Opponents are named by the record (+0x40, 12 bytes each, 0x5261ef-0x526203), so each keeps its name and its
 * points through all heats. Returns the names written; 0 leaves the caller's names alone. */
static inline int career_opponent_names(const CdRace *race, char out[RR_MAX_CARS][32])
{
    if (!race || race->nai > CD_MAX_OPPONENTS) return 0;
    for (int k = 0; k < race->nai; k++) if (!race->opponent[k][0]) return 0;
    for (int k = 0; k < race->nai; k++) snprintf(out[k], 32, "%s", race->opponent[k]);
    return race->nai;
}
#endif

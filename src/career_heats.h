#ifndef OPENUG2_CAREER_HEATS_H
#define OPENUG2_CAREER_HEATS_H
#include <stdio.h>
#include "career_data.h"
#include "race_rules.h"
#include "race.h"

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
    if (race->raw[0x36] <= 3) options.traffic = race->raw[0x36];
    options.reverse = career_heat_reverse(race, heat);
    return options;
}

/* A missing or mismatched track is reported as -1; otherwise return the
 * density's directional population, bounded by the traffic pool. */
static inline int career_heat_traffic_target(const CdRace *race, int heat,
                                              int track_id, const N2EventInfo *info)
{
    if (!race || !info || !info->traffic_valid || heat < 0 || heat >= race->nheat ||
        heat >= 4 || race->heat[heat].track != track_id || race->raw[0x36] > 3)
        return -1;
    int density = race->raw[0x36];
    if (!density) return 0;
    int count = info->traffic_count[density][career_heat_reverse(race, heat)];
    return count < 0 ? 0 : count > 16 ? 16 : count;
}

/* [inferred] Direct starts supply a car count without a density. Use the
 * closest positive directional count for zone selection, with a stable tie. */
static inline int career_traffic_density(const N2EventInfo *info,int direction,int count,int selection)
{
    if(selection>=0)return selection<=3?selection:-1;
    if(selection!=-1 || !info || !info->traffic_valid || direction<0 || direction>1 || count<0)return -1;
    if(!count)return 0;
    int best=-1,delta=0;
    for(int density=1;density<=3;density++) {
        int authored=info->traffic_count[density][direction];
        if(authored<=0)continue;
        if(authored>16)authored=16;
        int diff=authored>count?authored-count:count-authored;
        if(best<0 || diff<delta){delta=diff;best=density;}
    }
    return best;
}

/* The record gives a number for every mode; the modes that put traffic on the road stay those of
 * race_has_traffic. What the original does with the number in Street X and normal drift is not traced. */
static inline int career_traffic_allowed(int target, int kind, int downhill)
{
    return target != 0 && race_has_traffic(kind, downhill);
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

/* Heats of career events: synthetic rules, then every heat of the installed career table (OPENUG2_DATA). */
#include "career_heats.h"
#include "career_url_result.h"
#include "nfsu2.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

static void synthetic(void)
{
    CdRace race = {.nheat = 3, .nai = 5, .category = CD_CAT_URL,
                   .heat = {{4701, 0, 3}, {4702, 1, 3}, {4703, 2, 3}},
                   .opponent = {"A", "B", "C", "D", "E"}};
    assert(career_is_series(&race));
    assert(!career_heat_reverse(&race, 0) && career_heat_reverse(&race, 1) && !career_heat_reverse(&race, 2));
    assert(!career_heat_reverse(&race, 3) && !career_heat_reverse(&race, -1) && !career_heat_reverse(NULL, 0));
    RrOptions o = career_heat_options(&race, 1);
    assert(o.reverse == 1 && o.opponents == 5 && o.traffic == -1 && o.catch_up == -1 && !o.lap_knockout);
    char names[RR_MAX_CARS][32] = {"x"};
    assert(career_opponent_names(&race, names) == 5 && !strcmp(names[4], "E") && !names[5][0]);
    race.opponent[2][0] = 0; strcpy(names[0], "keep");
    assert(!career_opponent_names(&race, names) && !strcmp(names[0], "keep"));
    race.nheat = 1; assert(!career_is_series(&race) && !career_is_series(NULL));

    /* A whole event: an unfinished field is placed by its estimated times and scores in each heat (0x607534). */
    RrUrl series; const int events[] = {4701, 4702};
    assert(rr_url_init(&series, 3, events, 2, NULL));
    for (int heat = 0; heat < 2; heat++) {
        RrRound round; int fin[RR_MAX_CARS] = {1}, fl[RR_MAX_CARS] = {0}, places[RR_MAX_CARS];
        float progress[RR_MAX_CARS] = {100, heat ? 40 : 90, heat ? 90 : 40};
        assert(rr_round_init(&round, 3) && !rr_round_step(&round, fin, fl, progress, 20));
        assert(rr_round_project(&round, 100) && rr_round_places(&round, places));
        assert(rr_url_record(&series, events[heat], places));
    }
    assert(series.points[0] == 16 && series.points[1] == 10 && series.points[2] == 10);
    CrResult result = {0}; career_url_result(&result, &series);
    assert(result.place == 1 && !result.failed);
}

int main(void)
{
    synthetic();
    const char *root = getenv("OPENUG2_DATA");
    if (!root || !*root) { puts("career_heats_test: PASS (synthetic; OPENUG2_DATA unset)"); return 0; }
    static CareerData cd;
    char path[1024]; snprintf(path, sizeof path, "%s/GLOBAL/GLOBALB.BUN", root);
    FILE *f = fopen(path, "rb"); assert(f); fseek(f, 0, SEEK_END); long size = ftell(f); rewind(f);
    unsigned char *data = malloc((size_t)size); assert(data && fread(data, 1, (size_t)size, f) == (size_t)size); fclose(f);
    assert(cd_parse_globalb(&cd, data, (size_t)size) > 0);
    int heats = 0, reversed = 0, series = 0;
    for (int i = 0; i < cd.nrace; i++) {
        const CdRace *race = &cd.race[i];
        assert(race->nheat == race->raw[0x7E]);            /* the setup's own heat count, 0x532ec3 */
        assert(!career_is_series(race) || race->category == CD_CAT_URL);
        char names[RR_MAX_CARS][32];
        assert(career_opponent_names(race, names) == race->nai);
        series += career_is_series(race);
        for (int h = 0; h < race->nheat; h++, heats++) {
            N2EventInfo event = {0};
            RrOptions o = career_heat_options(race, h);
            if (race->type == CD_TYPE_SCRIPTED) continue;
            assert(rr_options_valid_value(&o) && race->heat[h].laps > 0);
            assert(n2_event_info(data, size, race->heat[h].track, &event));
            assert(!o.reverse || event.allows_reverse);    /* a reversed heat is always on a reversible track */
            reversed += o.reverse;
        }
    }
    assert(series > 0 && reversed > 0);
    printf("career_heats_test: PASS (%d events, %d heats, %d reversed, %d with several heats)\n", cd.nrace, heats, reversed, series);
    free(data); return 0;
}

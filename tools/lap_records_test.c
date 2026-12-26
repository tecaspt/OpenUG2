/* lap_records_test DIR: records, the lap timer and the file. */
#include "lap_records.h"
#undef NDEBUG
#include <assert.h>
int main(int argc, char **argv) {
    static LapRecords l, m;
    assert(lap_record_offer(&l, 4001, 0, 0, 95.5) && !lap_record_offer(&l, 4001, 0, 0, 95.5) && !lap_record_offer(&l, 4001, 0, 0, 99));
    assert(lap_record_offer(&l, 4001, 0, 0, 90.25) && lap_record_offer(&l, 4101, 0, 0, 61) && l.n == 2);
    assert(!lap_record_offer(&l, 0, 0, 0, 50) && !lap_record_offer(&l, 4002, 0, 0, NAN) && !lap_record_offer(&l, 4002, 0, 0, 0));
    assert(lap_record(&l, 4001, 0, 0) == 90.25 && lap_record(&l, 4002, 0, 0) == 0 && lap_record(&l, 4001, 1, 0) == 0);
    assert(lap_record_offer(&l, 4001, 1, 0, 120) && lap_record(&l, 4001, 1, 0) == 120 && lap_record(&l, 4001, 0, 0) == 90.25);
    assert(lap_record_offer(&l, 4301, 0, 1, 5000) && !lap_record_offer(&l, 4301, 0, 1, 4000));      /* drifting: the most points */
    assert(lap_record_offer(&l, 4301, 0, 1, 71234) && lap_record(&l, 4301, 0, 1) == 71234 && !lap_record_offer(&l, 4302, 0, 1, 0));
    LapTimer t = { 0 };                                        /* a circuit of three laps: the best one, at the finish */
    assert(lap_timer_step(&t, 0, 0, 0, 1, 0) == 0 && lap_timer_step(&t, 1, 0, 0, 1, 1) == 0);
    assert(lap_timer_step(&t, 1, 1, 0, 1, 50) == 0 && lap_timer_step(&t, 1, 0, 0, 1, 51) == 0 && lap_timer_step(&t, 1, 1, 0, 1, 92) == 0);
    assert(lap_timer_step(&t, 1, 1, 1, 1, 140) == 42 && lap_timer_step(&t, 1, 0, 1, 1, 141) == 0);
    lap_timer_step(&t, 0, 0, 0, 1, 0);                         /* won by knockout between two lines: only the full lap */
    assert(lap_timer_step(&t, 1, 1, 0, 1, 60) == 0 && lap_timer_step(&t, 1, 0, 1, 1, 75) == 60);
    lap_timer_step(&t, 0, 0, 0, 0, 0);                         /* a sprint: only the finish */
    assert(lap_timer_step(&t, 1, 0, 0, 0, 30) == 0 && lap_timer_step(&t, 1, 0, 1, 0, 70) == 70);
    char path[512]; snprintf(path, sizeof path, "%s/laps_test.sav", argc > 1 ? argv[1] : "build");
    remove(path);
    assert(lap_records_load(&m, path) == 0 && lap_records_save(&l, path) && lap_records_load(&m, path) == 1);
    assert(m.n == 4 && lap_record(&m, 4001, 0, 0) == 90.25 && lap_record(&m, 4001, 1, 0) == 120 && lap_record(&m, 4301, 0, 1) == 71234);
    FILE *f = fopen(path, "w"); assert(f); fputs("openug2-laps 1\ntrack 4001 88.5\nother 1 2\n", f); fclose(f);
    assert(lap_records_load(&m, path) == 1 && m.n == 1 && lap_record(&m, 4001, 0, 0) == 88.5);      /* upstream's file */
    f = fopen(path, "w"); assert(f); fputs("something else\ntrack 1 5\n", f); fclose(f);
    assert(lap_records_load(&m, path) == -1 && m.n == 0);
    remove(path);
    assert(!lap_records_save(&l, "build/no-such-folder/laps.sav"));
    puts("lap_records_test: PASS");
    return 0;
}

/* lap_records_test DIR: records, the lap timer and the file. */
#include "lap_records.h"
#include <limits.h>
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
    /* A strict track-only reader must see only distinct track IDs and comments. */
    FILE *f = fopen(path, "r"); assert(f);
    char line[128]; int id, forward = 0, dev_reverse = 0, score = 0; double value;
    assert(fgets(line, sizeof line, f) && !strcmp(line, LAP_RECORDS_MAGIC "\n"));
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "track %d %lf", &id, &value) == 2) {
            if (id == 4001 && value == 90.25) forward++;
            else if (id == 14001 && value == 120) dev_reverse++;
            else assert(id == 4101 && value == 61);
        } else if (!strcmp(line, "#openug2 score 4301 71234\n")) score++;
        else assert(0);
    }
    fclose(f);
    assert(forward == 1 && dev_reverse == 1 && score == 1);
    /* A forward ID can coincide with another track's legacy reverse alias. */
    assert(lap_record_offer(&l, 14001, 0, 0, 130.125));
    assert(lap_record_offer(&l, 14001, 1, 0, 110));
    assert(lap_record_offer(&l, INT_MAX, 1, 0, 35999.99999));
    assert(lap_record_offer(&l, 14001, 1, 1, 800));
    assert(lap_records_save(&l, path) && lap_records_load(&m, path) == 1 && m.n == l.n);
    for (int i = 0; i < l.n; i++)
        assert(lap_record(&m, l.r[i].id, l.r[i].reverse, l.r[i].score) == l.r[i].best);
    f = fopen(path, "w"); assert(f);
    fputs("openug2-laps 1\ntrack 4001 88.5\ntrack 14001 120\ntrack-reverse 4001 115\ntrack 14001 130\nscore-reverse 4301 7000\nother 1 2\n", f); fclose(f);
    assert(lap_records_load(&m, path) == 1 && m.n == 3 && lap_record(&m, 4001, 0, 0) == 88.5 &&
           lap_record(&m, 4001, 1, 0) == 115 && lap_record(&m, 4301, 1, 1) == 7000);
    f = fopen(path, "w"); assert(f); fputs("openug2-laps 1\ntrack 4001 88.5\nother 1 2\n", f); fclose(f);
    assert(lap_records_load(&m, path) == 1 && m.n == 1 && lap_record(&m, 4001, 0, 0) == 88.5);      /* upstream's file */
    f = fopen(path, "w"); assert(f); fputs("something else\ntrack 1 5\n", f); fclose(f);
    assert(lap_records_load(&m, path) == -1 && m.n == 0);
    const char *bad[] = {
        "openug2-laps 10\ntrack 1 5\n", "openug2-laps 1\ntrack 1 5\ntrack 2 nan\n",
        "openug2-laps 1\ntrack 9999999999999999999999 5\n", "openug2-laps 1\nscore 1 90 junk\n",
        "openug2-laps 1\n#openug2 score 4301 inf\n", "openug2-laps 1\n#openug2 unknown 1 2\n"
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        f = fopen(path, "w"); assert(f); fputs(bad[i], f); fclose(f);
        assert(lap_records_load(&m, path) == -1 && !m.n);
    }
    f = fopen(path, "w"); assert(f);
    fputs(LAP_RECORDS_MAGIC "\ntrack 2 6", f); fputc(0, f); fputs("0\n", f); fclose(f);
    assert(lap_records_load(&m, path) == -1 && !m.n);
    f = fopen(path, "w"); assert(f); fputs(LAP_RECORDS_MAGIC "\n", f);
    for (int i = 1; i <= LAP_RECORDS_MAX + 1; i++) fprintf(f, "track %d 4\n", i);
    fclose(f);
    assert(lap_records_load(&m, path) == -1 && !m.n);
    remove(path);
    assert(!lap_records_save(&l, "build/no-such-folder/laps.sav"));
    puts("lap_records_test: PASS");
    return 0;
}

/* Writes laps.sav beside the old file first, so an interruption leaves one complete file. */
#include "lap_records.h"
#include "save_atomic.h"
int lap_records_save(const LapRecords *l, const char *path) {
    SaveAtomic save;
    if (!save_atomic_begin(&save, path)) return 0;
    fprintf(save.file, "%s\n", LAP_RECORDS_MAGIC);
    for (int i = 0; i < l->n; i++)
        fprintf(save.file, "%s%s %d %.4f\n", l->r[i].score ? "score" : "track", l->r[i].reverse ? "-reverse" : "", l->r[i].id, l->r[i].best);
    return save_atomic_end(&save, path, !ferror(save.file));
}

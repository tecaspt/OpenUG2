/* Keep the primary lap file in place until the replacement is complete. */
#include "lap_records.h"
#include "save_atomic.h"
#include "save_text.h"
#include <limits.h>

int lap_records_load(LapRecords *l, const char *path) {
    memset(l, 0, sizeof *l);
    if (!path) return -1;
    FILE *f = fopen(path, "r");
    if (!f) return errno == ENOENT ? 0 : -1;
    char line[128];
    int ok = save_line(f, line, sizeof line) == 1, rc = 0;
    const char *p = line;
    ok = ok && save_word(&p, LAP_RECORDS_MAGIC) && save_end(p);
    while (ok && (rc = save_line(f, line, sizeof line)) > 0) {
        p = line;
        save_space(&p);
        if (!*p) continue;
        int extension = *p == '#';
        if (extension && !save_word(&p, "#openug2")) continue;
        char kind[16]; int id; double best;
        if (!save_name(&p, kind, sizeof kind)) { ok = 0; break; }
        int score = !strcmp(kind, "score") || !strcmp(kind, "score-reverse");
        int plain = !strcmp(kind, "track");
        if (!score && !plain && strcmp(kind, "track-forward") && strcmp(kind, "track-reverse")) {
            if (extension) ok = 0;
            continue;
        }
        if (!save_int(&p, &id) || !save_real(&p, &best) || !save_end(p) ||
            id <= 0 || best < 1 || best >= (score ? 1e9 : 36000)) { ok = 0; break; }
        int reverse = !strcmp(kind + 5, "-reverse");
        /* Installed track IDs are below the offset. Old unqualified IDs
         * above it have no separate direction bit, so retain the established
         * reverse interpretation. New high forward IDs use track-forward. */
        if (plain && id > LAP_BACKWARD) { id -= LAP_BACKWARD; reverse = 1; }
        if (!lap_record_offer(l, id, reverse, score, best) && !lap_record(l, id, reverse, score))
            ok = 0;   /* no room for a distinct record */
    }
    if (rc < 0 || ferror(f)) ok = 0;
    if (fclose(f)) ok = 0;
    if (!ok) memset(l, 0, sizeof *l);
    return ok ? 1 : -1;
}

int lap_records_save(const LapRecords *l, const char *path) {
    SaveAtomic save;
    if (!save_atomic_begin(&save, path)) return 0;
    fprintf(save.file, "%s\n", LAP_RECORDS_MAGIC);
    for (int i = 0; i < l->n; i++) {
        const LapRecord *r = &l->r[i];
        /* The track-only reader rejects the entire file on any extra row or
         * duplicate ID. Keep unrepresentable keys in comments it can skip. */
        if (!r->score && r->id <= (r->reverse ? INT_MAX - LAP_BACKWARD : LAP_BACKWARD)) {
            int id = r->id + (r->reverse ? LAP_BACKWARD : 0);
            fprintf(save.file, "track %d %.17g\n", id, r->best);
        } else {
            const char *direction = r->reverse ? "-reverse" : r->score ? "" : "-forward";
            fprintf(save.file, "#openug2 %s%s %d %.17g\n", r->score ? "score" : "track", direction, r->id, r->best);
        }
    }
    return save_atomic_end(&save, path, !ferror(save.file));
}

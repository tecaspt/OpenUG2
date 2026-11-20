/* seed_career_save: writes a career.dat under <profile-root>/<profile>/ that has already earned
 * the first magazine cover (four stage-2 world wins in career order) so the career-status screenshot
 * script can cold-start into a save that has covers. Usage: seed_career_save DATAROOT PROFILE_ROOT
 * PROFILE_NAME CAR. Idempotent: if the file exists it is overwritten. Exit 0 = written.
 *
 * Only the state career.c already understands is emitted: started, stage=2, region=0, one owned
 * car (the CAR argument), the first N stage-2 world races marked CR_REC_WON. cr_covers_sync is
 * what turns those wins into mag_mask bits. */
#include "career.h"
#include "career_data.h"
#include "settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc != 5 && argc != 6) { printf("usage: %s DATAROOT PROFILE_ROOT PROFILE CAR [WINS]\n", argv[0]); return 2; }
    static CareerData cd;
    if (!cd_load(&cd, argv[1])) { fprintf(stderr, "career data: %s\n", cd.error); return 1; }
    static CareerState s;
    cr_new_stage0(&s, &cd, 0);
    /* Ownership: cr_new_stage0 leaves nowned=0. Emulate "bought the CAR" so the host has a car to
     * drive on career roam. */
    s.nowned = 1; s.active = 0;
    snprintf(s.owned[0], sizeof s.owned[0], "%s", argv[4]);
    snprintf(s.car, sizeof s.car, "%s", argv[4]);
    s.stage = 2; s.intro_done = 1;
    /* A stage with an unsigned eligible sponsor opens the sponsor screen before anything else; the demo
     * is about the status screens, so the stage-2 contract is already signed (first eligible one). */
    for (int i = 0; i < cd.nsponsor; i++)
        if (cr_sponsor_eligible(&s, &cd, i)) { s.sponsor[s.stage] = cd.sponsor[i].hash; break; }
    /* Win the first N stage-2 world races (WINS argument, default 4). The award table (chunk
     * 0x34A16 row 0) grants the first magazine cover on the 4th and the second on the 8th, so the
     * default yields exactly one cover; WINS=3 yields none, which makes --career-status-open open
     * the Status family instead of the Magazine browser. Winning by walking cd->race[] is what the
     * retail race-recorder does: the record is keyed by the race's name hash, so count_wins/
     * find_race resolve it on the next query. */
    int want = 4;
    if (argc == 6) { want = atoi(argv[5]); if (want < 0 || want > 4) want = 4; }
    int n = 0;
    for (int i = 0; i < cd.nrace && n < want; i++) {
        const CdRace *r = &cd.race[i];
        if (r->stage != 2 || r->category != CD_CAT_WORLD) continue;
        s.rec[s.nrec].hash = r->name_hash;
        s.rec[s.nrec].best_place = 1;
        s.rec[s.nrec].flags = CR_REC_WON;
        s.rec[s.nrec].attempts = 1;
        s.nrec++;
        n++;
    }
    s.won = n; s.entered = n;
    cr_covers_sync(&s, &cd);
    int rc = cr_save_file(argv[2], argv[3], &s);
    if (rc != ST_OK) { fprintf(stderr, "cr_save_file: rc=%d\n", rc); return 1; }
    printf("seeded %s/%s/%s: stage=%d wins=%d covers mag=%d dvd=%d\n",
           argv[2], argv[3], CR_FILE_NAME, s.stage, n, cr_mag_count(&s), cr_dvd_count(&s));
    return 0;
}

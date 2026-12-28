/* Verify every installed career event has a city marker and each heat a start line.
 * Progression is exercised by career-walk, using the current career rules. */
#include "nfsu2.h"
#include "shop.h"

int main(int argc, char **argv) {
    static const char *const region[] = { "L4RA", "L4RB", "L4RC", "L4RD", "L4RF", "L4RG", "L4RH", "L4RR" };
    static ShopCareer career;
    if (argc != 2) { fprintf(stderr, "usage: %s DATAROOT\n", argv[0]); return 2; }
    char path[1024]; long len = 0, places_len = 0, marks_len[8] = {0};
    unsigned char *marks[8] = {0};
    snprintf(path, sizeof path, "%s/GLOBAL/GLOBALB.BUN", argv[1]);
    unsigned char *global = n2_read_file(path, &len);
    if (!global || !shop_career_read(global, len, &career)) {
        fprintf(stderr, "cannot read career from %s\n", path); free(global); return 2;
    }
    snprintf(path, sizeof path, "%s/TRACKS/ROUTESL4RA/PathsFreeRoam.bin", argv[1]);
    unsigned char *places = n2_read_file(path, &places_len);
    for (int r = 0; r < 8; r++) {
        snprintf(path, sizeof path, "%s/TRACKS/ROUTES%s/TrackPosMarkersAll.bin", argv[1], region[r]);
        marks[r] = n2_read_file(path, &marks_len[r]);
    }
    int events = 0, heats = 0, bad = 0;
    for (int i = 0; i < career.nev; i++) {
        const ShopCareerEvent *event = &career.ev[i];
        if (event->stage < 1 || event->stage > 5 || event->mode == 3) continue;
        float at[3], road[2]; events++;
        if (!shop_event_place(places, places_len, event->place, at, road)) {
            fprintf(stderr, "%s has no place in the city\n", event->name); bad++;
        }
        for (int t = 0; t < event->ntrack; t++) {
            int found = 0; heats++;
            for (int r = 0; r < 8 && !found; r++)
                found = shop_start_line(marks[r], marks_len[r], event->track[t], event->backward[t], at);
            if (!found) {
                fprintf(stderr, "%s: track %d has no %s start line\n", event->name,
                        event->track[t], event->backward[t] ? "backward" : "forward"); bad++;
            }
        }
    }
    for (int r = 0; r < 8; r++) free(marks[r]);
    free(places); free(global);
    printf("career-check: %d events, %d heats, %d missing places or lines: %s\n",
           events, heats, bad, events && heats && !bad ? "PASS" : "FAIL");
    return !events || !heats || bad;
}

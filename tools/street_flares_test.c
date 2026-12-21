/* street_flares.h: loads the 0x135102 track flare records of STREAML4RA.BUN
 * (needs OPENUG2_DATA; exit 77 without it). */
#include <stdio.h>
#include <stdlib.h>
#include "street_flares.h"
int main(void) {
    const char *root = getenv("OPENUG2_DATA");
    char path[1024]; if (!root) return 77;
    snprintf(path, sizeof path, "%s/TRACKS/STREAML4RA.BUN", root);
    FILE *f = fopen(path, "rb"); if (!f) return 77;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *d = malloc((size_t)n);
    if (!d || fread(d, 1, (size_t)n, f) != (size_t)n) return 1;
    fclose(f);
    static N2StreetFlare fl[16384];
    int c = n2_load_street_flares(d, n, fl, 16384), fails = 0, t9 = 0, found = 0;
    for (int i = 0; i < c; i++) {
        t9 += fl[i].type == 9;
        if (fl[i].pos[0] == -2767.1884765625f && fl[i].pos[1] == 2467.7861328125f &&
            fl[i].pos[2] == 282.5749816894531f && fl[i].type == 9 && fl[i].flags == 2 &&
            fl[i].section == 121) found = 1;
    }
    if (c != 2121) { printf("FAIL count %d\n", c); fails++; }
    if (t9 != c) { printf("FAIL non-type-9 %d\n", c - t9); fails++; }
    if (!found) { printf("FAIL documented record 0x2c60bc0 missing\n"); fails++; }
    printf("street_flares_test: %d records, %s\n", c, fails ? "FAIL" : "PASS");
    free(d);
    return fails ? 1 : 0;
}

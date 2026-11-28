/* retail_save_dump.c — print the fields of a retail NFSU2 PC profile save as text.
 *
 *   build/retail_save_dump FILE [FILE ...] [--cars DIR]
 *
 * FILE is a retail "20CM" profile save. --cars DIR points at an installed CARS folder; when given,
 * car identities are matched against those folder names so the output says which car each record
 * belongs to. The save itself is never written to. Every file argument gets its own verdict; the
 * exit status is 0 only when every one of them loaded, and the number of rejections otherwise.
 */
#include "retail_save.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <direct.h>
#define RS_DIR _DIR
#define RS_DIRENT _finddata_t
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

#define MAX_CARS 512

typedef struct { uint32_t hash; char *name; } CarEntry;

static int car_cmp(const void *a, const void *b) {
    uint32_t x = ((const CarEntry *)a)->hash, y = ((const CarEntry *)b)->hash;
    return x < y ? -1 : x > y ? 1 : 0;
}

static const char *car_lookup(const CarEntry *tab, size_t n, uint32_t hash) {
    size_t lo = 0, hi = n;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (tab[mid].hash < hash) lo = mid + 1; else hi = mid;
    }
    if (lo < n && tab[lo].hash == hash) return tab[lo].name;
    return NULL;
}

/* List the car folders under <data>/CARS and precompute their identity hashes. Returns the count,
 * or 0 when the folder is missing -- the dump still works without names. */
static size_t load_cars(const char *data, CarEntry *tab, size_t cap) {
    char path[1024];
    size_t n = 0;
    if (snprintf(path, sizeof path, "%s/CARS", data) >= (int)sizeof path) return 0;
#if defined(_WIN32)
    HANDLE h;
    _finddata_t fd;
    char pat[1100];
    snprintf(pat, sizeof pat, "%s\\*", path);
    h = _findfirst(pat, &fd);
    if (h == (HANDLE)-1) return 0;
    do {
        if (!(fd.attrib & _A_SUBDIR)) continue;
        if (fd.name[0] == '.' && (fd.name[1] == 0 || (fd.name[1] == '.' && fd.name[2] == 0))) continue;
        if (n == cap) break;
        tab[n].name = strdup(fd.name);
        if (!tab[n].name) break;
        tab[n].hash = rs_hash_car(fd.name);
        n++;
    } while (_findnext(h, &fd) == 0);
    _findclose(h);
#else
    DIR *dir = opendir(path);
    struct dirent *de;
    if (!dir) return 0;
    while ((de = readdir(dir)) != NULL) {
        char full[1200];
        struct stat st;
        if (de->d_name[0] == '.' &&
            (de->d_name[1] == 0 || (de->d_name[1] == '.' && de->d_name[2] == 0)))
            continue;
        if (snprintf(full, sizeof full, "%s/%s", path, de->d_name) >= (int)sizeof full) continue;
        if (stat(full, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
        if (n == cap) break;
        tab[n].name = strdup(de->d_name);
        if (!tab[n].name) break;
        tab[n].hash = rs_hash_car(de->d_name);
        n++;
    }
    closedir(dir);
#endif
    qsort(tab, n, sizeof tab[0], car_cmp);
    return n;
}

static int verbose;

/* Prints the verdict for one file and returns 0 when the file loaded, 1 when it was rejected, so
 * main can turn "some file in this folder is corrupt" into a non-zero exit status. */
static int print_file(const char *path, const CarEntry *cars, size_t ncar) {
    RetailSave s;
    int rc = rs_load(path, &s);
    printf("%s\n", path);
    if (rc != RS_OK) {
        printf("  REJECTED: %s\n", rs_strerror(rc));
        if (rc == RS_ERR_BAD_CHECKSUM) {
            /* the reader keeps both triples either way, so name the offender */
            printf("             header    stored %08X computed %08X %s\n", s.crc_hdr_stored,
                   s.crc_hdr_computed, s.crc_hdr_stored == s.crc_hdr_computed ? "ok" : "BAD");
            printf("             block A   stored %08X computed %08X %s\n", s.crc_a_stored,
                   s.crc_a_computed, s.crc_a_stored == s.crc_a_computed ? "ok" : "BAD");
            printf("             block B   stored %08X computed %08X %s\n", s.crc_b_stored,
                   s.crc_b_computed, s.crc_b_stored == s.crc_b_computed ? "ok" : "BAD");
        }
        if (rc == RS_ERR_UNKNOWN_VERSION)
            printf("             container verified; block A framing 0x%X is not decoded\n",
                   s.body_tag);
        printf("\n");
        return 1;
    }

    printf("  container  \"20CM\"  size %u = header %u + block A %u + block B %u\n",
           s.file_size, RS_HEADER_SIZE, s.size_a, s.size_b);
    printf("  checksums  header stored %08X computed %08X %s\n", s.crc_hdr_stored,
           s.crc_hdr_computed, s.crc_hdr_stored == s.crc_hdr_computed ? "OK" : "MISMATCH");
    printf("             block A stored %08X computed %08X %s\n", s.crc_a_stored,
           s.crc_a_computed, s.crc_a_stored == s.crc_a_computed ? "OK" : "MISMATCH");
    printf("             block B stored %08X computed %08X %s\n", s.crc_b_stored,
           s.crc_b_computed, s.crc_b_stored == s.crc_b_computed ? "OK" : "MISMATCH");
    printf("  body tag   0x%X%s\n", s.body_tag,
           s.layout_ok ? "" : "  (NOT the layout this reader decodes: fields below are unproven)");
    printf("  profile    name \"%s\"\n", s.name);
    printf("  career     bank %u  stage index %u  events %u (table holds %u)\n",
           s.bank, s.stage_index, s.event_count, s.event_slots);
    printf("  catalogue  %u stock car records\n", s.stock_count);

    if (s.event_count != s.event_slots)
        printf("  WARNING    stored event count %u != %u non-empty records\n",
               s.event_count, s.event_slots);

    static const char *tbl[4] = { "?", "saved", "garage", "special" };
    printf("  cars       %u record slots (%u in the owned-car table)\n", s.car_slot_count,
           s.garage_count);
    for (uint32_t i = 0; i < s.car_slot_count; i++) {
        const RsCarSlot *c = &s.car_slots[i];
        const char *nm = ncar ? car_lookup(cars, ncar, c->hash) : NULL;
        printf("    slot %2u  %-7s  record 0x%X  serial %u  identity %08X  rating %.1f  %s\n",
               i, tbl[c->table & 3], c->record, c->serial, c->hash, c->value,
               nm ? nm : (ncar ? "(no installed car matches)" : "(no --cars given)"));
    }

    /* Summary first, then --verbose for the per-record list: a filled table is 384 lines, which
     * would bury everything above it. */
    {
        uint32_t won = 0, seen = 0, other = 0;
        for (uint32_t i = 0; i < s.event_records; i++) {
            switch (s.events[i].state) {
            case 0: break;
            case 1: won++; break;
            case 2: seen++; break;
            default: other++; break;
            }
        }
        printf("  events     %u records: state1 %u  state2 %u", s.event_records, won, seen);
        printf(other ? "  state other %u\n" : "\n", other);
    }
    if (verbose) {
        for (uint32_t i = 0; i < s.event_records; i++) {
            const RsEvent *e = &s.events[i];
            printf("    0x%X  id %08X  state %u  flag %u\n", e->offset, e->id, e->state, e->flag);
        }
    }
    printf("\n");
    return 0;
}

int main(int argc, char **argv) {
    const char *data = NULL;
    CarEntry *cars = calloc(MAX_CARS, sizeof *cars);
    size_t ncar = 0;
    int shown = 0, rejected = 0;

    if (argc < 2) {
        fprintf(stderr, "usage: %s FILE [FILE ...] [--cars DIR] [--verbose]\n", argv[0]);
        free(cars);
        return 2;
    }
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--cars") == 0 && i + 1 < argc) data = argv[++i];
        if (strcmp(argv[i], "--verbose") == 0) verbose = 1;
    }
    if (data) ncar = load_cars(data, cars, MAX_CARS);
    if (data && !ncar) fprintf(stderr, "note: no car folders under %s/CARS; identities stay numeric\n", data);

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--cars") == 0) { i++; continue; }
        if (strcmp(argv[i], "--verbose") == 0) continue;
        rejected += print_file(argv[i], cars, ncar);
        shown++;
    }
    for (size_t i = 0; i < ncar; i++) free(cars[i].name);
    free(cars);
    /* A rejected file is still reported in full and does not abort the other arguments, but it does
     * make the run fail: exit 0 while printing REJECTED made the tool useless in a script. The
     * count is capped so a folder full of corrupt saves cannot exit as a signal-looking number. */
    if (!shown) return 1;
    return rejected ? (rejected > 125 ? 125 : rejected) : 0;
}

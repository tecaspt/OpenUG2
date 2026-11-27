/* retail_import_check.c — proof that an imported retail save is an OpenUG2 profile.
 *
 *   build/retail_import_check RETAIL.SAV SCRATCH-ROOT
 *
 * Imports the save (no game code, no game run) and then reads it back through the layers the game
 * itself uses: the front-end profile layer (fep_create / fep_refresh / fep_load / fep_save) and the
 * settings loader (st_profile_load). The three values the brief names — driver name, bank, career
 * stage index — must come back equal to what the retail reader reported for the source file.
 *
 * The load-bearing check is the last one: after the front end has saved the profile again, the whole
 * payload must still equal the retail block B. A profile layer that quietly rewrote a field it does
 * not understand would pass a three-field spot check and fail this.
 *
 * SCRATCH-ROOT is created if missing and is the caller's to clean up; it must not be the real
 * profile directory.
 */
#include "fe_profile.h"
#include "retail_import.h"
#include "retail_save.h"
#include "settings.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int g_checks, g_fail;
#define CHECK(cond, ...) do { g_checks++; if (!(cond)) { g_fail++; \
    printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* Payload addresses of the retail career scalars: the file address minus the 36 bytes of header and
 * block A. Read byte-by-byte, never through a cast, as src/retail_save.c does — these offsets are
 * deliberately not 4-aligned. */
enum { PAY_BANK = 0xA16A - 36, PAY_STAGE = 0xA175 - 36, NAME_FIELD = 32 };

static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* Copies the payload out of the container, re-verifying the framing rather than trusting the offset
 * arithmetic, and returns it malloc'd. PATH is the save file itself — for a profile, the inner
 * root/NAME/NAME that st_profile_path names, not the profile directory. */
static uint8_t *block_b(const char *path, uint32_t size_a) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return NULL; }
    rewind(f);
    size_t n = (size_t)sz;
    uint8_t *d = malloc(n);
    if (!d) { fclose(f); return NULL; }
    if (fread(d, 1, n, f) != n) { free(d); fclose(f); return NULL; }
    fclose(f);
    size_t body = RS_HEADER_SIZE + size_a;
    if (body + ST_PAYLOAD_SIZE > n || memcmp(d, "20CM", 4) != 0 ||
        le32(d + 4) != (uint32_t)n ||
        rs_checksum(d, RS_HEADER_CRC_SPAN) != le32(d + 24) ||
        rs_checksum(d + body, ST_PAYLOAD_SIZE) != le32(d + 20)) {
        free(d);
        return NULL;
    }
    uint8_t *out = malloc(ST_PAYLOAD_SIZE);
    if (out) memcpy(out, d + body, ST_PAYLOAD_SIZE);
    free(d);
    return out;
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: %s RETAIL.SAV SCRATCH-ROOT\n", argv[0]);
        return 2;
    }
    const char *src = argv[1], *root = argv[2];
    if (mkdir(root, 0777) != 0 && errno != EEXIST) { } /* st_profile_save makes it too */

    RetailSave r;
    int rc = rs_load(src, &r);
    CHECK(rc == RS_OK, "the retail save loads: %s", rs_strerror(rc));
    if (rc != RS_OK) return 1;
    CHECK(r.size_b == ST_PAYLOAD_SIZE, "block B is %u, expected %u", r.size_b, ST_PAYLOAD_SIZE);
    if (r.size_b != ST_PAYLOAD_SIZE) return 1;

    size_t n = 0;
    uint8_t *payload = block_b(src, r.size_a);
    CHECK(payload != NULL, "the retail payload re-reads and re-verifies");
    (void)n;
    if (!payload) return 1;

    StProfile prof;
    int irc = ri_stage(&prof, payload);
    CHECK(irc == RI_OK, "staging the payload: %s", ri_strerror(irc));
    if (irc != RI_OK) { free(payload); return 1; }
    const char *name = prof.name;

    /* Write it as an OpenUG2 profile, then drive the front end's own profile layer over it. The
     * profile lives at root/NAME/NAME; every read-back below names that inner file. */
    CHECK(st_profile_save(root, &prof) == ST_OK, "st_profile_save writes the imported profile");
    char written[1200];
    CHECK(st_profile_path(root, name, written, sizeof written) == ST_OK,
          "the written profile's path fits");
    StRegStore store;
    memset(&store, 0, sizeof store);
    CHECK(st_reg_open_memory(&store) == ST_OK, "in-memory profile store opens");

    FeProfile *fep = fep_create(root, &store);
    CHECK(fep != NULL, "fep_create");
    if (!fep) { free(payload); return 1; }
    CHECK(fep->count >= 1, "fep_refresh lists the imported profile (%d)", fep->count);
    int found = 0;
    for (int i = 0; i < fep->count; i++) found |= strcmp(fep->names[i], name) == 0;
    CHECK(found, "the imported profile appears by name in the front-end listing");

    int lrc = fep_load(fep, name);
    CHECK(lrc == ST_OK, "fep_load(\"%s\") -> %d", name, lrc);
    CHECK(!strcmp(fep->value.name, name), "the front end selected \"%s\", expected \"%s\"",
          fep->value.name, name);

    /* The three values the brief asks for, printed from the state the loaders publish. */
    uint32_t fe_bank = 0, fe_stage = 0;
    if (PAY_BANK + 4 <= ST_PAYLOAD_SIZE) fe_bank = le32(fep->value.raw + PAY_BANK);
    if (PAY_STAGE + 4 <= ST_PAYLOAD_SIZE) fe_stage = le32(fep->value.raw + PAY_STAGE);
    printf("front end  fep_load -> name \"%s\"  bank %u  stage %u\n", fep->value.name, fe_bank,
           fe_stage);
    printf("retail     rs_load  -> name \"%s\"  bank %u  stage %u\n", r.name, r.bank, r.stage_index);
    CHECK(!strcmp(fep->value.name, r.name), "name: loader \"%s\" vs retail \"%s\"", fep->value.name,
          r.name);
    CHECK(fe_bank == r.bank, "bank: loader %u vs retail %u", fe_bank, r.bank);
    CHECK(fe_stage == r.stage_index, "stage: loader %u vs retail %u", fe_stage, r.stage_index);

    /* The settings loader, straight from disk, must agree with the front end. */
    StProfile back;
    CHECK(st_profile_load(root, name, &back) == ST_OK, "st_profile_load reads the written file");
    CHECK(!memcmp(back.raw, fep->value.raw, ST_PAYLOAD_SIZE),
          "st_profile_load and fep_load publish the same payload");

    /* Round trip through the front end: a save made by the profile layer must not disturb the bytes
     * it does not understand. The name field is the one the profile layer legitimately owns. */
    CHECK(fep_save(fep) == ST_OK, "fep_save re-writes the imported profile");
    uint8_t *after = block_b(written, 8);
    CHECK(after != NULL, "the written profile re-reads as a valid container");
    if (after) {
        size_t name_diffs = 0, other_diffs = 0, first_other = 0;
        for (size_t i = 0; i < ST_PAYLOAD_SIZE; i++) {
            if (payload[i] == after[i]) continue;
            if (i >= ST_OFF_NAME && i < ST_OFF_NAME + NAME_FIELD) { name_diffs++; continue; }
            if (!other_diffs) first_other = i;
            other_diffs++;
        }
        printf("payload    %u bytes; after the front-end save: %lu byte(s) differ in the name\n"
               "           field, %lu elsewhere\n",
               ST_PAYLOAD_SIZE, (unsigned long)name_diffs, (unsigned long)other_diffs);
        CHECK(other_diffs == 0,
              "%lu payload byte(s) outside the name field changed on the round trip, first at %zu",
              (unsigned long)other_diffs, first_other);
        CHECK(name_diffs == 0, "%lu name-field byte(s) changed although the profile kept its name",
              (unsigned long)name_diffs);
        free(after);
    }

    /* The bytes the front end wrote must equal the retail block B byte for byte — bank and stage
     * included, since they live in the region OpenUG2 does not parse. The name field is the only one
     * the profile layer legitimately owns, and it is compared separately above. A layer that quietly
     * rewrote something it does not understand would pass the three-field spot check above and fail
     * here, which is the reason this step exists. */
    uint8_t *again = block_b(written, 8);
    if (!again) {
        CHECK(0, "cannot re-read the profile the front end saved");
    } else {
        CHECK(!memcmp(payload, again, ST_PAYLOAD_SIZE),
              "after fep_save the payload no longer equals the retail block B");
        printf("payload    after the front-end save: identical to the retail block B\n");
        free(again);
    }

    fep_destroy(fep);
    st_reg_close(&store);
    free(payload);
    printf("retail_import_check: %d checks, %d failed -> %s\n", g_checks, g_fail,
           g_fail ? "FAIL" : "PASS");
    return g_fail ? 1 : 0;
}

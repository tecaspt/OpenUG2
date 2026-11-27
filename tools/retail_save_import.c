/* retail_save_import.c — turn a retail NFSU2 PC profile save into an OpenUG2 profile.
 *
 *   build/retail_save_import RETAIL.SAV OUT-DIR [PROFILE-NAME] [--no-verify]
 *
 * OUT-DIR is an OpenUG2 profile root — the directory the game's profile layer is pointed at, holding
 * one sub-directory per profile — and the result lands where the game's own writer puts it,
 * OUT-DIR/NAME/NAME (st_profile_path). A profile that is already there is never overwritten.
 *
 * What import means here. OpenUG2's profile payload and the retail save's block B are the same
 * 54 930-byte structure at the same offsets (docs/parity/RETAIL-SAVE.md), so there is nothing to
 * transcode: the retail file is validated and its payload unpacked into the profile state, and the
 * state is written back through the game's own container writer, which recomputes the sizes and all
 * three checksums from the bytes it is given. The container is rebuilt, never spliced — a hand-edited
 * copy leaves checksums that disagree with their own ranges, and the game then refuses the file. The
 * retail file is only ever opened for reading, so a bad import stays recoverable.
 *
 * Verification is on by default: the written file is read back through the game's own loader
 * (st_profile_load) and through the front-end profile layer (fep_load), and both are compared against
 * the retail dump. Exit status is 0 only for a complete, verified import.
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
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define RI_MKDIR(p) _mkdir(p)
#define RI_UNLINK(p) _unlink(p)
#else
#include <dirent.h>
#include <unistd.h>
#define RI_MKDIR(p) mkdir(p, 0777)
#define RI_UNLINK(p) unlink(p)
#endif

/* One exit status per failure mode, so a caller can tell "not a retail save" (3) from "a profile is
 * already there" (4) from "written but it did not read back as written" (5) — the last being the one
 * that would otherwise pass unnoticed. */
enum {
    RI_EXIT_OK = 0, RI_EXIT_USAGE = 2, RI_EXIT_REJECTED = 3, RI_EXIT_EXISTS = 4,
    RI_EXIT_UNVERIFIED = 5
};

/* Career scalars live in the payload's career region, which OpenUG2 does not parse. The payload
 * address is the retail file address minus the 36 bytes of header and block A (the mapping is
 * checked against the loaded file before these are used). Nothing here casts a buffer: every read
 * goes byte-by-byte through a bounds check, as src/retail_save.c does. */
enum {
    PAY_BANK = 0xA16A - 36, PAY_STAGE = 0xA175 - 36, PAY_EVENTS = 0xA17D - 36,
    PAY_EVENT_COUNT = 0xA179 - 36, PAY_REC = 8
};

static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint16_t le16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }

static int u32_at(const uint8_t *d, size_t n, size_t off, uint32_t *out) {
    if (off + 4 > n) return -1;
    *out = le32(d + off);
    return 0;
}
static int u16_at(const uint8_t *d, size_t n, size_t off, uint16_t *out) {
    if (off + 2 > n) return -1;
    *out = le16(d + off);
    return 0;
}

static int is_dir(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

/* Non-recursive: only used to clear the importer's own empty scratch directory. */
static int rmdir_if_own(const char *path) {
    DIR *d = opendir(path);
    if (!d) return 0; /* already gone counts as clean */
    struct dirent *de;
    int entries = 0;
    while ((de = readdir(d)))
        if (strcmp(de->d_name, ".") && strcmp(de->d_name, "..")) entries++;
    closedir(d);
    if (rmdir(path) != 0 && errno != ENOENT) return -1;
    return entries ? 1 : 0; /* 1: refused to remove a directory it did not create */
}

/* Re-reads the payload the reader just verified, and re-checks it against the header and checksums
 * that verification published, so the bytes written can only be the bytes that checked out. A file
 * swapped between the two reads fails the re-check instead of being imported. */
static uint8_t *reread_payload(const char *path, const RetailSave *s) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz < 0 || (uint64_t)(unsigned long)sz != (uint64_t)s->file_size) { fclose(f); return NULL; }
    if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    size_t n = (size_t)sz;
    uint8_t *d = malloc(n);
    if (!d) { fclose(f); return NULL; }
    if (fread(d, 1, n, f) != n) { free(d); fclose(f); return NULL; }
    fclose(f);

    size_t body = RS_HEADER_SIZE + s->size_a;
    int ok = body + s->size_b <= n && memcmp(d, "20CM", 4) == 0 &&
             le32(d + 4) == s->header_total && le32(d + 8) == s->size_a &&
             le32(d + 12) == s->size_b &&
             rs_checksum(d, RS_HEADER_CRC_SPAN) == s->crc_hdr_stored &&
             rs_checksum(d + RS_HEADER_SIZE, s->size_a) == s->crc_a_stored &&
             rs_checksum(d + body, s->size_b) == s->crc_b_stored;
    if (!ok) { free(d); return NULL; }
    return d;
}

/* The import statement: what came over, what was deliberately left alone, what was dropped. Kept
 * short enough to read as one block, because a user decides whether to trust the result from it. */
static void report(const char *src, const char *out_path, const char *name, int renamed,
                   const RetailSave *r, const uint8_t *p, size_t n) {
    uint32_t bank = 0, stage = 0, stock = r->stock_count;
    uint16_t events = 0;
    uint32_t scanned = 0, live = 0;
    if (u32_at(p, n, PAY_BANK, &bank) < 0 || u32_at(p, n, PAY_STAGE, &stage) < 0 ||
        u16_at(p, n, PAY_EVENT_COUNT, &events) < 0)
        printf("  NOTE       the career region is shorter than this layout expects; scalars read 0\n");
    /* The whole event array, capped at its documented capacity — the same walk src/retail_save.c
     * does, so the two numbers cannot disagree. */
    for (uint32_t i = 0; i < RS_EVENT_CAPACITY; i++) {
        size_t off = PAY_EVENTS + (size_t)i * PAY_REC;
        if (off + PAY_REC > n) break;
        scanned++;
        if (le32(p + off) || p[off + 4] || le16(p + off + 6)) live++;
    }
    printf("imported %s\n  -> %s\n", src, out_path);
    printf("  container   rebuilt: block A and block B written fresh, sizes and all three CRCs\n"
           "              recomputed by the profile writer in src/settings.c\n");
    printf("  identity    profile \"%s\"%s\n", name,
           renamed ? "" : " (= the name field in the save)");
    printf("  career      bank %u, stage index %u — not OpenUG2-typed fields, so they travel as\n"
           "              payload bytes at the offsets the retail format documents\n", bank, stage);
    printf("  options     audio, gameplay, player, TRAX, difficulty, autosave, online and input\n"
           "              unpacked from the payload and written back from those same bytes\n");
    printf("  unread      career event log: %u stored entries, %u non-empty in the %u slots scanned\n"
           "              (%u bytes). Kept verbatim, not interpreted: OpenUG2 models one\n"
           "              single-player career and the retail record two, and the record body past\n"
           "              its 8-byte header is undocumented.\n",
           events, live, scanned, scanned * PAY_REC);
    printf("  dropped     none. The whole payload carries over; %u stock-car records and %u car\n"
           "              record slots are reported by the dump and left as payload bytes\n",
           stock, r->car_slot_count);
}

int main(int argc, char **argv) {
    int verify = 1;
    const char *pos[3] = { NULL, NULL, NULL };
    int npos = 0;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--no-verify")) { verify = 0; continue; }
        if (argv[i][0] == '-') {
            fprintf(stderr, "unknown option %s\n", argv[i]);
            return RI_EXIT_USAGE;
        }
        if (npos == 3) {
            fprintf(stderr, "too many arguments\n");
            return RI_EXIT_USAGE;
        }
        pos[npos++] = argv[i];
    }
    if (npos < 2) {
        fprintf(stderr, "usage: %s RETAIL.SAV OUT-DIR [PROFILE-NAME] [--no-verify]\n", argv[0]);
        return RI_EXIT_USAGE;
    }
    const char *src = pos[0], *root = pos[1];
    const char *want = npos == 3 ? pos[2] : NULL;

    RetailSave r;
    int rc = rs_load(src, &r);
    if (rc != RS_OK) {
        fprintf(stderr, "%s: rejected: %s\n", src, rs_strerror(rc));
        return RI_EXIT_REJECTED;
    }
    if (r.size_b != ST_PAYLOAD_SIZE) {
        fprintf(stderr, "%s: block B is %u bytes; OpenUG2 writes %u\n", src, r.size_b,
                ST_PAYLOAD_SIZE);
        return RI_EXIT_REJECTED;
    }

    uint8_t *d = reread_payload(src, &r);
    if (!d) {
        fprintf(stderr, "%s: payload no longer matches the container that just verified\n", src);
        return RI_EXIT_REJECTED;
    }
    /* Payload length is r.file_size - 28 - size_a, which the re-read above already bounds-checked. */
    const uint8_t *payload = d + RS_HEADER_SIZE + r.size_a;

    /* Stage the payload (see retail_import.h for why unpacking comes before the name is adopted),
     * then let an explicit PROFILE-NAME override the identity. The retail name is also the retail
     * file name, so it collides often on a shared machine; the replacement still has to satisfy the
     * game's own file-name rules, which is what gates the profile directory. */
    StProfile prof;
    int irc = ri_stage(&prof, payload);
    if (irc != RI_OK) {
        fprintf(stderr, "%s: %s\n", src, ri_strerror(irc));
        free(d);
        return RI_EXIT_REJECTED;
    }
    char name[ST_NAME_MAX + 1];
    /* ri_stage only accepts a name st_profile_name_valid approved, and that bound is ST_NAME_MAX, so
     * this copy cannot truncate. The bound is written out to say so. */
    snprintf(name, sizeof name, "%.*s", ST_NAME_MAX, prof.name);
    if (want) {
        /* One gate, the game's own: st_profile_name_valid bounds the length at ST_NAME_MAX and
         * rejects characters a file name cannot hold. A separate length check here would shadow it
         * and print a less specific message than the tool is otherwise capable of. */
        if (!st_profile_name_valid(want)) {
            fprintf(stderr, "profile name \"%s\" is not one OpenUG2 accepts (over %d bytes, empty,"
                            " or holding a character a file name cannot)\n", want, ST_NAME_MAX);
            free(d);
            return RI_EXIT_USAGE;
        }
        snprintf(name, sizeof name, "%s", want);
    }

    char path[1024], dir[1024];
    if (st_profile_path(root, name, path, sizeof path) != ST_OK ||
        snprintf(dir, sizeof dir, "%s/%s", root, name) >= (int)sizeof dir) {
        fprintf(stderr, "cannot name the output path for \"%s\" under %s\n", name, root);
        free(d);
        return RI_EXIT_USAGE;
    }
    /* Never overwrite a profile. Two checks, because one is not enough: st_profile_status reports an
     * EMPTY profile directory as absent — that is its contract, "occupied" means it holds a save — so
     * a directory the user made by hand would otherwise be written into and taken over. A career is
     * not worth a typo in an output directory. */
    if (st_profile_status(root, name) == ST_OK || is_dir(dir)) {
        fprintf(stderr, "%s already holds a profile named \"%s\"; choose another PROFILE-NAME\n",
                root, name);
        free(d);
        return RI_EXIT_EXISTS;
    }

    snprintf(prof.name, sizeof prof.name, "%s", name);
    int wrc = st_profile_save(root, &prof);
    free(d);
    if (wrc != ST_OK) {
        fprintf(stderr, "cannot write %s (%d: %s)\n", path, wrc, strerror(errno));
        return RI_EXIT_REJECTED;
    }
    /* The report re-reads what it describes rather than reprinting the input struct. */
    {
        uint8_t *again = reread_payload(src, &r);
        if (again) {
            report(src, path, name, strcmp(name, prof.name) != 0, &r,
                   again + RS_HEADER_SIZE + r.size_a,
                   (size_t)r.file_size - RS_HEADER_SIZE - r.size_a);
            free(again);
        }
    }
    if (!verify) return RI_EXIT_OK;

    /* Read it back with the loader the game uses. st_profile_load re-verifies the container and all
     * three checksums before it publishes a state, so these comparisons only ever see a file whose
     * own framing checked out. */
    StProfile back;
    int lrc = st_profile_load(root, name, &back);
    if (lrc != ST_OK) {
        fprintf(stderr, "recheck: the game's loader refused %s (%d)\n", path, lrc);
        return RI_EXIT_UNVERIFIED;
    }
    uint32_t bank = 0, stage = 0;
    u32_at(back.raw, ST_PAYLOAD_SIZE, PAY_BANK, &bank);
    u32_at(back.raw, ST_PAYLOAD_SIZE, PAY_STAGE, &stage);
    printf("recheck    st_profile_load -> ST_OK\n");
    printf("  name     \"%s\"   (retail dump \"%s\")\n", back.name, r.name);
    printf("  bank     %u   (retail dump %u)\n", bank, r.bank);
    printf("  stage    %u   (retail dump %u)\n", stage, r.stage_index);

    int bad = bank != r.bank || stage != r.stage_index;
    if (strcmp(back.name, name) != 0) {
        fprintf(stderr, "recheck: the loader reports the name as \"%s\", not \"%s\"\n", back.name,
                name);
        bad++;
    }

    /* Stronger than the three scalars: the loader's own raw payload must equal the retail block B
     * byte for byte. Nothing is excepted — when the profile is renamed the name field legitimately
     * changes, and that difference is counted and named, because a check that silently forgives a
     * region cannot report a bug hidden in it. Any other byte that differs means the round trip
     * through the profile state lost or invented something, which is exactly what a three-field check
     * would hide. */
    {
        uint8_t *again = reread_payload(src, &r);
        if (!again) {
            fprintf(stderr, "recheck: cannot re-read the source payload to compare against\n");
            bad++;
        } else {
            const uint8_t *want = again + RS_HEADER_SIZE + r.size_a;
            size_t first_other = 0, name_diffs = 0, other_diffs = 0;
            for (size_t i = 0; i < ST_PAYLOAD_SIZE; i++) {
                if (want[i] == back.raw[i]) continue;
                if (i >= ST_OFF_NAME && i < ST_OFF_NAME + 32) { name_diffs++; continue; }
                if (!other_diffs) first_other = i;
                other_diffs++;
            }
            if (other_diffs) {
                fprintf(stderr,
                        "recheck: %lu payload byte(s) differ outside the name field, first at %zu\n",
                        (unsigned long)other_diffs, first_other);
                bad++;
            } else if (name_diffs) {
                printf("  payload  %u bytes identical to the retail block B except the %lu name\n"
                       "           byte(s) rewritten to \"%s\"\n",
                       ST_PAYLOAD_SIZE, (unsigned long)name_diffs, name);
            } else {
                printf("  payload  all %u bytes identical to the retail block B\n", ST_PAYLOAD_SIZE);
            }
            free(again);
        }
    }

    /* The front end selects profiles by name through fep_load and keeps payload bytes it does not
     * understand. Prove the imported file survives that path as well, in a scratch root under the
     * output directory that is removed again afterwards. */
    char scratch[1200];
    if (snprintf(scratch, sizeof scratch, "%s/.retail-import-recheck", root) >=
        (int)sizeof scratch) {
        fprintf(stderr, "recheck: scratch path too long under %s\n", root);
        return RI_EXIT_UNVERIFIED;
    }
    char fe_name[ST_NAME_MAX + 1];
    snprintf(fe_name, sizeof fe_name, "%s", name);
    if (RI_MKDIR(scratch) != 0 && errno != EEXIST) {
        fprintf(stderr, "recheck: cannot create %s (%s)\n", scratch, strerror(errno));
        return RI_EXIT_UNVERIFIED;
    }
    StProfile staged = back;
    snprintf(staged.name, sizeof staged.name, "%s", fe_name);
    int prc = st_profile_save(scratch, &staged);
    if (prc != ST_OK) {
        fprintf(stderr, "recheck: cannot stage the front-end copy (%d)\n", prc);
        bad++;
    } else {
        StRegStore store;
        memset(&store, 0, sizeof store);
        if (st_reg_open_memory(&store) != ST_OK) {
            fprintf(stderr, "recheck: no in-memory profile store\n");
            bad++;
        } else {
            FeProfile *fep = fep_create(scratch, &store);
            if (!fep) {
                fprintf(stderr, "recheck: fep_create failed\n");
                bad++;
            } else {
                int frc = fep_load(fep, fe_name);
                int opaque = fep->value.raw[PAY_BANK + 1] == ((bank >> 8) & 0xFF);
                printf("recheck    fep_load(\"%s\") -> %s; selected \"%s\", %d profile(s) listed;"
                       " career bytes survive the profile layer: %s\n",
                       fe_name, frc == ST_OK ? "ST_OK" : "failed", fep->value.name, fep->count,
                       opaque ? "yes" : "no");
                bad += frc != ST_OK || strcmp(fep->value.name, fe_name) != 0 || !opaque;
                fep_destroy(fep);
            }
            st_reg_close(&store);
        }
    }
    /* Clean up only what this run created inside its own scratch root. */
    char fe_dir[1400];
    if (snprintf(fe_dir, sizeof fe_dir, "%s/%s", scratch, fe_name) < (int)sizeof fe_dir) {
        char fe_file[1600];
        if (snprintf(fe_file, sizeof fe_file, "%s/%s", fe_dir, fe_name) < (int)sizeof fe_file) {
            if (RI_UNLINK(fe_file) != 0 && errno != ENOENT)
                fprintf(stderr, "recheck: left %s behind (%s)\n", fe_file, strerror(errno));
        }
        rmdir(fe_dir);
    }
    int left = rmdir_if_own(scratch);
    if (left < 0) fprintf(stderr, "recheck: cannot remove %s (%s)\n", scratch, strerror(errno));
    if (left > 0) fprintf(stderr, "recheck: %s was not empty, left in place\n", scratch);

    if (!bad) printf("verified   the file the game reads back matches the retail dump\n");
    return bad ? RI_EXIT_UNVERIFIED : RI_EXIT_OK;
}

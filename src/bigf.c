#include "data_path.h"
/* bigf.c — see bigf.h for the BIG4 layout this reads. */
#include "bigf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void fail(Bigf *a, const char *why)
{
    snprintf(a->error, sizeof(a->error), "%s", why);
}

/* The entry index starts at byte 16, which is also where a header of the shape
 * "index start / index size" would put its own words; see bigf.h. */
#define BIGF_TABLE_OFF 16

/* Walks the `count` records that begin at BIGF_TABLE_OFF, each of them
 * [BE offset][BE size][NUL-terminated path] with no alignment padding, and range-checks
 * every entry. Returns 1 on success; on failure a->error says why.
 *
 * A path's length is arbitrary, so a wrong stride cannot be spotted structurally — it
 * only shows up as a range that does not fit. That is why every field is validated
 * against the archive's own size instead of trusted, and why the error names the failure
 * rather than returning a half-read table. The desyncs this catches, all observed while
 * pinning the geometry down: reading the name before the integers yields fragments of the
 * real paths ("eech/UG2_Speech.big"); padding the stride yields ranges past end of file. */
static int walk_table(Bigf *a, uint32_t count, uint32_t hsize)
{
    size_t pos = BIGF_TABLE_OFF;
    uint32_t i;

    for (i = 0; i < count; i++) {
        size_t name_at, end;

        if (pos + 8 > a->file_len) { fail(a, "entry index runs past end of file"); return 0; }
        a->entries[i].off  = be32(a->file + pos);
        a->entries[i].size = be32(a->file + pos + 4);

        name_at = pos + 8;
        end = name_at;
        while (end < a->file_len && a->file[end] != 0) end++;
        if (end >= a->file_len) { fail(a, "unterminated entry path in index"); return 0; }
        if (end == name_at) { fail(a, "empty entry path in index"); return 0; }
        if (end - name_at >= BIGF_NAME_MAX) { fail(a, "entry path too long"); return 0; }
        for (size_t k = name_at; k < end; k++) {
            /* Real paths are printable ASCII; anything else means the walk left the index. */
            if (a->file[k] < 0x20 || a->file[k] >= 0x7f) {
                fail(a, "non-printable byte in entry path");
                return 0;
            }
        }
        memcpy(a->entries[i].name, a->file + name_at, end - name_at);
        a->entries[i].name[end - name_at] = 0;
        pos = end + 1;                       /* tight: the next pair follows the NUL */

        if (a->entries[i].size == 0) { fail(a, "zero-sized entry"); return 0; }
        if ((uint64_t)a->entries[i].off + a->entries[i].size > a->file_len) {
            fail(a, "entry range lies past end of file");
            return 0;
        }
        if (a->entries[i].off < hsize) { fail(a, "entry lies inside the header"); return 0; }
    }

    /* Retail stores entries in offset order and never overlaps them; enforcing it turns a
     * silently shifted walk into a refusal. */
    for (i = 1; i < count; i++) {
        uint64_t prev = (uint64_t)a->entries[i - 1].off + a->entries[i - 1].size;
        if (a->entries[i].off < prev) { fail(a, "entry ranges overlap or are unordered"); return 0; }
    }

    a->count = count;
    return 1;
}

int bigf_open_mem(Bigf *a, const void *data, size_t len)
{
    const unsigned char *p = data;
    uint32_t count, hsize;

    a->file = NULL;
    a->file_len = 0;
    a->count = 0;
    a->entries = NULL;
    a->error[0] = 0;

    if (!data || len < 28) { fail(a, "archive too small to hold a BIG4 header"); return 0; }
    if (memcmp(p, "BIG4", 4) != 0) { fail(a, "not a BIG4 archive"); return 0; }

    a->file = malloc(len);
    if (!a->file) { fail(a, "out of memory"); return 0; }
    memcpy(a->file, data, len);
    a->file_len = len;

    if (be32(p + 4) > len) { fail(a, "declared archive size exceeds file size"); goto bail; }
    count = be32(p + 8);
    hsize = be32(p + 12);
    if (count == 0 || count > 4096) { fail(a, "implausible entry count"); goto bail; }
    /* Retail: header size == the first entry's offset (320), and the index itself lives
     * inside [16, header size). */
    if (hsize < BIGF_TABLE_OFF || hsize > len) { fail(a, "implausible header size"); goto bail; }

    a->entries = calloc(count, sizeof(*a->entries));
    if (!a->entries) { fail(a, "out of memory"); goto bail; }
    if (!walk_table(a, count, hsize)) goto bail;
    return 1;
bail:
    free(a->entries);
    a->entries = NULL;
    free(a->file);
    a->file = NULL;
    a->file_len = 0;
    return 0;
}

int bigf_open_file(Bigf *a, const char *path)
{
    FILE *f;
    long sz;
    void *buf;
    int ok;

    a->file = NULL;
    a->file_len = 0;
    a->count = 0;
    a->entries = NULL;
    a->error[0] = 0;

    f = n2_data_fopen(path, "rb");
    if (!f) { snprintf(a->error, sizeof(a->error), "cannot open %s", path); return 0; }
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); fail(a, "cannot seek"); return 0; }
    sz = ftell(f);
    if (sz < 0) { fclose(f); fail(a, "cannot size file"); return 0; }
    rewind(f);
    buf = malloc((size_t)sz);
    if (!buf) { fclose(f); fail(a, "out of memory"); return 0; }
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf); fclose(f); fail(a, "short read"); return 0;
    }
    fclose(f);

    ok = bigf_open_mem(a, buf, (size_t)sz);
    free(buf);
    return ok;
}

int bigf_find(const Bigf *a, const char *path)
{
    uint32_t i;

    if (!path) return -1;
    for (i = 0; i < a->count; i++)
        if (strcmp(a->entries[i].name, path) == 0) return (int)i;
    return -1;
}

int bigf_entry_ok(const Bigf *a, int i)
{
    if (i < 0 || (uint32_t)i >= a->count) return 0;
    if ((uint64_t)a->entries[i].off + a->entries[i].size > a->file_len) return 0;
    return 1;
}

int bigf_read_entry(const Bigf *a, int i, void *dst, size_t len)
{
    size_t n;

    if (!dst || len == 0 || !bigf_entry_ok(a, i)) return -1;
    n = a->entries[i].size;
    if (n > len) n = len;
    memcpy(dst, a->file + a->entries[i].off, n);
    return (int)n;
}

void bigf_close(Bigf *a)
{
    free(a->entries);
    free(a->file);
    a->entries = NULL;
    a->file = NULL;
    a->count = 0;
    a->file_len = 0;
}

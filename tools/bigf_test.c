/* bigf_test.c — synthetic BIG4 archive test for src/bigf.[ch]: no game data of any kind.
 *
 * Builds archive images in memory (a retail-shaped one plus damaged variants), writes one
 * to a temporary file so bigf_open_file() is exercised too, and checks the listing, the
 * lookups and the reads against what was written.
 *
 * Build and run:  make bigf-test
 */
#include "bigf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HEADER_SIZE 320          /* retail header size, == the first entry's offset */
#define TABLE_OFF   16           /* retail index start; overlaps the header's tail */

static int fails;

static void check(int ok, const char *what)
{
    printf("%-58s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

typedef struct Item { const char *path; const char *body; } Item;

/* --- archive builder ------------------------------------------------------------- */

static void put_be32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

typedef struct { unsigned char *img; size_t len; } Img;

static void push(Img *im, const void *src, size_t n)
{
    unsigned char *p = realloc(im->img, im->len + n);
    if (!p) { fprintf(stderr, "bigf_test: out of memory\n"); exit(1); }
    memcpy(p + im->len, src, n);
    im->img = p;
    im->len += n;
}

static void push_be32(Img *im, uint32_t v)
{
    unsigned char w[4];
    put_be32(w, v);
    push(im, w, 4);
}

static void push_zeros(Img *im, size_t n)
{
    static const unsigned char z[4] = { 0, 0, 0, 0 };
    while (n) {
        size_t k = n > 4 ? 4 : n;
        push(im, z, k);
        n -= k;
    }
}

/* Byte length of one index record: the offset/size pair plus the path and its NUL, with
 * no alignment padding — matching what bigf.c walks. */
static size_t record_len(const char *path) { return 8 + strlen(path) + 1; }

static void emit_record(Img *im, const char *path, uint32_t off, uint32_t size)
{
    push_be32(im, off);
    push_be32(im, size);
    push(im, path, strlen(path) + 1);
}

/* Builds a BIG4 image holding items at retail geometry: the four header words, then
 * `count` index records from byte TABLE_OFF, NUL padding up to HEADER_SIZE, then the
 * bodies laid out back to back with retail-sized gaps. Pass 1 writes placeholder
 * offsets, pass 2 patches in the real ones, so the index offsets are never hand-computed
 * and a reader bug cannot be masked by a matching builder bug. Fills offs/sizes.
 * Caller frees. */
static unsigned char *build(Item *items, int n, size_t *out_len,
                            uint32_t *offs, uint32_t *sizes)
{
    Img im = { NULL, 0 };
    size_t pos;
    int i;

    push(&im, "BIG4", 4);
    push_be32(&im, 0);                 /* total size, patched at the end */
    push_be32(&im, (uint32_t)n);
    push_be32(&im, HEADER_SIZE);

    for (i = 0; i < n; i++) {
        sizes[i] = (uint32_t)strlen(items[i].body);
        offs[i] = 0;                   /* real offsets written in pass 2 */
        emit_record(&im, items[i].path, offs[i], sizes[i]);
    }
    if (im.len > HEADER_SIZE) { fprintf(stderr, "bigf_test: index overruns header\n"); exit(1); }
    push_zeros(&im, HEADER_SIZE - im.len);

    for (i = 0; i < n; i++) {
        offs[i] = (uint32_t)im.len;
        push(&im, items[i].body, strlen(items[i].body));
        if (i + 1 < n) push_zeros(&im, 44);   /* retail pads between entries */
    }

    pos = TABLE_OFF;
    for (i = 0; i < n; i++) {
        put_be32(im.img + pos, offs[i]);
        pos += record_len(items[i].path);
    }

    put_be32(im.img + 4, (uint32_t)im.len);
    *out_len = im.len;
    return im.img;
}

/* --- tests ---------------------------------------------------------------------- */

/* Paths are deliberately retail-length (21 and 27 characters): the stride is name-driven,
 * so short test names would not exercise the same arithmetic. */
static Item items[] = {
    { "speech/A_Test_Line.evt",  "\x03\x11\x3c\x07" "evt-body" },
    { "speech/A_Test_Line.idx",  "idx-body-longer-than-eight" },
    { "pfdata/A_Test_Track.mpw", "SCHl0123456789" },
    { "pfdata/A_Test_Track.mpf", "xDFP mpf body" },
};
#define NITEMS ((int)(sizeof items / sizeof items[0]))

static void roundtrip(const Bigf *a, const uint32_t *offs, const uint32_t *sizes,
                      const char *label)
{
    char what[160];
    int i;

    snprintf(what, sizeof what, "%s: %d entries listed", label, NITEMS);
    check(a->count == (uint32_t)NITEMS, what);
    check(a->entries[0].off == HEADER_SIZE, "  ...the first entry starts at header size");
    for (i = 0; i < NITEMS; i++) {
        unsigned char buf[512];
        int got, k = bigf_find(a, items[i].path);

        snprintf(what, sizeof what, "%s: find(\"%s\")", label, items[i].path);
        check(k == i, what);
        if (k != i) continue;
        snprintf(what, sizeof what, "%s: name[%d] round-trips", label, i);
        check(strcmp(a->entries[k].name, items[i].path) == 0, what);
        snprintf(what, sizeof what, "%s: off/size[%d] match the builder", label, i);
        check(a->entries[k].off == offs[i] && a->entries[k].size == sizes[i], what);
        snprintf(what, sizeof what, "%s: entry_ok[%d]", label, i);
        check(bigf_entry_ok(a, k), what);
        got = bigf_read_entry(a, k, buf, sizeof buf);
        snprintf(what, sizeof what, "%s: read_entry[%d] returns the body", label, i);
        check(got == (int)sizes[i] && memcmp(buf, items[i].body, sizes[i]) == 0, what);
    }
    check(bigf_find(a, "no/such.file") == -1, "find() of a missing path is -1");
    check(bigf_read_entry(a, 0, NULL, 16) == -1, "read_entry() rejects a null dst");
    check(bigf_entry_ok(a, NITEMS) == 0, "entry_ok() rejects an out-of-range index");
    {
        unsigned char dst[16];
        memset(dst, 0xa5, sizeof dst);
        check(bigf_read_entry(a, -1, dst, sizeof dst) == -1, "read_entry() rejects a bad index");
        check(dst[0] == 0xa5, "  ...leaving dst untouched");
        check(bigf_read_entry(a, 0, dst, 4) == 4, "read_entry() truncates to dst capacity");
        check(memcmp(dst, items[0].body, 4) == 0, "  ...from the start of the body");
    }
}

static void test_listing(void)
{
    uint32_t offs[NITEMS], sizes[NITEMS];
    size_t len;
    unsigned char *img = build(items, NITEMS, &len, offs, sizes);
    Bigf a;

    check(bigf_open_mem(&a, img, len), "image opens");
    if (a.count) roundtrip(&a, offs, sizes, "in-memory");
    bigf_close(&a);
    free(img);
}

/* Writes the image to disk and re-opens it through bigf_open_file(). */
static void test_open_file(void)
{
    uint32_t offs[NITEMS], sizes[NITEMS];
    size_t len;
    unsigned char *img = build(items, NITEMS, &len, offs, sizes);
    const char *path = "build/bigf_test.viv";
    Bigf a;
    FILE *f = fopen(path, "wb");

    if (!f) { check(0, "can write build/bigf_test.viv"); free(img); return; }
    fwrite(img, 1, len, f);
    fclose(f);
    check(bigf_open_file(&a, path), "bigf_open_file() reads it back");
    if (a.count) roundtrip(&a, offs, sizes, "on-disk");
    bigf_close(&a);
    remove(path);
    free(img);
}

/* Where record i begins inside the image built by build(). */
static size_t record_at(Item *items, int i)
{
    size_t pos = TABLE_OFF;
    int k;
    for (k = 0; k < i; k++) pos += record_len(items[k].path);
    return pos;
}

/* Header/index damage must be refused, not trusted. */
static void test_rejects(void)
{
    uint32_t offs[NITEMS], sizes[NITEMS];
    size_t len;
    unsigned char *img;
    Bigf a;

    img = build(items, NITEMS, &len, offs, sizes);
    check(!bigf_open_mem(&a, img, 100), "a truncated image is refused");
    check(a.error[0] != 0, "  ...and says why");
    bigf_close(&a);

    img[0] = 'X';
    check(!bigf_open_mem(&a, img, len), "a wrong magic is refused");
    bigf_close(&a);
    free(img);

    img = build(items, NITEMS, &len, offs, sizes);
    put_be32(img + 4, (uint32_t)len + 1);            /* declared past EOF */
    check(!bigf_open_mem(&a, img, len), "a total size past EOF is refused");
    bigf_close(&a);
    free(img);

    img = build(items, NITEMS, &len, offs, sizes);
    put_be32(img + 8, 400000u);                      /* absurd entry count */
    check(!bigf_open_mem(&a, img, len), "an absurd entry count is refused");
    bigf_close(&a);
    free(img);

    img = build(items, NITEMS, &len, offs, sizes);
    put_be32(img + 12, 8);                           /* header size inside the index */
    check(!bigf_open_mem(&a, img, len), "a header size below the index is refused");
    bigf_close(&a);
    free(img);

    /* An entry whose range runs past the image, and one that lands back in the header. */
    img = build(items, NITEMS, &len, offs, sizes);
    put_be32(img + record_at(items, 2) + 4, (uint32_t)len + 1000);
    check(!bigf_open_mem(&a, img, len), "an entry range past EOF is refused");
    bigf_close(&a);
    free(img);

    img = build(items, NITEMS, &len, offs, sizes);
    put_be32(img + record_at(items, 3), 4);
    check(!bigf_open_mem(&a, img, len), "an entry inside the header is refused");
    bigf_close(&a);
    free(img);

    /* Overlapping ranges: the walk stays in bounds, so only the ordering check catches it. */
    img = build(items, NITEMS, &len, offs, sizes);
    put_be32(img + record_at(items, 1), offs[0]);
    check(!bigf_open_mem(&a, img, len), "overlapping entry ranges are refused");
    bigf_close(&a);
    free(img);

    /* A record whose path bytes are not printable means the walk left the index. */
    img = build(items, NITEMS, &len, offs, sizes);
    memset(img + record_at(items, 1) + 8, 0x01, 4);
    check(!bigf_open_mem(&a, img, len), "a non-printable path is refused");
    bigf_close(&a);
    free(img);

    check(!bigf_open_file(&a, "build/no-such-archive.viv"), "a missing file is refused");
    bigf_close(&a);
}

/* A path whose terminator sits past the end of the image must not walk off the buffer. */
static void test_unterminated(void)
{
    uint32_t offs[NITEMS], sizes[NITEMS];
    size_t len;
    unsigned char *img = build(items, NITEMS, &len, offs, sizes);
    Bigf a;
    size_t pos = record_at(items, NITEMS - 1);
    size_t name_at = pos + 8;

    /* Blank the last record's integers and rewrite its path as printable text whose NUL
     * lands beyond the image, so the scan for the terminator is what runs off the end.
     * The old NUL has to move, otherwise the record still parses as a short path. */
    put_be32(img + pos, offs[NITEMS - 1]);
    put_be32(img + pos + 4, sizes[NITEMS - 1]);
    memset(img + name_at, 'x', len - name_at);
    check(!bigf_open_mem(&a, img, len), "an unterminated path is refused");
    bigf_close(&a);
    free(img);

    /* Positive control so the check above is about the missing terminator and not about
     * the fill bytes: the same image with a valid final record must open. Retail is not a
     * test fixture, so this is what proves a well-formed tight-stride index is accepted. */
    img = build(items, NITEMS, &len, offs, sizes);
    check(bigf_open_mem(&a, img, len), "a well-formed index still opens");
    check(a.count == (uint32_t)NITEMS, "  ...listing every entry");
    bigf_close(&a);
    free(img);
}

/* A record of all zeros must not be read as an entry with an empty path. */
static void test_zero_record(void)
{
    uint32_t offs[NITEMS], sizes[NITEMS];
    size_t len;
    unsigned char *img = build(items, NITEMS, &len, offs, sizes);
    Bigf a;

    memset(img + record_at(items, 1), 0, record_len(items[1].path));
    check(!bigf_open_mem(&a, img, len), "an all-zero index record is refused");
    bigf_close(&a);
    free(img);
}

int main(void)
{
    printf("bigf_test: synthetic BIG4 archive, no game data\n");
    test_listing();
    test_open_file();
    test_rejects();
    test_unterminated();
    test_zero_record();
    printf("bigf_test: %d failure(s)\n", fails);
    return fails != 0;
}

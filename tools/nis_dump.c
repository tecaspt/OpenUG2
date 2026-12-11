/* nis_dump.c — reads a retail `NIS/Scene_*_BundleB.bun` cutscene bundle and prints what its chunk
 * tree actually says: every chunk id (size, count, nesting), the animation banks and what they
 * animate, the scene record, the resource blobs, and every float triple that lands near a world
 * position you name (the airport spawn is 1695.2,-883.6,53.5). Reads only; writes only to stdout.
 *
 *   ./build/nis_dump <bundle.bun> [more.bun ...] [--near X Y Z] [--radius R]
 *                    [--strings] [--all] [-v]
 *   ./build/nis_dump --selftest
 *
 * A bundle is a plain `.BIN` chunk stream (docs/FORMATS.md, "Chunk container"), so the walk is
 * `asset_chunks_walk`: u32 tag + u32 payload size, top nibble 0x8 means "the payload is more
 * chunks". Three payload families live in that stream. Each is identified by reading its bytes, not
 * by trusting the tag, because a wrong reading must fail loudly rather than print plausible noise:
 *
 *   - ELF32 relocatable (LSB, EM_MIPS) whose `.symtab` names its symbols `__AnimationBank:::bank`,
 *     `__Skeleton:::x`, `__Bone:::x`. Tags 0x00e34010 (light/property banks) and 0x00e34009 (skinned
 *     character banks).
 *   - Scene record: container 0x80037020 with one 0x00037030 leaf that carries the bundle's own id,
 *     five small integers and a display label, plus 0x00037040 siblings.
 *   - Resource blobs, tag 0xb3300000: bulk binary that carries a header and printable asset paths.
 *
 * What the banks' key payloads mean is NOT decoded (see docs/parity/M9-NIS.md), so this tool prints
 * their shape and refuses to guess numbers from them. The float sweep is separate and honest: it
 * reports triples that look like world coordinates and where they sit.
 *
 * Nothing here was read from a game executable, a disassembly or a third-party decoder. The ELF and
 * symbol layouts are the published System V ABI ones. Claims and open questions: docs/parity/M9-NIS.md.
 */
#include "asset_chunks.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define MAX_IDS     96
#define MAX_BLOBS   64
#define MAX_HITS    400
#define MAX_SCENES    4
#define MAX_SYM      512

/* ------------------------------------------------------------------ id census */

typedef struct { uint32_t tag; long count, bytes; int max_depth; } IdStat;
typedef struct { IdStat v[MAX_IDS]; int n, overflow; } IdCensus;

static void census_add(IdCensus *c, uint32_t tag, long size, int depth)
{
    int i;
    if (!tag) return;
    for (i = 0; i < c->n; i++) {
        if (c->v[i].tag == tag) {
            c->v[i].count++;
            c->v[i].bytes += size;
            if (depth > c->v[i].max_depth) c->v[i].max_depth = depth;
            return;
        }
    }
    if (c->n == MAX_IDS) { c->overflow = 1; return; }
    c->v[c->n++] = (IdStat){ tag, 1, size, depth };
}

static int cmp_id(const void *a, const void *b)
{
    const IdStat *x = a, *y = b;
    return x->tag < y->tag ? -1 : x->tag > y->tag ? 1 : 0;
}

/* -------------------------------------------------------------------- options */

typedef struct {
    int verbose, strings, show_all;
    int near_on;
    float nx, ny, nz, radius;
    long name_limit;
} Opts;

static void opts_default(Opts *o)
{
    memset(o, 0, sizeof *o);
    o->radius = 600.0f;
    o->name_limit = 40;
}

/* -------------------------------------------------------------- byte helpers */

static uint32_t rd32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t rd16(const unsigned char *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

static float rdf(const unsigned char *p)
{
    uint32_t v = rd32(p);
    float f;
    memcpy(&f, &v, sizeof f);
    return f;
}

static double fmag(float f) { return f < 0.0f ? -(double)f : (double)f; }

static int finite_f(float f)
{
    uint32_t v;
    memcpy(&v, &f, sizeof v);
    return (v & 0x7f800000u) != 0x7f800000u;
}

/* A float that could be a world coordinate: finite, not a fraction (the banks' own floats are
 * quaternions/weights/times that stay at or below 1), not a wild exponent. A screen, not a proof. */
static int coord_like(float f)
{
    double a = fmag(f);
    return finite_f(f) && a > 1.0 && a < 100000.0;
}

static int printable_run(const unsigned char *p, long n, int min)
{
    long i, run = 0, best = 0;
    for (i = 0; i < n; i++) {
        if (p[i] >= 0x20 && p[i] < 0x7f) { if (++run > best) best = run; }
        else run = 0;
    }
    return best >= min;
}

/* NUL-terminated printable string at `at`; never reads past `end`; returns length or -1. */
static long cstr(const unsigned char *d, long at, long end, char *out, size_t cap)
{
    long n = 0;
    if (at < 0 || at >= end) return -1;
    while (at + n < end && d[at + n]) n++;
    if (!n || at + n >= end) return -1;   /* unterminated at the region edge: not a name */
    if ((size_t)n >= cap) n = (long)cap - 1;
    memcpy(out, d + at, (size_t)n);
    out[n] = 0;
    if (!printable_run((const unsigned char *)out, n, 2)) return -1;
    return n;
}

/* ------------------------------------------------- payload family 1: ELF bank */

/* Published System V ELF32 field offsets (class 1, little-endian, 40-byte section headers,
 * 16-byte symbols). The retail bank chunks use exactly this framing: e_shentsize is 40 and
 * e_shstrndx points at a SHT_STRTAB. */
#define ELF32_E_MACHINE   0x12
#define ELF32_E_SHOFF     0x20
#define ELF32_E_PHOFF     0x1c   /* 0x1c is e_phoff; 0x20 is e_shoff -- they are adjacent and easy to swap */
#define ELF32_E_SHENTSIZE 0x2e
#define ELF32_E_SHNUM     0x30
#define ELF32_E_SHSTRNDX  0x32
#define ELF32_SHDR_SIZE   40
#define ELF32_SYM_SIZE    16
#define SHT_PROGBITS      1
#define SHT_SYMTAB        2
#define SHT_STRTAB        3
#define SHT_REL           9

#define BANK_PREFIX    "__AnimationBank:::"
#define BONE_PREFIX    "__Bone:::"
#define SKEL_PREFIX    "__Skeleton:::"
#define VERSION_PREFIX "__EAGL_TOOLLIB_VERSION:::"

typedef struct {
    int seen, machine;
    long data_off, data_size;             /* absolute file offsets */
    long sym_off, sym_size;
    long str_off;                      /* absolute address, so 0 is a legal .strtab */
    long rel_off, rel_size;
    int str_seen;
    long n_bone, n_skel, n_bank, n_version;
    char bank_name[96];
    char skel_name[96];
    char bones[MAX_SYM][96];
    int n_bone_names;
} ElfBank;

/* Parse the ELF wrapper. Returns 1 and fills `b` only when every table it reports is present and
 * in range; a chunk that merely starts with 0x7fELF but whose tables lie is rejected. */
static int elf_parse(const unsigned char *d, long beg, long end, ElfBank *b)
{
    long shoff = 0, strt = -1;
    int shentsize, shnum, shstrndx, i, fill = -1;

    memset(b, 0, sizeof *b);
    /* Retail banks pad the payload before \x7fELF: some have no padding at all, the ones seen
     * so far use exactly 8 bytes of 0x11. Probing only those two positions keeps the search a
     * fixed cost -- scanning the whole payload would accept an ELF header found by accident
     * inside animation data, and every table read relative to it would then be fiction. */
    for (i = 0; i <= 8; i += 8)
        if (beg + i + 4 <= end && d[beg + i] == 0x7f && d[beg + i + 1] == 'E' &&
            d[beg + i + 2] == 'L' && d[beg + i + 3] == 'F') { fill = i; break; }
    if (fill < 0) return 0;
    beg += fill;
    if (beg + 0x34 > end) return 0;
    if (d[beg + 4] != 1 || d[beg + 5] != 1) return 0;            /* ELFCLASS32, little-endian */
    shentsize = rd16(d + beg + ELF32_E_SHENTSIZE);
    shnum = rd16(d + beg + ELF32_E_SHNUM);
    shstrndx = rd16(d + beg + ELF32_E_SHSTRNDX);
    shoff = (long)rd32(d + beg + ELF32_E_SHOFF);
    if (shentsize != ELF32_SHDR_SIZE || shnum <= 0 || shnum > 32 || shstrndx >= shnum) return 0;
    if (shoff < 0 || beg + shoff + (long)shnum * ELF32_SHDR_SIZE > end) return 0;
    b->machine = rd16(d + beg + ELF32_E_MACHINE);

    for (i = 0; i < shnum; i++) {                                /* bound every section first */
        long sh = beg + shoff + (long)i * ELF32_SHDR_SIZE;
        long off = (long)rd32(d + sh + 0x10), size = (long)rd32(d + sh + 0x14);
        if (off < 0 || size < 0 || beg + off + size > end) return 0;
        if (i == shstrndx) {
            if (rd32(d + sh + 4) != SHT_STRTAB) return 0;   /* the index must name a string table */
            strt = beg + off;   /* absolute: sh_offset is ELF-relative, strt is not */
        }
    }
    if (strt < 0 || strt >= end) return 0;

    for (i = 0; i < shnum; i++) {
        long sh = beg + shoff + (long)i * ELF32_SHDR_SIZE;
        long name = (long)rd32(d + sh), type = rd32(d + sh + 4);
        long off = (long)rd32(d + sh + 0x10), size = (long)rd32(d + sh + 0x14);
        char nm[32];
        if (name < 0 || strt + name >= end) return 0;   /* names index the .shstrtab bytes */
        /* cstr reports -1 for an empty name, which is normal: the SHT_NULL section at index 0
         * has no name. Treating that as "skip this section" rather than "this table is bad" is
         * what keeps the walk from stopping before it reaches the sections worth reporting. */
        if (cstr(d, strt + name, end, nm, sizeof nm) <= 0) { nm[0] = 0; }
        if (!strcmp(nm, ".data") && type == SHT_PROGBITS) { b->data_off = beg + off; b->data_size = size; }
        else if (!strcmp(nm, ".symtab") && type == SHT_SYMTAB) { b->sym_off = beg + off; b->sym_size = size; }
        else if (!strcmp(nm, ".strtab") && type == SHT_STRTAB) { b->str_off = beg + off; b->str_seen = 1; }
        else if (!b->rel_size && type == SHT_REL) { b->rel_off = beg + off; b->rel_size = size; }
    }
    if (!b->data_size || b->sym_size < 0 || b->sym_size % ELF32_SYM_SIZE) return 0;
    b->seen = 1;

    if (b->sym_size && b->str_seen) {
        long nsym = b->sym_size / ELF32_SYM_SIZE, k;
        if (nsym > MAX_SYM) nsym = MAX_SYM;
        for (k = 0; k < nsym; k++) {
            char full[96];
            const unsigned char *s = d + b->sym_off + k * ELF32_SYM_SIZE;
            if (cstr(d, b->str_off + (long)rd32(s), end, full, sizeof full) < 0) continue;
            /* Symbol names are the tool's own scope markers plus a tail, and the tail
             * distinguishes a real object from a compiler artefact: the retail banks carry
             * mangled duplicates such as `__Bone:::_ZN10__Skeleton5cloneEPKS_` alongside the
             * plain `__Bone:::Bip02`. Counting every prefix hit tripled the bone tally in the
             * first version, so a tail beginning with '.', '_' or ':' is treated as an
             * artefact and left out of the counts. */
            {
                const char *tail;
                size_t plen;
                if (!strncmp(full, BANK_PREFIX, (plen = strlen(BANK_PREFIX)))) tail = full + plen;
                else if (!strncmp(full, SKEL_PREFIX, (plen = strlen(SKEL_PREFIX)))) tail = full + plen;
                else if (!strncmp(full, BONE_PREFIX, (plen = strlen(BONE_PREFIX)))) tail = full + plen;
                else if (!strncmp(full, VERSION_PREFIX, plen = strlen(VERSION_PREFIX))) tail = full + plen;
                else tail = NULL;
                if (!tail) continue;
                if (*tail == '.' || *tail == '_' || *tail == ':') continue;
                if (!strncmp(full, BANK_PREFIX, strlen(BANK_PREFIX))) {
                    b->n_bank++;
                    snprintf(b->bank_name, sizeof b->bank_name, "%s", tail);
                } else if (!strncmp(full, SKEL_PREFIX, strlen(SKEL_PREFIX))) {
                    b->n_skel++;
                    snprintf(b->skel_name, sizeof b->skel_name, "%s", tail);
                } else if (!strncmp(full, BONE_PREFIX, strlen(BONE_PREFIX))) {
                    b->n_bone++;
                    if (b->n_bone_names < MAX_SYM)
                        snprintf(b->bones[b->n_bone_names++], sizeof b->bones[0], "%s", tail);
                } else {
                    b->n_version++;
                }
            }
        }
    }
    return 1;
}

/* ------------------------------------------------- payload family 2: the scene */

/* Container 0x80037020 -> one 0x00037030 leaf, plus 0x00037040 siblings. The leaf is a
 * fixed-offset record, identical in shape across all 42 bundles of the corpus. The 12 bytes that
 * follow the name are not zero in every bundle, so the fields cannot be located by scanning for
 * the first non-zero word -- they are read at the offsets below, which were checked against every
 * bundle rather than inferred from one:
 *
 *   +0x00 u32       name hash
 *   +0x04 NUL-term  internal name: the bundle stem minus `Scene_`/`_BundleB`
 *                   (CareerNis1, DemoFlyIn, GenericSlide ...)
 *   +0x18 u32       0 here, 4 in CareerNis1 -- a small per-scene value whose meaning is unknown
 *   +0x20 u32       1 in every bundle
 *   +0x24 u32       1 in every bundle except the two IntroNis scenes, which carry 6 and 4
 *   +0x28 u32       frames
 *   +0x2c u32       0, or a second shorter frame count (IntroNis20: 450/311, IntroNis28: 415/289)
 *   +0x30 u32       mirrors +0x28 in every bundle -- the cross-check that pins these offsets
 *   +0x34 NUL-term  display label ("Career Start NIS", "Car Power Sliding", ...)
 *
 * `frames` counts frames, not seconds; no frame rate appears anywhere in a bundle, so duration is
 * reported as frames with fps left open. Siblings are counted by the census, because nothing in
 * this record states how many there are. */
typedef struct {
    long off;
    char id[32], label[64];
    uint32_t word18, one1, one2, frames, frames_b, frames_c;
} SceneRec;

static int scene_parse(const unsigned char *d, long off, long size, SceneRec *s)
{
    long idlen;
    memset(s, 0, sizeof *s);
    s->off = off;
    if (size < 0x34) return 0;
    idlen = cstr(d, off + 4, off + size, s->id, sizeof s->id);
    if (idlen < 3) return 0;
    s->word18    = rd32(d + off + 0x18);
    s->one1      = rd32(d + off + 0x20);
    s->one2      = rd32(d + off + 0x24);
    s->frames    = rd32(d + off + 0x28);
    s->frames_b  = rd32(d + off + 0x2c);
    s->frames_c  = rd32(d + off + 0x30);
    if (s->one1 != 1 || s->frames == 0 || s->frames_c != s->frames) return 0;
    cstr(d, off + 0x34, off + size, s->label, sizeof s->label);
    return 1;
}

/* ---------------------------------------------------------- per-bundle context */

typedef struct {
    const unsigned char *d;
    long len;
    IdCensus census;
    long pad_count, pad_bytes;
    long bank_chunks, bank_parsed, bank_data_bytes, bank_rel_total;
    long n_bone, n_skel, n_version;
    long scene40_count;                                /* 0x00037040 siblings */
    long ref_blobs, ref_bytes;                         /* 0xb3300000 blobs */
    SceneRec scene[MAX_SCENES];
    int nscenes;
    struct { long off, size; uint32_t tag; } blobs[MAX_BLOBS];
    int nblobs;
    struct { long off; float x, y, z; } hits[MAX_HITS];
    int nhits;
    int truncated;
} Ctx;

static void blob_add(Ctx *c, long off, long size, uint32_t tag)
{
    int i;
    for (i = 0; i < c->nblobs; i++) if (c->blobs[i].off == off) return;
    if (size < 8) return;
    if (c->nblobs == MAX_BLOBS) { c->truncated = 1; return; }
    c->blobs[c->nblobs].off = off;
    c->blobs[c->nblobs].size = size;
    c->blobs[c->nblobs].tag = tag;
    c->nblobs++;
}

static int census_visit(const unsigned char *d, uint32_t tag, long payload, long end, void *v)
{
    Ctx *c = v;
    long size = end - payload;
    (void)d;
    if (!tag) { c->pad_count++; c->pad_bytes += size; return 0; }
    census_add(&c->census, tag, size, 0);
    if (tag == 0x00037040u) c->scene40_count++;
    if (tag == 0xb3300000u) { c->ref_blobs++; c->ref_bytes += size; blob_add(c, payload, size, tag); }
    else if (tag == 0x00037030u || tag == 0x00134002u || tag == 0x00134012u)
        blob_add(c, payload, size, tag);
    return (tag >> 28) == 8;
}

/* ---------------------------------------------- the keyframe-array hypothesis */

/* The retail bank payloads are named `__AnimationBank:::<thing>_q` and their `.data` is a
 * block of values with no chunk framing at all, so the interesting question is whether the
 * body is a *flat array* of equal-stride records. Three candidate shapes were tested
 * against the whole corpus and all three are refuted, so this tool deliberately does not
 * print keyframe tables:
 *
 *   1. stride-12 `[f32 time][f32 x][f32 y][f32 z]` triples -- the floats are not floats
 *      (nan and 4e34 values appear where times should be), so times are not plain f32.
 *   2. a run of `[u32 fmt|payload<<16][u32 sub|tag<<16][u32 0x00141411]` headers -- no bank
 *      in the corpus has this header at `.data`, and no bank's `.data` is tiled by it.
 *   3. variable-length `[u16 0x33xx][u32 len][body]` records inside the 0xb3300000 blobs --
 *      no 0xb3300000 payload starts with such a record.
 *
 * What is reported instead is the *shape*: does `.data` divide evenly by a small stride, and
 * do its words read as plausible floats? That constrains the format without claiming a layout
 * the data contradicts, and it is cheap to re-run once a candidate is worth testing. The `_q`
 * suffix on every bank name is the surviving hint that the keys are quantised (fixed-point or
 * packed) rather than raw floats.
 *
 * What *is* verified per bank is its identity and skeleton, which come from the ELF symbol
 * table and are printed as such by the caller. */
static void bank_shape(const unsigned char *d, const ElfBank *b, int verbose)
{
    static const long strides[] = { 4, 8, 12, 16, 20, 24, 28, 32, 36, 40, 48, 64 };
    long n = b->data_size, i, words, scan, k, sane = 0, shown = 0;

    printf("    .data %ld B", n);
    if (n <= 0) { printf(" (empty)\n"); return; }
    printf(" exact-divide-by:");
    for (i = 0; i < (long)(sizeof strides / sizeof strides[0]); i++)
        if (n % strides[i] == 0) printf(" %ld", strides[i]);
    printf("\n");

    words = n / 4;
    scan = words < 64 ? words : 64;
    for (k = 0; k < scan; k++) {
        float f = rdf(d + b->data_off + 4 * k);
        if (isfinite(f) && fabsf(f) < 1.0e6f && fabsf(f) > 1.0e-6f) sane++;
    }
    printf("    %ld/%ld leading words are plausible animation f32 magnitudes -> %s\n", sane, scan,
           sane * 2 >= scan ? "float-ish" : "NOT plain f32 (packed / quantised / indexed)");
    if (!verbose) return;
    for (k = 0; k < words && shown < 16; k++, shown++)
        printf("      w%-3ld %08x  %g\n", k, rd32(d + b->data_off + 4 * k),
               rdf(d + b->data_off + 4 * k));
}

/* -------------------------------------------------------- string enumeration */

static void print_strings(const unsigned char *d, long off, long size, long cap, const char *label)
{
    long at = off, shown = 0, total = 0;
    char s[160];
    printf("  strings %s (%08lx, %ld B):\n", label, (unsigned long)off, size);
    while (at < off + size) {
        long n = cstr(d, at, off + size, s, sizeof s);
        if (n < 3) { at++; continue; }
        total++;
        if (shown++ < cap) printf("    %08lx  %s\n", (unsigned long)at, s);
        at += n + 1;
    }
    if (total > shown) printf("    ... %ld further\n", total - shown);
    if (!total) printf("    (none)\n");
}

/* ----------------------------------------------------------- coordinate sweep */

static void coord_sweep(Ctx *c, const Opts *o)
{
    const unsigned char *d = c->d;
    long at;
    for (at = 0; at + 12 <= c->len; at += 4) {
        float x = rdf(d + at), y = rdf(d + at + 4), z = rdf(d + at + 8);
        if (!(coord_like(x) && coord_like(y) && coord_like(z))) continue;
        if (fmag(x - o->nx) <= o->radius && fmag(y - o->ny) <= o->radius &&
            fmag(z - o->nz) <= o->radius) {
            if (c->nhits == MAX_HITS) { c->truncated = 1; return; }
            c->hits[c->nhits].off = at;
            c->hits[c->nhits].x = x;
            c->hits[c->nhits].y = y;
            c->hits[c->nhits].z = z;
            c->nhits++;
        }
    }
}

/* --------------------------------------------------- the chunk tree, printed */

/* Walk the tree by hand here rather than through asset_chunks_walk so each node can carry its
 * depth; the census pass above is what enforces the framing rules. */
static void print_tree(const unsigned char *d, long beg, long end, int depth, int *nodes, int max)
{
    long at = beg;
    while (at + 8 <= end) {
        uint32_t tag = rd32(d + at), size = rd32(d + at + 4);
        long body = at + 8, next = body + (long)size;
        if (next > end) { printf("%*s(malformed: chunk at %08lx runs past its container)\n",
                                 depth * 2, "", (unsigned long)at); return; }
        if (tag) {
            if (*nodes < max) {
                printf("  %08lx  %*s%08x  %8u%s\n", (unsigned long)at, depth * 2, "", tag, size,
                       (tag >> 28) == 8 ? "  container" : "");
                (*nodes)++;
            } else if (*nodes == max) {
                printf("    ... (tree truncated at %d nodes; --all prints every level)\n", max);
                (*nodes)++;
            }
        }
        if (tag && (tag >> 28) == 8) print_tree(d, body, next, depth + 1, nodes, max);
        at = next;
    }
}

/* --------------------------------------------------------------- one bundle */


static int dump_bundle(const char *path, const Opts *o)
{
    unsigned char *d;
    long len, at;
    FILE *f;
    Ctx c;
    int nodes = 0;

    f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", path); return 0; }
    fseek(f, 0, SEEK_END);
    len = ftell(f);
    rewind(f);
    if (len <= 0 || len > 64L * 1024 * 1024) {
        fprintf(stderr, "%s: implausible size %ld\n", path, len);
        fclose(f);
        return 0;
    }
    d = malloc((size_t)len);
    if (!d) { fprintf(stderr, "out of memory\n"); fclose(f); return 0; }
    if (fread(d, 1, (size_t)len, f) != (size_t)len) {
        fprintf(stderr, "%s: short read\n", path);
        free(d);
        fclose(f);
        return 0;
    }
    fclose(f);

    memset(&c, 0, sizeof c);
    c.d = d;
    c.len = len;

    printf("== %s  (%ld bytes)\n", path, len);
    if (!asset_chunks_walk(d, 0, len, census_visit, &c))
        printf("   note: the chunk stream does not tile the file (a chunk's size outran its container)\n");

    printf("  chunk tree:\n");
    print_tree(d, 0, len, 0, &nodes, o->show_all ? 100000 : 60);
    if (c.pad_count) printf("    padding: %ld chunks, %ld bytes\n", c.pad_count, c.pad_bytes);

    printf("  chunk ids (%d distinct):\n", c.census.n);
    qsort(c.census.v, (size_t)c.census.n, sizeof c.census.v[0], cmp_id);
    {
        int i;
        for (i = 0; i < c.census.n; i++)
            printf("    %08x  count=%-5ld bytes=%-9ld%s\n", c.census.v[i].tag, c.census.v[i].count,
                   c.census.v[i].bytes, (c.census.v[i].tag >> 28) == 8 ? " container" : "");
    }
    if (c.census.overflow) printf("    (id table full at %d ids, some omitted)\n", MAX_IDS);

    /* ---- banks: every 0xe34010 / 0xe34009 payload that really is an ELF wrapper */
    for (at = 0; at + 8 <= len; ) {
        uint32_t tag = rd32(d + at), size = rd32(d + at + 4);
        long body = at + 8, next = body + (long)size;
        ElfBank b;
        if (next > len) break;
        if ((tag == 0x00e34010u || tag == 0x00e34009u)) {
            c.bank_chunks++;
            if (elf_parse(d, body, next, &b)) {
                c.bank_parsed++;
                c.bank_data_bytes += b.data_size;
                c.bank_rel_total += b.rel_size ? b.rel_size / 8 : 0;
                c.n_bone += b.n_bone;
                c.n_skel += b.n_skel;
                c.n_version += b.n_version;
                printf("  bank %08lx tag %08x  machine=%d  .data=%ld B  symbols: bank=%ld skeleton=%ld"
                       " bone=%ld version=%ld  rel=%ld\n",
                       (unsigned long)at, tag, b.machine, b.data_size, b.n_bank, b.n_skel, b.n_bone,
                       b.n_version, b.rel_size ? b.rel_size / 8 : 0);
                printf("    bank=%s%s%s\n", b.bank_name[0] ? b.bank_name : "(unnamed)",
                       b.skel_name[0] ? "  skeleton=" : "", b.skel_name);
                bank_shape(d, &b, o->verbose);
                if (o->verbose && b.n_bone_names) {
                    int i;
                    printf("    bones:");
                    for (i = 0; i < b.n_bone_names && i < 32; i++) printf(" %s", b.bones[i]);
                    printf("\n");
                }
            } else {
                printf("  bank %08lx tag %08x  %u bytes -- not an ELF wrapper\n",
                       (unsigned long)at, tag, size);
            }
        }
        at = next;
    }

    /* ---- the scene record */
    {
        int i;
        for (i = 0; i < c.nblobs; i++) {
            if (c.blobs[i].tag != 0x00037030u) continue;
            if (c.nscenes == MAX_SCENES) { c.truncated = 1; break; }
            if (scene_parse(d, c.blobs[i].off, c.blobs[i].size, &c.scene[c.nscenes]))
                c.nscenes++;
        }
        for (i = 0; i < c.nscenes; i++) {
            SceneRec *s = &c.scene[i];
            printf("  scene %08lx  id=%s  frames=%u (alt %u)  w18=%u  one2=%u  label=%s"
                   "   (0x00037040 siblings=%ld)\n",
                   (unsigned long)s->off, s->id, s->frames, s->frames_b, s->word18, s->one2,
                   s->label[0] ? s->label : "-", c.scene40_count);
        }
    }

    /* ---- coordinate sweep */
    if (o->near_on) {
        int i;
        coord_sweep(&c, o);
        printf("  float triples with all three within +-%.0f of (%.1f, %.1f, %.1f): %d\n",
               (double)o->radius, (double)o->nx, (double)o->ny, (double)o->nz, c.nhits);
        for (i = 0; i < c.nhits; i++)
            printf("    %08lx  %10.4f %10.4f %10.4f\n", (unsigned long)c.hits[i].off,
                   (double)c.hits[i].x, (double)c.hits[i].y, (double)c.hits[i].z);
    }

    /* ---- string-bearing blobs */
    if (o->strings) {
        int i;
        for (i = 0; i < c.nblobs; i++)
            if (c.blobs[i].tag != 0x00037030u)
                print_strings(d, c.blobs[i].off, c.blobs[i].size, o->name_limit, "blob");
    }

    printf("  summary: banks=%ld parsed=%ld .data=%ld B rels=%ld bones=%ld"
           " skeletons=%ld 0xb3300000=%ld (%ld B) 0x00037040=%ld\n",
           c.bank_chunks, c.bank_parsed, c.bank_data_bytes, c.bank_rel_total,
           c.n_bone, c.n_skel, c.ref_blobs, c.ref_bytes, c.scene40_count);
    if (c.truncated) printf("  (a table filled up; raise the caps in tools/nis_dump.c)\n");
    free(d);
    return 1;
}

/* -------------------------------------------------------------- self test */

/* Builds its own inputs; reads no game data and writes nothing. */
static unsigned char *push(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24);
    return p + 4;
}

/* The fixture bank: 8 bytes of the retail 0x11 filler, then a hand-written ELF32 laid out exactly
 * like the real thing. Section offsets and e_shoff are measured from the ELF header rather than
 * from the start of the chunk payload -- that is what the retail bundles do, and getting it wrong
 * is what made the first version of elf_parse reject good data. The numbers below are the real
 * ones from the first bank of Scene_CareerNis1_BundleB (.data 0x40, .shstrtab 0x250, .strtab
 * 0x280, .symtab 0x2d0, .rel.data 0x310, e_shoff 0x3a0, e_shstrndx 2), so the fixture exercises
 * the same shape the parser has to accept on disk. Returns the payload length to store. */
static long build_bank(unsigned char *bank, long cap)
{
    /* Both string tables are byte-for-byte what the retail bank holds, so the name indices the
     * section headers and symbols use below are the real ones, not re-derived per edit. */
    /* .strtab is NUL-terminated here. cstr refuses a name that runs to the end of the region,
     * so an unterminated final entry reads as an unresolvable symbol and the bone tally silently
     * drops -- which is exactly what the first fixture did. Retail banks terminate .strtab. */
    static const char strtab[] =
        "\0__AnimationBank:::bank\0__Skeleton:::ZPM_Car1\0__Bone:::ZPM_Car1_t\0";  /* 1, 24, 46 */
    static const char shstr[] = "\0.data\0.shstrtab\0.strtab\0.symtab\0.rel.data\0";  /* 1,7,17,25,33 */
    enum { FILL = 8 };
    /* Every sh_offset and e_shoff below is measured from the ELF header, so each content
     * address carries FILL: the ELF header itself sits FILL bytes into the chunk. Leaving that
     * out writes the tables one place and points the parser at another, which reads as all
     * zeros -- and a reader of all zeros is a bank with no sections, which elf_parse correctly
     * refuses. The assertion after the build catches the mistake if it is ever reintroduced. */
    long data_off = 0x40, shstr_off = 0x250, str_off = 0x280;
    long sym_off = 0x2d0, rel_off = 0x310, shoff = 0x3a0;
    long end = FILL + shoff + 6 * 40;                /* the section table is the chunk's tail */
    if (cap < end) return 0;                         /* caller's buffer too small: refuse */
    unsigned char *h, *sh;
    int fi;
    uint32_t v;

    memset(bank, 0, (size_t)end);
    for (fi = 0; fi < FILL; fi++) bank[fi] = 0x11;
    memcpy(bank + FILL, "\x7f" "ELF\x01\x01\x01\x01", 8);
    h = bank + FILL;
    v = 2u | (8u << 16); memcpy(h + 0x10, &v, 4);         /* e_type=EXEC, e_machine=MIPS */
    v = 1u; memcpy(h + 0x14, &v, 4);                      /* e_version */
    v = (uint32_t)shoff; memcpy(h + 0x20, &v, 4);         /* e_shoff, ELF-relative */
    h[0x2e] = 40; h[0x2f] = 0;                            /* e_shentsize */
    h[0x30] = 6;  h[0x31] = 0;                            /* e_shnum */
    h[0x32] = 2;  h[0x33] = 0;                            /* e_shstrndx -> .shstrtab */

    sh = bank + FILL + shoff;
#define SHDR(i, name_, type_, off_, size_)                                    \
    do {                                                                      \
        unsigned char *s = sh + 40 * (i);                                     \
        uint32_t n_ = (uint32_t)(name_), t_ = (uint32_t)(type_);              \
        uint32_t o_ = (uint32_t)(off_), z_ = (uint32_t)(size_);               \
        memcpy(s + 0x00, &n_, 4); memcpy(s + 0x04, &t_, 4);                   \
        memcpy(s + 0x10, &o_, 4); memcpy(s + 0x14, &z_, 4);                   \
    } while (0)
    SHDR(0, 0, 0, 0, 0);
    SHDR(1, 1, SHT_PROGBITS, data_off, 0x30);             /* .data */
    SHDR(2, 7, SHT_STRTAB, shstr_off, sizeof shstr);      /* .shstrtab <- e_shstrndx */
    SHDR(3, 17, SHT_STRTAB, str_off, sizeof strtab);      /* .strtab */
    SHDR(4, 25, SHT_SYMTAB, sym_off, 3 * 16);             /* .symtab */
    SHDR(5, 33, SHT_REL, rel_off, 18 * 8);                /* .rel.data */
#undef SHDR
    sh[4 * 40 + 0x18] = 3;                                /* .symtab sh_link -> .strtab */
    sh[4 * 40 + 0x20] = 16;                               /* .symtab sh_entsize */

    memcpy(bank + FILL + shstr_off, shstr, sizeof shstr);
    memcpy(bank + FILL + str_off, strtab, sizeof strtab);
    {
        unsigned char *sy = bank + FILL + sym_off;
        /* st_name indexes .strtab; the check below refuses a table too short to hold
         * the last name, so a mismatch is caught here instead of printing a truncated symbol. */
        sy[0] = 1;   sy[12] = 0x11;                       /* __AnimationBank:::bank */
        sy[16] = 24; sy[16 + 12] = 0x11;                  /* __Skeleton:::ZPM_Car1 */
        sy[32] = 46; sy[32 + 12] = 0x11;                  /* __Bone:::ZPM_Car1_t */
        if (46 + 17 >= (long)sizeof strtab) return -1;   /* the table must actually hold the name */
    }
    /* 0x7fc00000 is a quiet NaN: no animation key is a NaN, so the shape probe must report the
     * body as unreadable rather than counting it as twelve plausible floats. */
    for (fi = 0; fi < 0x30; fi += 4) memcpy(bank + FILL + data_off + fi, "\x00\x00\xc0\x7f", 4);
    memset(bank + FILL + rel_off, 0, 18 * 8);

    /* The tables must be where the section headers claim they are -- checked in the same frame
     * elf_parse reads them, so an off-by-FILL mistake fails here instead of surfacing as a bank
     * whose sections silently resolve to zero. */
    if (memcmp(bank + FILL + shstr_off, shstr, sizeof shstr) ||
        memcmp(bank + FILL + str_off, strtab, sizeof strtab))
        return -1;
    return end;
}

static int selftest(void)
{
    /* A bundle-shaped buffer built by hand -- it reads no game data and writes nothing: one
     * padding chunk, a 0x80037020 container holding a 0x00037030 scene leaf, and one 0xe34010
     * bank. Both parsers get their refusal paths exercised too, because a tool that prints
     * confident nonsense from a lying table is worse than one that prints nothing. */
    unsigned char buf[4096];
    unsigned char bankbuf[2048];
    unsigned char *p = buf;
    int fails = 0;
    long bank_len = 0;
    ElfBank b;
    Ctx c;
    int nodes = 0;

    /* --- padding chunk (tag 0) --- */
    p = push(p, 0u); p = push(p, 4u); p = push(p, 0u);

    /* --- scene leaf inside container 0x80037020 --- */
    {
        unsigned char leaf[128];
        unsigned char *szf;                              /* the container's size field */
        memset(leaf, 0, sizeof leaf);
        szf = p;
        p = push(p, 0x80037020u);
        p = push(p, 0u);
        memcpy(leaf + 4, "CareerNis1", 11);              /* +0x00 hash, +0x04 name */
        {
            uint32_t v;
            v = 4u;   memcpy(leaf + 0x18, &v, 4);        /* as in retail CareerNis1 */
            v = 1u;   memcpy(leaf + 0x20, &v, 4);
            v = 1u;   memcpy(leaf + 0x24, &v, 4);
            v = 405u; memcpy(leaf + 0x28, &v, 4);
            v = 0u;   memcpy(leaf + 0x2c, &v, 4);
            v = 405u; memcpy(leaf + 0x30, &v, 4);
            memcpy(leaf + 0x34, "Career Start NIS", 17);
        }
        p = push(p, 0x00037030u); p = push(p, 0x48u);
        memcpy(p, leaf, 0x48); p += 0x48;
        {
            uint32_t sz = (uint32_t)(p - (szf + 8));     /* payload excludes this header */
            szf[4] = (unsigned char)sz; szf[5] = (unsigned char)(sz >> 8);
            szf[6] = (unsigned char)(sz >> 16); szf[7] = (unsigned char)(sz >> 24);
        }
    }


    bank_len = build_bank(bankbuf, (long)sizeof bankbuf);
    if (bank_len <= 0 || (p - buf) + 8 + bank_len > (long)sizeof buf) {
        printf("selftest: fixture bank does not fit buf\n"); return 1;
    }
    p = push(p, 0x00e34010u); p = push(p, (uint32_t)bank_len);
    memcpy(p, bankbuf, (size_t)bank_len); p += bank_len;

    /* ---- checks ---- */
    memset(&c, 0, sizeof c);
    c.d = buf;
    c.len = p - buf;
    if (!asset_chunks_walk(buf, 0, p - buf, census_visit, &c)) {
        printf("selftest: walk failed\n"); fails++;
    }
    if (c.census.n != 3) { printf("selftest: census saw %d ids, want 3\n", c.census.n); fails++; }
    if (c.pad_count != 1 || c.pad_bytes != 4) { printf("selftest: padding tally wrong\n"); fails++; }
    if (c.nblobs < 1) { printf("selftest: no blobs recorded\n"); fails++; }
    nodes = 0;
    print_tree(buf, 0, p - buf, 0, &nodes, 10);

    /* The bank is the last chunk of the fixture, so its payload bounds are known from where the
     * pushes stopped. elf_parse gets exactly those bounds -- the same contract the bundle walker
     * honours -- rather than the whole buffer, where a scan from offset 0 would look for \x7fELF
     * in the padding chunk and answer a different question entirely. */
    {
        long bank_end = p - buf;
        long bank_beg = bank_end - bank_len;

        if (!elf_parse(buf, bank_beg, bank_end, &b)) {
            printf("selftest: elf_parse rejected a valid wrapper\n"); fails++;
        } else {
            if (b.machine != 8) { printf("selftest: machine %d, want 8\n", b.machine); fails++; }
            if (strcmp(b.bank_name, "bank")) { printf("selftest: bank name '%s'\n", b.bank_name); fails++; }
            if (strcmp(b.skel_name, "ZPM_Car1")) { printf("selftest: skeleton '%s'\n", b.skel_name); fails++; }
            if (b.n_skel != 1 || b.n_bone != 1) { printf("selftest: skel=%ld bone=%ld\n", b.n_skel, b.n_bone); fails++; }
            if (b.rel_size / 8 != 18) { printf("selftest: rel=%ld, want 18\n", b.rel_size / 8); fails++; }
            bank_shape(buf, &b, 0);
            /* A lying section table must be refused outright, not half-read. */
        }
        {
            {
                ElfBank liar;
                long at = bank_beg + 8 + 0x3a0 + 4 * 40 + 0x14;
                unsigned char save[4];
                /* Modify sh_size in the fixture's fourth section header. */
                memcpy(save, buf + at, 4);
                memset(buf + at, 0x7f, 4);                /* push the section past the buffer */
                if (elf_parse(buf, bank_beg, bank_end, &liar)) {
                    printf("selftest: accepted a lying section table\n"); fails++;
                }
                memcpy(buf + at, save, 4);
                if (!elf_parse(buf, bank_beg, bank_end, &liar)) {
                    printf("selftest: bank unreadable after un-tampering\n"); fails++;
                }
            }
        }
    }

    {
        SceneRec s;
        int found = 0, i;
        for (i = 0; i < c.nblobs; i++)
            if (c.blobs[i].tag == 0x00037030u &&
                scene_parse(buf, c.blobs[i].off, c.blobs[i].size, &s)) found = 1;
        if (!found) { printf("selftest: scene record not parsed\n"); fails++; }
        else if (strcmp(s.id, "CareerNis1") || s.frames != 405 || s.frames_b != 0 ||
                 s.word18 != 4 || strcmp(s.label, "Career Start NIS")) {
            printf("selftest: scene fields wrong (id=%s frames=%u w18=%u label=%s)\n",
                   s.id, s.frames, s.word18, s.label);
            fails++;
        }
        /* The mirror field is what makes the layout a claim and not a guess: a record where the
         * third frame count disagrees with the first must be refused. */
        {
            uint32_t bad = 999u;
            for (i = 0; i < c.nblobs; i++)
                if (c.blobs[i].tag == 0x00037030u) {
                    memcpy(buf + c.blobs[i].off + 0x30, &bad, 4);
                    if (scene_parse(buf, c.blobs[i].off, c.blobs[i].size, &s)) {
                        printf("selftest: accepted a scene with a mismatched mirror\n"); fails++;
                    }
                    break;
                }
        }
    }
    printf("nis_dump selftest: %d failures\n", fails);
    return fails ? 1 : 0;
}


/* --------------------------------------------------------------------- main */

static void usage(const char *argv0)
{
    fprintf(stderr,
            "usage: %s <bundle.bun> [more.bun ...] [--near X Y Z] [--radius R] [--strings] [--all] [-v]\n"
            "       %s --selftest\n", argv0, argv0);
}

int main(int argc, char **argv)
{
    Opts o;
    int i, files = 0, fails = 0;
    const char *out = NULL;

    opts_default(&o);
    if (argc < 2) { usage(argv[0]); return 2; }
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--selftest")) return selftest();
        if (!strcmp(argv[i], "-v") || !strcmp(argv[i], "--verbose")) o.verbose = 1;
        else if (!strcmp(argv[i], "--strings")) { o.strings = 1; o.name_limit = 400; }
        else if (!strcmp(argv[i], "--all")) o.show_all = 1;
        else if (!strcmp(argv[i], "--near") && i + 3 < argc) {
            o.nx = (float)atof(argv[++i]);
            o.ny = (float)atof(argv[++i]);
            o.nz = (float)atof(argv[++i]);
            o.near_on = 1;
        } else if (!strcmp(argv[i], "--radius") && i + 1 < argc) {
            o.radius = (float)atof(argv[++i]);
            if (!(o.radius > 0)) { fprintf(stderr, "bad --radius\n"); return 2; }
        } else if (!strcmp(argv[i], "-o")) out = argv[++i];
        else if (argv[i][0] == '-') { fprintf(stderr, "unknown option %s\n", argv[i]); usage(argv[0]); return 2; }
        else files++;
    }
    if (out) {
        if (!freopen(out, "w", stdout)) { fprintf(stderr, "cannot write %s\n", out); return 1; }
    }
    for (i = 1; i < argc; i++) {
        if (argv[i][0] == '-' || (i > 0 && (
                !strcmp(argv[i - 1], "--near") || !strcmp(argv[i - 1], "--radius") ||
                (i > 1 && !strcmp(argv[i - 2], "--near")) ||
                (i > 2 && !strcmp(argv[i - 3], "--near")) ||
                !strcmp(argv[i - 1], "-o")))) continue;
        if (!dump_bundle(argv[i], &o)) fails++;
    }
    return fails ? 1 : 0;
}

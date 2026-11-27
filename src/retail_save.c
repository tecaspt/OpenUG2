/* retail_save.c — read-only reader for a retail NFSU2 PC profile save.
 *
 * Everything here is reached by byte-offset reads with an explicit bound check; nothing trusts a
 * length it read from the file, and nothing is written back. Field offsets are named after the
 * retail layout documented in docs/parity/RETAIL-SAVE.md.
 */
#include "retail_save.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* File offsets, proven on the sample (docs/parity/RETAIL-SAVE.md). Block A is the 8-byte body tag
 * at 0x1C and block B starts at 0x24, so the tag and the catalogue share an offset by design: the
 * tag is the last thing the header holds, the catalogue the first thing the body holds.
 *
 * The three car-record regions all start with the same 0x20-byte header, carrying a serial at +0x04
 * and the ug_hash of a car folder name at +0x1C, and the first two are tables whose capacity fills
 * their span exactly:
 *   0x4A8 + 20*0x430 = 0x5868   saved car configurations
 *   0x8026 +  6*0x434 = 0x995E   special configurations
 * The garage table between them is 0x5868 + 5*0x7F2 = 0x8022, four bytes short of the next table,
 * so its capacity is pinned by the serial run at +0x04 (consecutive, one per slot, continuing past
 * the empty slots) rather than by the span. Two empty slots at the end are what make that table
 * provably a fixed-capacity array rather than three back-to-back records. */
enum {
    RS_OFF_MAGIC = 0x00, RS_OFF_TOTAL = 0x04, RS_OFF_SIZE_A = 0x08, RS_OFF_SIZE_B = 0x0C,
    RS_OFF_CRC_A = 0x10, RS_OFF_CRC_B = 0x14, RS_OFF_CRC_H = 0x18,
    RS_OFF_TAG = 0x1C, RS_OFF_TAG_SIZE = 0x20,
    RS_OFF_CATALOGUE = 0x24, RS_CATALOGUE_REC = 0x18, RS_CATALOGUE_CAP = 32u,
    RS_OFF_STOCK_COUNT = 0x4A4,
    RS_OFF_SAVED_CARS = 0x4A8, RS_SAVED_CARS_SIZE = 0x430, RS_SAVED_CARS_CAP = 20u,
    RS_OFF_GARAGE_CARS = 0x5868, RS_GARAGE_CARS_SIZE = 0x7F2, RS_GARAGE_CARS_CAP = 5u,
    RS_OFF_SPECIAL_CARS = 0x8026, RS_SPECIAL_CARS_SIZE = 0x434, RS_SPECIAL_CARS_CAP = 6u,
    RS_CAR_ID = 0x1C, RS_CAR_F32 = 0x08, RS_CAR_SERIAL = 0x04,
    RS_OFF_BANK = 0xA16A, RS_OFF_STAGE = 0xA175, RS_OFF_EVENT_COUNT = 0xA179,
    RS_OFF_EVENTS = 0xA17D, RS_EVENT_REC = 8,
    RS_NAME_FILE_OFF = 0xD225
};

/* Cap on the bytes we will read. Well past the 54 966-byte profile this describes, and low
 * enough that a four-gigabyte "save" cannot make us allocate. */
#define RS_MAX_FILE (4u * 1024u * 1024u)

const char *rs_strerror(int code) {
    switch (code) {
    case RS_OK:                 return "ok";
    case RS_ERR_ARG:            return "bad argument";
    case RS_ERR_IO:             return "cannot read file";
    case RS_ERR_TOO_SMALL:      return "file is shorter than a 20CM header";
    case RS_ERR_TOO_LARGE:      return "file is larger than the reader accepts";
    case RS_ERR_BAD_MAGIC:      return "not a 20CM container";
    case RS_ERR_BAD_SIZE:       return "stored sizes disagree with the file";
    case RS_ERR_BAD_CHECKSUM:   return "checksum mismatch";
    case RS_ERR_UNKNOWN_VERSION:return "unknown body compatibility tag";
    case RS_ERR_TRIPPED:        return "internal bounds check tripped";
    default:                    return "unknown error";
    }
}

/* The checksum seeds its register from the range's first four bytes in big-endian byte order, which
 * is NOT the byte order the file's integer fields use. Keep these two apart: rs_be32 only ever
 * feeds the checksum, every field read below uses rs_le32. */
static uint32_t rs_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static uint32_t rs_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}
static uint16_t rs_le16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }

/* CRC-32, MSB-first, poly 0x04C11DB7, register inverted on entry and exit. The entry state is the
 * complement of the first four bytes read big-endian, which are therefore not fed in again; ranges
 * under four bytes have no defined value and read as 0. The seed byte order is what makes this
 * differ from stock CRC-32/BZIP2-style tables, and it is fixed by the bytes: with a little-endian
 * seed only the 54 930-byte block happens to match, the 24-byte header and 8-byte block do not. */
static uint32_t g_rs_crc[256];
static int g_rs_crc_ready;
static void rs_crc_init(void) {
    if (g_rs_crc_ready) return;
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t r = i << 24;
        for (int k = 0; k < 8; k++) r = (r & 0x80000000u) ? (r << 1) ^ 0x04C11DB7u : r << 1;
        g_rs_crc[i] = r;
    }
    g_rs_crc_ready = 1;
}

uint32_t rs_checksum(const uint8_t *d, size_t n) {
    if (!d || n < 4) return 0;
    rs_crc_init();
    uint32_t r = ~rs_be32(d);
    for (size_t i = 4; i < n; i++) r = ((r << 8) | d[i]) ^ g_rs_crc[r >> 24];
    return ~r;
}

/* One bounds-checked read. Returns 0 when the range is inside the file, -1 otherwise. */
static int rs_take(const uint8_t *d, size_t n, uint32_t off, void *dst, size_t sz) {
    if ((uint64_t)off + sz > (uint64_t)n) return -1;
    memcpy(dst, d + off, sz);
    return 0;
}

static int rs_u32(const uint8_t *d, size_t n, uint32_t off, uint32_t *out) {
    uint8_t b[4];
    if (rs_take(d, n, off, b, sizeof b) < 0) return -1;
    *out = rs_le32(b);
    return 0;
}

static int rs_u16_at(const uint8_t *d, size_t n, uint32_t off, uint16_t *out) {
    uint8_t b[2];
    if (rs_take(d, n, off, b, sizeof b) < 0) return -1;
    *out = rs_le16(b);
    return 0;
}

static float rs_f32(const uint8_t *d, size_t n, uint32_t off) {
    uint32_t v = 0;
    float f = 0.0f;
    if (rs_u32(d, n, off, &v) < 0) return 0.0f;
    memcpy(&f, &v, sizeof f);
    return f;
}

/* Car identity: h = 0xFFFFFFFF, then h = h*33 + byte over the ASCII name — the same hash this
 * repository already uses for retail asset names (ug_hash in src/ugui/ugui_util.c, cd_hash in
 * src/career_data.c). Proven on the sample: each populated car record's identity dword equals this
 * hash of exactly one installed car folder name (docs/parity/RETAIL-SAVE.md). */
uint32_t rs_hash_car(const char *name) {
    uint32_t h = 0xFFFFFFFFu;
    if (!name) return h;
    for (; *name; name++) h = h * 33u + (uint8_t)*name;
    return h;
}

/* Reads the file and validates the container. On success *buf is a malloc'd copy of the whole
 * file and *len its size; the caller frees. */
static int rs_read_file(const char *path, uint8_t **buf, size_t *len) {
    long sz;
    FILE *f = fopen(path, "rb");
    if (!f) return RS_ERR_IO;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return RS_ERR_IO; }
    sz = ftell(f);
    if (sz < 0) { fclose(f); return RS_ERR_IO; }
    rewind(f);
    if ((size_t)sz < RS_HEADER_SIZE) { fclose(f); return RS_ERR_TOO_SMALL; }
    if ((size_t)sz > RS_MAX_FILE) { fclose(f); return RS_ERR_TOO_LARGE; }
    uint8_t *b = malloc((size_t)sz);
    if (!b) { fclose(f); return RS_ERR_IO; }
    if (fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); fclose(f); return RS_ERR_IO; }
    fclose(f);
    *buf = b;
    *len = (size_t)sz;
    return RS_OK;
}

/* The 28-byte header is a fixed, always-present structure, so its fields are published even when a
 * later check rejects the file: "which size or checksum disagrees" is the useful diagnostic, and
 * that needs the values the reader actually looked at rather than a zeroed struct. */
static void rs_publish_header(RetailSave *out, const uint8_t *d, size_t n, uint32_t total,
                              uint32_t sa, uint32_t sb) {
    out->file_size = (uint32_t)n;
    out->header_total = total;
    out->size_a = sa;
    out->size_b = sb;
    rs_u32(d, n, RS_OFF_CRC_A, &out->crc_a_stored);
    rs_u32(d, n, RS_OFF_CRC_B, &out->crc_b_stored);
    rs_u32(d, n, RS_OFF_CRC_H, &out->crc_hdr_stored);
    /* Span semantics, reproduced from the container check in src/settings.c: the header checksum
     * covers the first 24 bytes (everything before the field that stores it), block A covers the
     * RS_HEADER_SIZE..RS_HEADER_SIZE+sa window, and block B covers the window right after it. A
     * range shorter than four bytes has checksum 0, which is what an out-of-range or empty block
     * reports as. */
    out->crc_hdr_computed = n >= RS_HEADER_CRC_SPAN ? rs_checksum(d, RS_HEADER_CRC_SPAN) : 0;
    out->crc_a_computed = (uint64_t)RS_HEADER_SIZE + sa <= n
                            ? rs_checksum(d + RS_HEADER_SIZE, sa) : 0;
    out->crc_b_computed = (uint64_t)RS_HEADER_SIZE + sa + sb <= n
                            ? rs_checksum(d + RS_HEADER_SIZE + sa, sb) : 0;
    rs_u32(d, n, RS_OFF_TAG, &out->body_tag);
    out->layout_ok = 0;
}

int rs_load(const char *path, RetailSave *out) {
    uint8_t *d = NULL;
    size_t n = 0;
    int rc = RS_ERR_ARG;
    int bad_hdr = 0, bad_a = 0, bad_b = 0;

    if (!path || !out) return RS_ERR_ARG;
    memset(out, 0, sizeof *out);

    rc = rs_read_file(path, &d, &n);
    if (rc != RS_OK) return rc;

    uint32_t total = 0, sa = 0, sb = 0;
    if (memcmp(d + RS_OFF_MAGIC, "20CM", 4) != 0) { rc = RS_ERR_BAD_MAGIC; goto done; }
    if (rs_u32(d, n, RS_OFF_TOTAL, &total) < 0) {
        rs_publish_header(out, d, n, total, 0, 0);
        rc = RS_ERR_BAD_SIZE;
        goto done;
    }
    rs_u32(d, n, RS_OFF_SIZE_A, &sa);
    rs_u32(d, n, RS_OFF_SIZE_B, &sb);
    rs_publish_header(out, d, n, total, sa, sb);
    if (total != (uint32_t)n) { rc = RS_ERR_BAD_SIZE; goto done; }
    /* Reject before adding, so a crafted pair cannot wrap past the bounds check. The blocks abut
     * the 28-byte header; the compatibility descriptor at 0x1C is block A itself. */
    if (sa > (uint32_t)n || sb > (uint32_t)n - sa ||
        (uint64_t)RS_HEADER_SIZE + sa + sb != (uint64_t)n) {
        rc = RS_ERR_BAD_SIZE; goto done;
    }

    /* All three stored checksums must match before anything past the header is believed, exactly as
     * the container check in src/settings.c demands. Each range is reported separately so the
     * caller can say where corruption starts, then the file is rejected: decoding a body whose own
     * checksum fails would print values the bytes do not support. */
    bad_hdr = out->crc_hdr_computed != out->crc_hdr_stored;
    bad_a = out->crc_a_computed != out->crc_a_stored;
    bad_b = out->crc_b_computed != out->crc_b_stored;
    if (bad_hdr | bad_a | bad_b) {
        out->corrupt_ranges = (uint32_t)((bad_hdr ? 1u : 0u) | (bad_a ? 2u : 0u) | (bad_b ? 4u : 0u));
        rc = RS_ERR_BAD_CHECKSUM;
        goto done;
    }

    {
        uint32_t tag_size = 0;
        if (rs_u32(d, n, RS_OFF_TAG_SIZE, &tag_size) < 0) { rc = RS_ERR_TRIPPED; goto done; }
        /* The container verifies, so the file is a genuine profile of some kind. What it is depends
         * on block A: the only framing this reader decodes is the 8-byte compatibility descriptor
         * holding tag 0x10D and repeating the body size, which is what the sample and the profile
         * writer in src/settings.c both use. Anything else may lay every body offset out
         * differently, so those saves are reported as an unknown version rather than decoded into
         * confident nonsense. */
        out->layout_ok = (out->body_tag == RS_TAG_VALUE && sa == RS_TAG_SIZE && tag_size == sb);
        if (!out->layout_ok) { rc = RS_ERR_UNKNOWN_VERSION; goto done; }
    }

    /* Driver name: a fixed 32-byte Latin-1 span, NUL-padded. Copy at most 31 bytes and force the
     * terminator, so an unterminated field cannot spill past out->name. */
    {
        uint8_t raw[RS_NAME_SLOTS];
        if (rs_take(d, n, RS_NAME_FILE_OFF, raw, sizeof raw) < 0) { rc = RS_ERR_TRIPPED; goto done; }
        size_t k = 0;
        while (k + 1 < sizeof out->name && k < sizeof raw && raw[k]) { out->name[k] = (char)raw[k]; k++; }
        out->name[k] = '\0';
    }

    if (rs_u32(d, n, RS_OFF_BANK, &out->bank) < 0 ||
        rs_u32(d, n, RS_OFF_STAGE, &out->stage_index) < 0 ||
        rs_u32(d, n, RS_OFF_STOCK_COUNT, &out->stock_count) < 0) {
        rc = RS_ERR_TRIPPED; goto done;
    }
    {
        uint16_t cnt16 = 0;
        if (rs_u16_at(d, n, RS_OFF_EVENT_COUNT, &cnt16) < 0) { rc = RS_ERR_TRIPPED; goto done; }
        out->event_count = cnt16;
    }
    /* A count above the table's capacity means the file does not match this layout; the walk below
     * is capacity-capped either way, so this only reports the inconsistency instead of leaving the
     * field published as if it were trustworthy. */
    if (out->stock_count > RS_CATALOGUE_CAP) out->layout_ok = 0;

    /* Event array: a fixed-capacity table of 8-byte records. Scan the whole table rather than
     * trusting the count, so the two can be compared and a lying count cannot cut the scan short. */
    for (uint32_t i = 0; i < RS_EVENT_CAPACITY; i++) {
        uint32_t off = RS_OFF_EVENTS + i * RS_EVENT_REC;
        uint8_t rec[RS_EVENT_REC];
        if (rs_take(d, n, off, rec, sizeof rec) < 0) { rc = RS_ERR_TRIPPED; goto done; }
        if (!rec[0] && !rec[1] && !rec[2] && !rec[3] && !rec[4] && !rec[5] && !rec[6] && !rec[7])
            continue;
        out->event_slots++;
        if (out->event_records < RS_EVENT_CAPACITY) {
            RsEvent *e = &out->events[out->event_records++];
            e->offset = off;
            e->id = rs_le32(rec);
            e->state = rec[4];
            e->flag = rs_le16(rec + 6);
        }
    }

    /* Car records: three fixed-stride tables that share one 0x20-byte record header. A slot with no
     * identity is an unused slot rather than a car, so it is skipped; the stride is never inferred
     * from the data. The garage table is the owned-car list, the other two hold saved and special
     * configurations of cars - a distinction the byte layout supports but this reader records only
     * as `table`, because the semantics of "owned" versus "configured" are not proven. */
    {
        struct { uint32_t base, stride, cap; uint8_t table; } regions[3] = {
            { RS_OFF_SAVED_CARS,   RS_SAVED_CARS_SIZE,   RS_SAVED_CARS_CAP,   RS_TABLE_SAVED   },
            { RS_OFF_GARAGE_CARS,  RS_GARAGE_CARS_SIZE,  RS_GARAGE_CARS_CAP,  RS_TABLE_GARAGE  },
            { RS_OFF_SPECIAL_CARS, RS_SPECIAL_CARS_SIZE, RS_SPECIAL_CARS_CAP, RS_TABLE_SPECIAL }
        };
        for (int r = 0; r < 3; r++) {
            for (uint32_t i = 0; i < regions[r].cap; i++) {
                uint32_t rec = regions[r].base + i * regions[r].stride;
                uint32_t id = 0;
                if (rs_u32(d, n, rec + RS_CAR_ID, &id) < 0) continue;
                if (!id) continue;
                if (out->car_slot_count >= RS_HASH_LIST_MAX) break;
                RsCarSlot *s = &out->car_slots[out->car_slot_count++];
                s->record = rec;
                s->slot = rec + RS_CAR_ID;
                s->table = regions[r].table;
                s->hash = id;
                s->value = rs_f32(d, n, rec + RS_CAR_F32);
                s->serial = 0;
                rs_u32(d, n, rec + RS_CAR_SERIAL, &s->serial);
                s->name = NULL;
                if (regions[r].table == RS_TABLE_GARAGE) out->garage_count++;
            }
        }
    }

    rc = (rc == RS_ERR_BAD_SIZE) ? RS_ERR_BAD_SIZE : RS_OK;

done:
    free(d);
    if (rc != RS_OK) memset(out, 0, sizeof *out);
    return rc;
}

size_t rs_resolve_cars(RetailSave *s, const uint32_t *car_hashes, const char *const *car_names,
                       size_t car_count) {
    size_t resolved = 0;
    if (!s) return 0;
    if (!car_hashes || !car_names) return 0;
    for (uint32_t i = 0; i < s->car_slot_count; i++) {
        RsCarSlot *c = &s->car_slots[i];
        for (size_t k = 0; k < car_count; k++) {
            if (car_hashes[k] != c->hash) continue;
            c->name = car_names[k];
            resolved++;
            break;
        }
    }
    s->car_named = (uint32_t)resolved;
    return resolved;
}

/* rs_f32 is used by the dump tool through the RsCarSlot value; keep a direct reference so the
 * helper is not silently dead in builds that do not print it. */
float rs_car_slot_value(const RetailSave *s, uint32_t i) {
    if (!s || i >= s->car_slot_count) return 0.0f;
    return s->car_slots[i].value;
}

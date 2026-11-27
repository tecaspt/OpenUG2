/* retail_save.h — read-only reader for a retail NFSU2 PC profile save.
 *
 * Scope: the "20CM" container, its three CRCs, the driver name, and the career scalars that can
 * be checked against the bytes themselves. Research notes and the evidence per field live in
 * docs/parity/RETAIL-SAVE.md. Nothing here writes a save and nothing here is derived from another
 * project's source.
 */
#ifndef RETAIL_SAVE_H
#define RETAIL_SAVE_H

#include <stddef.h>
#include <stdint.h>

#define RS_HEADER_SIZE   28u  /* magic + total + two block sizes + three CRCs */
#define RS_HEADER_CRC_SPAN 24u/* bytes covered by the header checksum: 0x00..0x17, the field the
                               * CRC at 0x18 itself sits behind (see docs/parity/RETAIL-SAVE.md) */
#define RS_BODY_OFF      28u  /* block A starts here; block B follows at 28 + block A size */
#define RS_TAG_SIZE      8u   /* block A: the body compatibility descriptor */
#define RS_TAG_VALUE     0x10Du
#define RS_NAME_SLOTS    32u  /* the name field's fixed 32-byte span */
#define RS_EVENT_CAPACITY 384u
#define RS_STAGE_CAPACITY 8u
#define RS_HASH_LIST_MAX 512u

enum {
    RS_OK = 0,
    RS_ERR_ARG,            /* null path or null out */
    RS_ERR_IO,             /* file missing, unreadable, or empty */
    RS_ERR_TOO_SMALL,      /* shorter than a header */
    RS_ERR_TOO_LARGE,      /* larger than the allocation guard */
    RS_ERR_BAD_MAGIC,      /* not a "20CM" container */
    RS_ERR_BAD_SIZE,       /* stored total or block sizes disagree with the file */
    RS_ERR_BAD_CHECKSUM,   /* one of the three CRCs does not match */
    RS_ERR_UNKNOWN_VERSION,/* body compatibility tag is not the one layout we decode */
    RS_ERR_TRIPPED         /* an internal invariant failed; fields are not trustworthy */
};

/* One 8-byte career event record. id is an opaque retail event identity, not a text hash: the
 * observed ids form runs of consecutive values, so an id only names an entry in the retail career
 * database, which this reader does not resolve. */
typedef struct RsEvent {
    uint32_t offset; /* file offset of the record */
    uint32_t id;
    uint16_t state;
    uint16_t flag;
} RsEvent;

/* Which of the three car-record tables a slot came from. All three share one 0x20-byte record
 * header (serial at +0x04, ug_hash identity at +0x1C, rating float at +0x08); they differ in what
 * they hold. GARAGE is the owned-car list, SAVED and SPECIAL are configurations. */
enum { RS_TABLE_SAVED = 1, RS_TABLE_GARAGE = 2, RS_TABLE_SPECIAL = 3 };

/* A car record slot: the identity dword, the display float beside it, and the record's serial. The
 * identity resolves to a car folder name only through the caller's table (see rs_resolve_cars); an
 * unresolved slot stays anonymous. */
typedef struct RsCarSlot {
    uint32_t record; /* file offset of the record this slot belongs to */
    uint32_t slot;   /* file offset the identity dword itself was read from */
    uint32_t hash;
    uint32_t serial; /* record +0x04: consecutive across slots, see the header comment */
    float value;     /* the f32 at record +0x08 */
    uint8_t table;   /* RS_TABLE_* */
    const char *name; /* NULL when the hash matches no installed car */
} RsCarSlot;

typedef struct RetailSave {
    /* container */
    uint32_t file_size, size_a, size_b;
    uint32_t header_total;  /* the 0x04 field: the length the container claims to be */
    uint32_t crc_a_stored, crc_b_stored, crc_hdr_stored;
    uint32_t crc_a_computed, crc_b_computed, crc_hdr_computed;
    uint32_t body_tag;
    int layout_ok;  /* 1 when block A is the tag-0x10D framing this reader decodes */
    uint32_t corrupt_ranges; /* on RS_ERR_BAD_CHECKSUM: bit0 header, bit1 block A, bit2 block B */

    /* profile */
    char name[RS_NAME_SLOTS];

    /* career block */
    uint32_t bank;           /* RS_OFF_BANK */
    uint32_t stage_index;    /* RS_OFF_STAGE */
    uint32_t event_count;    /* RS_OFF_EVENT_COUNT; cross-checked below */
    uint32_t event_slots;    /* non-zero records found in the event array */
    uint32_t stock_count;    /* RS_OFF_STOCK_COUNT */
    RsEvent events[RS_EVENT_CAPACITY];
    uint32_t event_records;  /* records kept in events[] (capped) */

    /* car identity inventory, grouped by source table (see RsCarSlot.table) */
    RsCarSlot car_slots[RS_HASH_LIST_MAX];
    uint32_t car_slot_count;
    uint32_t garage_count;   /* slots that came from the owned-car (garage) table */
    uint32_t car_named;      /* slots whose hash resolved to an installed car */
} RetailSave;

/* Name the error code from rs_load(). */
const char *rs_strerror(int code);

/* Recompute the container checksum over d[0,n). */
uint32_t rs_checksum(const uint8_t *d, size_t n);

/* Load path into out, fully bounds-checked. Returns RS_OK or one RS_ERR_*. out is zeroed before
 * any read, so a failed load leaves it safe to inspect. Never reads past the bytes it read. */
int rs_load(const char *path, RetailSave *out);

/* Resolve car identities against a table of (hash, name) pairs, typically built from the
 * installed CARS folder. The table is not copied, so it must outlive s. Returns slots resolved. */
size_t rs_resolve_cars(RetailSave *s, const uint32_t *car_hashes, const char *const *car_names,
                       size_t car_count);

/* The retail car identity hash: h = 0xFFFFFFFF, then h = h * 33 + byte over the ASCII name, which
 * is the repo's own ug_hash/cd_hash — the same function retail profiles tag car records with (see
 * docs/parity/RETAIL-SAVE.md). */
uint32_t rs_hash_car(const char *name);

#endif /* RETAIL_SAVE_H */

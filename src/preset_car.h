#ifndef OPENUG2_PRESET_CAR_H
#define OPENUG2_PRESET_CAR_H
/* Retail preset cars: GLOBALB top-level chunk 0x00030220, 32 records of 824 bytes (docs/parity/PRESET-CARS.md).
 * pc_load decodes one record by preset name into the raw slot words (string hashes), the names those hashes
 * resolve to where the data files carry the string, and a mapping into OpenUG2's look structures. */
#include <stdint.h>
#include <stddef.h>
#include "car_config.h"
#include "career.h"

#define PC_RECORD_BYTES 824
#define PC_MAX_SLOT     200
#define PC_NAME_LEN     72

typedef struct PcSlot {
    int      off;                 /* byte offset inside the 824-byte record */
    uint32_t hash;                /* raw u32 as stored (0 slots are not listed) */
    char     role[24];            /* slot meaning, "" when the offset is not decoded yet */
    char     name[PC_NAME_LEN];   /* resolved string, "" when no string in the data hashes to this word */
} PcSlot;

typedef struct PresetCar {
    char     car[32], preset[32];
    int      row;                          /* record index in the table */
    int      nslot;
    PcSlot   slot[PC_MAX_SLOT];            /* every non-zero word of the customisation block (+0x48..+0x337) and the flag words after it */
    /* mapping into OpenUG2 (zero = follows the kit / stock) */
    N2CarConfig cfg;                       /* body_kit = 1+nn, hood/spoiler/part styles = 101+nn, kit parts 1+nn when they differ from the body kit */
    uint32_t paint[CR_PAINT_SLOTS];        /* part keys (= cd_hash of the colour name): 0 body, 1 rims, 2 calipers, 3 muffler */
    CrVinyl  vinyl[CR_VINYL_LAYERS];       /* design = cd_hash token word, colour[] = VINYL-group part keys */
    /* decoded but with no OpenUG2 equivalent yet */
    char     rim_brand[24];
    int      rim_style;
    int      widebody;                     /* KITWnn number of the widebody door/body parts, -1 = none */
    int      hood_decal;                   /* a hood decal slot is set */
    int      plate_style;                  /* LICENSE_PLATE_STYLEnn number, -1 when the slot is unset */
    uint32_t tint, neon[4], cabin_neon;    /* window tint and neon hashes */
    uint32_t paint_hose, paint_aux;
} PresetCar;

/* Names of every row in the table; returns the count (0 on a malformed table). names[i] is NUL-terminated. */
int pc_list(const char *dataroot, char names[][32], int max);
/* Decodes preset `preset_name` (case-insensitive). Returns 1 on success, 0 on any failure; *out is zeroed first. */
int pc_load(const char *dataroot, const char *preset_name, PresetCar *out);
/* The table parser alone (no name resolution): buf = the whole GLOBALB.BUN image. 1 / 0 as above. */
int pc_parse(const uint8_t *buf, size_t len, const char *preset_name, PresetCar *out);
/* Resolves slot names against the data files of dataroot and fills the mapping fields. */
void pc_resolve(const char *dataroot, PresetCar *pc);
/* Translate decoded part selectors to local geometry and shared-library encodings. */
void pc_runtime_config(const PresetCar *pc, N2CarConfig *out);
#endif

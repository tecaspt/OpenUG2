/* retail_import.h — stage a retail profile payload as an OpenUG2 profile, in memory.
 *
 * A retail NFSU2 PC profile save and an OpenUG2 profile share one payload: block B of the retail
 * file is ST_PAYLOAD_SIZE bytes and the typed fields sit at the same payload offsets
 * (docs/parity/RETAIL-SAVE.md). Staging is therefore a payload hand-off, not a transcode. This
 * header exists so the importer and the loader test cannot drift into using two different staging
 * sequences; writing the file is left to the caller's choice of the existing settings API
 * (st_profile_save for a profile directory, st_profile_serialize for a single file).
 *
 * Scope: staging only. Nothing here reads or writes a file, and nothing here is game code.
 */
#ifndef OPENUG2_RETAIL_IMPORT_H
#define OPENUG2_RETAIL_IMPORT_H

#include "settings.h"

enum {
    RI_OK = 0,
    RI_ERR_ARG,        /* null payload or null destination */
    RI_ERR_NO_NAME,    /* the payload's name field holds nothing */
    RI_ERR_BAD_NAME    /* a name, but not one OpenUG2 accepts — which covers "too long", since
                        * st_profile_name_valid enforces ST_NAME_MAX itself */
};

/* Unpack payload into out, then adopt its name field as the profile name (which is also the
 * profile's directory name), so that packing the state again reproduces the payload byte for byte
 * instead of replacing the typed fields with fresh-profile defaults. A name that is empty or that
 * OpenUG2 would not accept as a profile name is reported, never shortened or sanitised. Returns
 * RI_OK, or an RI_ERR_* code with out untouched; on failure the caller keeps its own name. */
int ri_stage(StProfile *out, const uint8_t payload[ST_PAYLOAD_SIZE]);

/* Name the code from ri_stage(). */
const char *ri_strerror(int code);

#endif /* OPENUG2_RETAIL_IMPORT_H */

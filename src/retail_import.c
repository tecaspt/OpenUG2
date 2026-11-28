/* retail_import.c — stage a retail profile payload as an OpenUG2 profile state (see retail_import.h).
 *
 * The order matters. st_profile_pack_payload writes the typed struct fields over p->raw, so a
 * profile whose raw bytes were patched in while the typed fields still held fresh-profile defaults
 * would silently ship defaults for audio, gameplay, player, TRAX, difficulty, autosave, online and
 * input, keeping only the regions no typed field covers. Unpacking first fills both raw and the
 * typed fields from the source payload, which makes that overwrite a copy of the same bytes.
 */
#include "retail_import.h"

#include <string.h>

const char *ri_strerror(int code) {
    switch (code) {
    case RI_OK:          return "ok";
    case RI_ERR_ARG:     return "bad argument";
    case RI_ERR_NO_NAME: return "the save's name field is empty";
    /* The length limit is stated here because st_profile_name_valid enforces it silently; a user
     * reading only this line cannot otherwise tell "too long" from "contains a slash". */
    case RI_ERR_BAD_NAME:return "the save's name is not a valid OpenUG2 profile name (over 15 bytes,"
                               " empty, or holding a character a file name cannot)";
    default:             return "unknown error";
    }
}

int ri_stage(StProfile *out, const uint8_t payload[ST_PAYLOAD_SIZE]) {
    if (!out || !payload) return RI_ERR_ARG;

    /* The name field is a fixed 32-byte span with no terminator guarantee. Measure it over the whole
     * span first — capped at 32, so a field with no NUL at all still ends cleanly — then copy. The
     * measurement must not stop at the size of the destination, which would make an over-long name
     * indistinguishable from an empty one. */
    size_t n = 0;
    while (n < 32 && payload[ST_OFF_NAME + n]) n++;
    if (!n) return RI_ERR_NO_NAME;

    char name[33];
    memcpy(name, payload + ST_OFF_NAME, n);
    name[n] = '\0';
    /* The name doubles as a profile directory name, so the game's own rules are the gate — they
     * already bound the length at ST_NAME_MAX, which is why there is no separate length check here
     * (a private one would be dead code, and a longer name reaching this function would still be
     * refused by st_profile_name_valid). Refused rather than sanitised: rewriting a driver's name
     * would silently create a profile that player would not recognise. */
    if (!st_profile_name_valid(name)) return RI_ERR_BAD_NAME;

    StProfile next;
    st_profile_defaults(&next, 0);
    st_profile_unpack_payload(&next, payload);
    memcpy(next.name, name, n + 1);
    *out = next;
    return RI_OK;
}

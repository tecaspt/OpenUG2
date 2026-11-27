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
    case RI_OK:              return "ok";
    case RI_ERR_ARG:         return "bad argument";
    case RI_ERR_NO_NAME:     return "the save's name field is empty";
    case RI_ERR_NAME_TOO_LONG:return "the save's name is longer than an OpenUG2 profile name (15 bytes)";
    case RI_ERR_BAD_NAME:    return "the save's name is not a valid OpenUG2 profile name";
    default:                 return "unknown error";
    }
}

int ri_stage(StProfile *out, const uint8_t payload[ST_PAYLOAD_SIZE]) {
    if (!out || !payload) return RI_ERR_ARG;

    /* The name field is a fixed 32-byte span with no terminator guarantee. Read the whole span
     * first — capped there, so a field with no NUL at all still ends cleanly — then judge it. */
    char raw[33];
    size_t n = 0;
    while (n < 32 && payload[ST_OFF_NAME + n]) {
        raw[n] = (char)payload[ST_OFF_NAME + n];
        n++;
    }
    raw[n] = '\0';
    if (!n) return RI_ERR_NO_NAME;
    /* The state's name field is shorter than the save's, and it is also the profile's directory
     * name. A name that does not fit is reported rather than silently shortened: a shortened driver
     * would show up in the game's list as somebody else's profile, with nothing to tell the player. */
    if (n >= sizeof raw || n >= sizeof out->name) return RI_ERR_NAME_TOO_LONG;
    /* The name doubles as a file name, so the game's file-name rules are the gate here. A retail
     * driver name that cannot be a file name is refused rather than sanitised, because rewriting it
     * would silently create a profile the player would not recognise. */
    if (!st_profile_name_valid(raw)) return RI_ERR_BAD_NAME;

    StProfile next;
    st_profile_defaults(&next, 0);
    st_profile_unpack_payload(&next, payload);
    memcpy(next.name, raw, n + 1);
    *out = next;
    return RI_OK;
}

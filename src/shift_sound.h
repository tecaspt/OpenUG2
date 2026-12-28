/* Player gear-bank selection. Names are car identifiers from the installed data. */
#ifndef OPENUG2_SHIFT_SOUND_H
#define OPENUG2_SHIFT_SOUND_H
#include <ctype.h>
#include <string.h>

enum { SHIFT_MED, SHIFT_SML, SHIFT_LRG, SHIFT_TK, SHIFT_FAMILIES, SHIFT_STAGES = 4,
       SHIFT_COUNT = SHIFT_FAMILIES * SHIFT_STAGES };

/* Match one complete, case-insensitive identifier in a space-separated set. */
static inline int shift_name_in(const char *name, const char *set)
{
    if (!name || !*name) return 0;
    size_t n = strlen(name);
    while (*set) {
        size_t len = strcspn(set, " "), i = 0;
        while (i < n && i < len && toupper((unsigned char)name[i]) == set[i]) i++;
        if (i == n && i == len) return 1;
        set += len;
        while (*set == ' ') set++;
    }
    return 0;
}

/* Zero is the historical MED_Base fallback for unknown cars and zeroed inputs. */
static inline int shift_sound_select(const char *name, int transmission)
{
    const char *supported = "PEUGOT PEUGOT106 MIATA FOCUS CORSA COROLLA 240SX CIVIC HUMMER "
        "NAVIGATOR ESCALADE TIBURON TT SENTRA CELICA IS300 SUPRA GOLF A3 RSX ECLIPSE "
        "3000GT RX7 RX8 350Z G35 GTO MUSTANGGT SKYLINE LANCEREVO8 IMPREZAWRX";
    if (!shift_name_in(name, supported)) return 0;
    int level = transmission < 0 ? 0 : transmission > 3 ? 3 : transmission;
    int family = SHIFT_SML;
    if (shift_name_in(name, "HUMMER NAVIGATOR ESCALADE")) family = SHIFT_TK;
    else if (shift_name_in(name, "GTO MUSTANGGT")) family = SHIFT_LRG;
    else if (shift_name_in(name, "TIBURON IS300 ECLIPSE G35 3000GT 350Z TT SKYLINE SUPRA")) family = SHIFT_MED;
    if (shift_name_in(name, "350Z TT RX7 RX8") && level == 0) level = 1;
    else if (shift_name_in(name, "SKYLINE") && level < 2) level++;
    else if (shift_name_in(name, "SUPRA")) {
        if (level == 3) family = SHIFT_LRG;
        else level++;
    } else if (shift_name_in(name, "IMPREZAWRX") && level < 3) level++;
    return family * SHIFT_STAGES + level;
}
#endif

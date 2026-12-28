/* Select the recorded turbo family for a supported player-car identifier. */
#ifndef OPENUG2_TURBO_SOUND_H
#define OPENUG2_TURBO_SOUND_H
#include "shift_sound.h"

enum { TURBO_SML1, TURBO_SML2, TURBO_MED, TURBO_TRUCK, TURBO_FAMILIES,
       TURBO_STAGES = 3, TURBO_COUNT = TURBO_FAMILIES * TURBO_STAGES };

/* Unknown cars keep the procedural fallback. */
static inline int turbo_sound_select(const char *name, int upgrade)
{
    const char *supported = "PEUGOT PEUGOT106 MIATA FOCUS CORSA COROLLA 240SX CIVIC HUMMER "
        "NAVIGATOR ESCALADE TIBURON TT SENTRA CELICA IS300 SUPRA GOLF A3 RSX ECLIPSE "
        "3000GT RX7 RX8 350Z G35 GTO MUSTANGGT SKYLINE LANCEREVO8 IMPREZAWRX";
    if (!shift_name_in(name, supported)) return -1;
    int level = upgrade < 0 ? 0 : upgrade > 3 ? 3 : upgrade;
    int family = TURBO_SML1;
    if (shift_name_in(name, "HUMMER NAVIGATOR ESCALADE GTO MUSTANGGT")) family = TURBO_TRUCK;
    else if (shift_name_in(name, "PEUGOT CELICA A3 LANCEREVO8")) family = TURBO_SML2;
    else if (shift_name_in(name, "TIBURON IS300 SUPRA ECLIPSE TT RX8 350Z G35 3000GT SKYLINE RX7 IMPREZAWRX")) family = TURBO_MED;
    int stage = level > 0 ? level - 1 : 0;
    if (shift_name_in(name, "ECLIPSE 3000GT SKYLINE RX7 IMPREZAWRX")) stage = level < 2 ? level : 2;
    if (level == 3 && shift_name_in(name, "RSX")) { family = TURBO_SML2; stage = 2; }
    return family * TURBO_STAGES + stage;
}
#endif

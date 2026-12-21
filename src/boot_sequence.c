#include "boot_sequence.h"

/* The table is an ordered reference, not proof that every package is shown. */
static const BootEntry entries[] = {
    {"DiscErrorPC.fng", NULL}, {"MC_Bootup.fng", NULL},
    {"LS_BlankMovie.fng", NULL}, {"LS_EAlogo.fng", "ealogo_en"},
    {"LS_THXMovie.fng", "THX_logo"}, {"LS_PSAMovie.fng", "PSA_en"},
    {"UG_LS_IntroFMV.fng", "FMVOpening"}, {"UG_LS_Splash.fng", NULL},
    {"MC_Background.fng", NULL}, {"UI_Main.fng", NULL}
};
const BootEntry *boot_entries(size_t *count) {
    if (count) *count = sizeof entries / sizeof entries[0];
    return entries;
}
int boot_splash_timeout(double elapsed_seconds) { return elapsed_seconds > 30.0; }

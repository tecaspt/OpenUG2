#include "boot_sequence.h"
#include <assert.h>
#include <string.h>
int main(void) {
    static const char *const packages[] = {"DiscErrorPC.fng", "MC_Bootup.fng", "LS_BlankMovie.fng", "LS_EAlogo.fng", "LS_THXMovie.fng", "LS_PSAMovie.fng", "UG_LS_IntroFMV.fng", "UG_LS_Splash.fng", "MC_Background.fng", "UI_Main.fng"};
    static const char *const movies[] = {NULL, NULL, NULL, "ealogo_en", "THX_logo", "PSA_en", "FMVOpening", NULL, NULL, NULL};
    size_t n; const BootEntry *e = boot_entries(&n);
    assert(n == sizeof packages / sizeof packages[0]);
    for (size_t i = 0; i < n; ++i) {
        assert(!strcmp(e[i].package, packages[i]));
        assert((!e[i].movie && !movies[i]) || (e[i].movie && movies[i] && !strcmp(e[i].movie, movies[i])));
    }
    assert(!boot_splash_timeout(0)); assert(!boot_splash_timeout(30)); assert(boot_splash_timeout(30.001));
    return 0;
}

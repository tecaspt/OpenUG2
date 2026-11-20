/* fe_status.h -- career status family (UI_Status_Master/Region/Career/DVD.fng, GLOBAL/GlobalB.lzc).

The retail packages carry no screen-push (no SCREEN_REPLACE anywhere - see tools/fng_response_dump.c
and the task log): navigation is the app posting hashed events and swapping the whole visible package.
So this screen is a page enum {MASTER, CAREER, REGION, DVD}, each page its own package with the shared
tab chrome; the host swaps the page (Left/Right on the tab strip, Accept on the Career/Region/DVD tab
of the master) and re-binds the new package, exactly the SMS host's swap-on-event model (fe_sms.c),
not a navigation stack.

Two layers like fe_lot.c: a pure state machine (fstat_open/fstat_input) and the binding of that state
into the authored package (fstat_bind/fstat_sync). Progress values come from the career getters
(career.h), which is why the state machine borrows the read-only CareerState/CareerData pointers
rather than copying them. Decoupled from SDL/GL/drawing. */
#ifndef OPENUG2_FE_STATUS_H
#define OPENUG2_FE_STATUS_H

#include <stdint.h>

#include "career.h"        /* CareerState, CareerData (borrowed, read-only) */
#include "career_data.h"   /* CareerData, CdStage, CD_CAT_* */

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { FSTAT_MASTER = 0, FSTAT_CAREER, FSTAT_REGION, FSTAT_DVD } FstatPage;

typedef enum { FSTAT_EV_NONE = 0, FSTAT_EV_BACK } FstatEvent;

#define FSTAT_DVD_WINDOW 4   /* [data] UI_Status_DVD.fng shows four cover panels at once */
#define FSTAT_FILL_SLOTS 16  /* owned string slots in FeStatus.fill (max page writes: career 7 labels) */

typedef struct FeStatus {
    FstatPage page;
    int tab;                  /* master: which tab (0=Career 1=Region 2=DVD) is highlighted */
    int region;               /* region (stage) index shown on the Region page: 1..CD_MAX_REGIONS-1 */
    int nregion;              /* highest region index with a stage row, from cd */
    int dvd_first;            /* first DVD cover (0..CR_DVD_COVERS-1) in the four-panel window */
    int confirm_quit;         /* master: the first Accept asked "leave status?"; the second leaves */
    /* [data] Career-page statistic rows (UI_Status_Career.fng: seven label/value pairs). The value
     * column and each label are documented in docs/parity/CAREER-STATUS.md 5. */
    char value[7][24];        /* right column, top (Region 1) row first */
    /* text_override is a borrowed const char * that the scene keeps until the next bind (ugui_scene.c
     * reads it at draw time), so every string written into a node must outlive the sync call. Career
     * uses `value`; the Region, DVD and career-label strings are copied into this owned pool by
     * fstat_sync (one row each), so they survive relayout and drawing. 64 bytes is the widest source
     * any sync writes (the DVD title), so the copy is never truncated. */
    char fill[16][64];
    const CareerState *cs;    /* borrowed; NULL on the master chrome page */
    const CareerData *cd;     /* borrowed; may be NULL (values then read as zero) */
    const char *profile_name; /* borrowed, for the master header; NULL -> retail default */
    unsigned bar_z_latched;     /* 1 bit per career slider: the knob of bar k was raised to the BG
                                 * plane (z 47) once for the currently bound scene, so the moving green
                                 * fill never covers it (fe_status.c set_bar); cleared on every bind. */
    char status[160];
} FeStatus;

/* Opens the family on the master (tab-menu) page. `cs`/`cd` are borrowed, not copied; either may be
 * NULL (the chrome and headers still draw, the value nodes read zero). `profile_name` fills the
 * master's PLAYER NAME node. */
void fstat_open(FeStatus *s, const CareerState *cs, const CareerData *cd, const char *profile_name);

/* `in` is an FesInput (fe_screen.h): LEFT/RIGHT move the browsed page (wrapping) or the region /
 * DVD-cover window on the Region/DVD pages; ACCEPT on the master opens the highlighted tab and a
 * second Accept leaves (or the first leaves on a sub page -> BACK); BACK returns a sub page to the
 * master and the master to the caller (FSTAT_EV_BACK). The page after a tab-opening Accept changes,
 * which is the host's cue to re-bind the new package. */
FstatEvent fstat_input(FeStatus *s, int in);

/* Page now shown; FSTAT_MASTER is where a freshly opened family sits. */
FstatPage fstat_page(const FeStatus *s);

/* ---- package binding (gui_view.h) ---- */
struct GvScreen;
struct UgAssets;
/* Loads the package of the current page and verifies it against its fe_binding.h identity set. 0 and
 * s->status (or the screen's) on failure - fail closed like fel_bind. */
int fstat_bind(FeStatus *s, struct GvScreen *scr, const struct UgAssets *a);
/* Writes progress into the value nodes of the current page and hides any sibling the career getters
 * cannot fill, then relayouts. No-op when the screen is not loaded. */
void fstat_sync(FeStatus *s, struct GvScreen *scr);

#ifdef __cplusplus
}
#endif
#endif

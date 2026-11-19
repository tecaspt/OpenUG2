/* fe_magazine.h -- career magazine cover screens (FRONTEND/FrontB.lzc -> UI_MagazineSelect/
 * UI_MagazineView/... .fng), task AS.

Like fe_status.c and fe_sms.c this is a two-layer module: a pure state machine (fmag_open /
fmag_input / fmag_page: which covers the player earned, which one the list browses, which one is open
in the reader) and the binding of that state into the authored package (fmag_bind / fmag_sync).
Navigation is host page-swap, not a nav stack: the retail packages carry no SCREEN_PUSH (see the task
AS census), so a page is a whole-package swap, the SMS precedent.

The magazine covers are the career award table's magazine rows (career.h cr_cover_magazine,
docs/parity/CAREER-STATUS.md); the list shows the ones cr_mag_won() marks earned. The retail reader
frame (UI_MagazineView.fng) draws U2_magazine_texture.tga cover strips around a runtime photo and no
cover artwork ships in the data, so the "photo" is substituted with the player's current car render
(decision 4 in TASK-AS-LOG.md, recorded in docs/parity/CAREER-STATUS.md): fmag_open() is told the car
body's render texture index and fmag_sync() points the reader frame's photo slot at it. Pure C99: no
SDL, no GL. */
#ifndef OPENUG2_FE_MAGAZINE_H
#define OPENUG2_FE_MAGAZINE_H

#include <stdint.h>

#include "career.h"        /* CareerState, CareerData (borrowed, read-only), CrCover */

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { FMAG_SELECT = 0, FMAG_VIEW } FmagPage;

typedef enum { FMAG_EV_NONE = 0, FMAG_EV_BACK } FmagEvent;

#define FMAG_WINDOW 3      /* [data] UI_MagazineSelect.fng authors three cover-slot images as children
                            * of the content group 0x000dd2ff (name hash 0x371f1c93): the browse strip */

typedef struct FeMagazine {
    FmagPage page;
    int first;                 /* first earned cover (0-based into won[]) in the browse window */
    int sel;                   /* selected cover inside the window (0..FMAG_WINDOW-1) */
    int nwon;                  /* how many of the 20 magazine covers the player has earned */
    int won[CR_MAG_COVERS];    /* mask indices (cr_mag_index space) of the earned covers, in career order */
    int photo;                 /* texture (library index + 1) for the reader photo = the car render, or 0 */
    const CareerState *cs;     /* borrowed; NULL -> the list reads as empty */
    const CareerData *cd;      /* borrowed */
    char caption[48];          /* owned storage for the select-page caption; the scene's text_override
                                * borrows it until the next bind (same lifetime rule as FeStatus.fill). */
    char status[160];
} FeMagazine;

/* Opens the flow on the select screen. `cs`/`cd` are borrowed. The won-cover list is rebuilt from
 * cr_mag_won() in career order (the same order cr_cover_magazine() publishes). `photo` is the render
 * texture the reader shows (library index + 1, or 0 to leave the authored frame placeholder). */
void fmag_open(FeMagazine *s, const CareerState *cs, const CareerData *cd, int photo);

/* Page now shown. */
FmagPage fmag_page(const FeMagazine *s);

/* `in` is an FesInput (fe_screen.h). On SELECT, LEFT/RIGHT scroll the browse window (and the selection
 * within it), ACCEPT opens the selected cover in the reader (no-op when the list is empty), and BACK
 * leaves the family (FMAG_EV_BACK). On VIEW, ACCEPT or BACK returns to SELECT. The page after an
 * ACCEPT/BACK that changes it is the host's cue to re-bind the new package. */
FmagEvent fmag_input(FeMagazine *s, int in);

/* The cover the reader shows: a mask index into cr_cover_magazine(), or -1 on the select page. */
int fmag_shown(const FeMagazine *s);

/* ---- package binding (gui_view.h) ---- */
struct GvScreen;
struct UgAssets;
/* Loads the package of the current page and verifies it against its fe_binding.h identity set. 0 and
 * scr->status on failure - fail closed like fe_sms_bind. */
int fmag_bind(FeMagazine *s, struct GvScreen *scr, const struct UgAssets *a);
/* Fills the reader frame's photo slot with the car render (VIEW) and hides the browse-strip slots the
 * player has not earned (SELECT), then relayouts. No-op when the screen is not loaded. */
void fmag_sync(FeMagazine *s, struct GvScreen *scr);

#ifdef __cplusplus
}
#endif
#endif

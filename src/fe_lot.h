/* fe_lot.h -- career Car Lot screen (UI_CareerCarLot.fng, FRONTEND/FrontB.lzc), M6 W4.
 *
 * Two layers, like fe_car.c: a pure state machine (fel_open / fel_input / fel_advance: browsing,
 * the modal purchase confirmation, the must-buy Back block) and the binding of that state into the
 * authored package (fel_bind / fel_sync). The host (fe_menu.c) turns FEL_EV_* into FemRequests.
 * Decoupled from career.h: FeLotCar has the same field layout as the career unit's CrLotCar. */
#ifndef OPENUG2_FE_LOT_H
#define OPENUG2_FE_LOT_H

#include <stdint.h>
#include "gui_dialog.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct FeLotCar { char name[32]; int32_t price; uint8_t owned, starter, rated; float rating[3]; /* accel, top speed, handling in [0,1] (car_rating.h) */ } FeLotCar;

#define FEL_MAX 48

/* Caption shown in the screen header (0xddf04). */
typedef enum {
    FEL_MSG_NONE = 0,        /* CAREER_CAR_LOT_TITLE 0x7edc9715 "Car Lot" */
    FEL_MSG_MUST_BUY,        /* CAR_LOT_MUST_BUY 0x272ebeba */
    FEL_MSG_SAME_CAR,        /* CAR_SELECT_SAME_CAR 0x7ee84e4e, %s = car display name */
    FEL_MSG_FULL, FEL_MSG_NO_FUNDS, FEL_MSG_SAVE_FAILED, FEL_MSG_UNAVAILABLE
} FelMsg;
typedef enum { FEL_EV_NONE = 0, FEL_EV_BUY, FEL_EV_LEAVE } FelEvent;

typedef struct {
    int button, touch;             /* zero button disarms the press */
    int64_t device, finger;
    float x, y;
} FelPress;

typedef struct FeLot {
    FeLotCar car[FEL_MAX];
    int n, sel;
    uint32_t make_logo[FEL_MAX];
    int must_buy;            /* Back is refused (CAR_LOT_MUST_BUY) until a car is bought */
    GuiDialog purchase;
    FelPress press;
    FelMsg msg;
    long long bank;
    float preview_wait;
    char preview[32];        /* car for the 3D preview, after the same 0.3 s debounce as QR Car Select */
    int preview_blocked;     /* asset failure suppresses dwell until selection changes */
    float header_scale;      /* view: scale the header carries (1 = authored size) */
    char caption[192], question[512], cash[48], status[160];
} FeLot;

/* Copies at most FEL_MAX cars; selection starts on the first car not owned (else the first). */
void fel_open(FeLot *l, const FeLotCar *cars, int n, int must_buy, long long bank);
/* A must-buy visit cannot return to free roam without a purchase. */
void fel_buy_failed(FeLot *l, const char *model, int save_failed);
/* An explicit Accept can request one retry after a preview asset failure. */
void fel_preview_retry(FeLot *l);
/* Dispatch modal events in arrival order. A nonpositive window size disables pointer answers. */
union SDL_Event;
GdInput fel_dialog_event(FeLot *l, const union SDL_Event *e, int w, int h);
int fel_leave_allowed(int must_buy);
/* Browses the lot or routes input to the active purchase dialog. */
FelEvent fel_input(FeLot *l, int in);
FelEvent fel_advance(FeLot *l, float seconds);
/* Name of the browsed car ("" when the lot is empty). */
const char *fel_selected(const FeLot *l);
void fel_format_cash(char *out, unsigned cap, long long bank);

/* ---- package binding (gui_view.h) ---- */
struct GvScreen;
struct UgAssets;
void fel_purchase_text(FeLot *l, const struct UgAssets *a);
typedef enum { FEL_REGION_US, FEL_REGION_EU, FEL_REGION_JP, FEL_REGION_OTHER } FelRegion;
/* Retail region is independent of installed language files. */
FelRegion fel_logo_region(const char *setting);
const char *fel_logo_make(FelRegion region, int english, unsigned index, const char *make);
/* Fill the make texture keys for the supplied car names. */
void fel_make_logos(FeLot *l, const struct UgAssets *a);
/* Loads UI_CareerCarLot.fng, verifies its identities and resolves stock ratings and make textures. */
int fel_bind(FeLot *l, struct GvScreen *s, const struct UgAssets *a);
/* Updates the selected car name, make logo and rating bars, plus the cash and caption. */
void fel_sync(FeLot *l, struct GvScreen *s);

#ifdef __cplusplus
}
#endif
#endif

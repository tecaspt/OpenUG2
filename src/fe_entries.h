/* fe_entries.h -- entry catalogues of the retail front-end carousels (UI_Main.fng, UI_QRModeSelect.fng).
 *
 * Pure data and rules, no GL/SDL. Icon and label keys are data lookup keys (ug_hash_upper of the stored
 * texture / language names) into the user's install. Main-menu order: tools/ugui_demo_orig.c (SPEC 6.4 /
 * 15.9, PC build); the Quick Race mode order is [inferred] until observed. */
#ifndef OPENUG2_FE_ENTRIES_H
#define OPENUG2_FE_ENTRIES_H

#include <stdint.h>

#include "gui_carousel.h"          /* GC_MAX */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct FeEntry { int id; uint32_t icon_key, label_key; const char *icon_name, *label; int disabled, inert; } FeEntry;   /* inert: focusable, choosing it does nothing */

enum { FE_MAIN_CAREER, FE_MAIN_QUICK_RACE, FE_MAIN_GO_ONLINE, FE_MAIN_LAN, FE_MAIN_CUSTOMIZE, FE_MAIN_PROFILE, FE_MAIN_OPTIONS,
       FE_MAIN_SPLIT_SCREEN };   /* not in the PC list: added after Quick Race while a second controller source exists */
enum { FE_CAREER_RESUME, FE_CAREER_NEW };   /* UI_StartCareer.fng entries (M6) */
enum { FE_MODE_CIRCUIT, FE_MODE_SPRINT, FE_MODE_DRAG, FE_MODE_DRIFT, FE_MODE_STREET_X, FE_MODE_URL, FE_MODE_FREE_RUN, FE_MODE_OUTRUN };

/* Main menu: the 7 PC entries in list order, plus "2 Player Split-Screen" while its bit is set. Bit k of `enabled_mask` enables entry FE_MAIN_k; Go Online and
 * LAN are always focusable; Go Online is inert (retail lands on it; not implemented), LAN is while its bit is clear. Returns the entry count. */
int fe_main_entries(FeEntry out[GC_MAX], unsigned enabled_mask);
/* Career start (UI_StartCareer.fng): Resume (enabled only with a save) then New.
 * confirm_new is retained for callers; the menu owns modal confirmation. Returns 2. */
int fe_career_entries(FeEntry out[GC_MAX], int has_save, int confirm_new);

/* Career crib "The Garage" (UI_CareerCrib.fng), retail builder 0x4af820: eight entries in this
 * order, label / icon keys as the retail code pushes them (reports/parity/garage-hub-RE.md). */
enum { FE_CRIB_EXPLORE, FE_CRIB_WORLD_MAP, FE_CRIB_CAR_SELECT, FE_CRIB_PARTS, FE_CRIB_PERF,
       FE_CRIB_REWARDS, FE_CRIB_SAVE, FE_CRIB_MAIN_MENU, FE_CRIB_COUNT };
int fe_crib_entries(FeEntry out[GC_MAX]);
/* Crib View Rewards submenu (UI_CribRewardOptionsMain.fng), retail builder 0x4afb5e-0x4afcf7. */
enum { FE_REWARD_MAGAZINES, FE_REWARD_DVD, FE_REWARD_SPONSORS, FE_REWARD_COUNT };
int fe_reward_entries(FeEntry out[GC_MAX], unsigned available);
/* Quick Race mode select: 7 entries, all enabled. */
int fe_mode_entries(FeEntry out[GC_MAX]);
/* LAN order 0x4b2d60..0x4b2f82: six races, then Outrun; no Free Run. */
int fe_lan_mode_entries(FeEntry out[GC_MAX]);
/* N2_RACE_* (race.h) of a FE_MODE_*; -1 for Free Run (and for an unknown mode). */
int fe_mode_race_kind(int mode);

#ifdef __cplusplus
}
#endif
#endif

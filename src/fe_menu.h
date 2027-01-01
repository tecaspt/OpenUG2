/* fe_menu.h -- host adapter of the retail front end (UI_Main, UI_QRModeSelect, PC_Loading and, from
 * Phase 2, the track / options / car screens). Modelled on pause_menu.c: its own UgAssets (front-end
 * package set), UgGL and canvas; every screen is the authored retail package evaluated through
 * gui_view.h. Fail closed: if a package, art or font cannot be bound the screen is not drawn
 * (fem_visual_available() == 0, fem_status() says why); no native fallback art.
 *
 * Input: keyboard, controller, mouse and SDL's emulated mouse events for touch (iOS taps arrive as
 * mouse events, the same path as pause_menu_event). */
#ifndef OPENUG2_FE_MENU_H
#define OPENUG2_FE_MENU_H
#include "fe_garage.h"
#include "lan.h"

#include <SDL.h>
#include "race_rules.h"
#include "fe_lot.h"
#include "fe_sms.h"
#include "career.h"
#include "fe_perf.h"
#include "fe_paint.h"
#include "fe_sponsor.h"
#include "fe_vinyl.h"
#include "fe_worldmap.h"
#include "fe_status.h"
#include "fe_magazine.h"

#ifdef __cplusplus
extern "C" {
#endif

struct GameCatalog;                /* game_catalog.h */

typedef enum { FEM_REQ_NONE = 0, FEM_REQ_QUICK_RACE, FEM_REQ_FREE_RUN, FEM_REQ_QUIT, FEM_REQ_CAREER,
               FEM_REQ_LOT_BUY,       /* M6: buy the lot car named in `car` (second Accept on the Car Lot) */
               FEM_REQ_CAREER_ROAM,   /* M6: leave a career sub-screen back to free roam */
               FEM_REQ_SET_DESTINATION, /* Task S: destination carries world XY and explicit identity */
               FEM_REQ_PAINT_BUY, FEM_REQ_PERF_BUY, FEM_REQ_SPONSOR_SIGN,       /* performance shop: buy perf_cat / perf_lvl / perf_comp (-1 = the package) */
               FEM_REQ_VINYL_BUY,     /* graphics shop vinyl layer: the fe_vinyl request in `vinyl` */
               FEM_REQ_AWARD_CONFIRM, FEM_REQ_AWARD_CLOSE,
               FEM_REQ_CRIB,          /* career crib entry chosen: event_id = FE_CRIB_* (host routes it) */
               FEM_REQ_CRIB_CAR,      /* selected owned car */
               FEM_REQ_CRIB_REWARD,   /* crib View Rewards entry chosen: event_id = FE_REWARD_* */
               FEM_REQ_CRIB_SAVE_WRITE, /* write the current career, then report its result */
               FEM_REQ_PROFILE_DELETE, /* profile manager: the retail three-button question answered Delete;
                                       * name carries the profile; the host calls fem_profile_delete_result */
               FEM_REQ_CLEAR_DESTINATION
} FemReqKind;
typedef struct FemCarAuxSnapshot {
    GarageConfig config; uint32_t paint[3]; int career;
    uint32_t decal_layout[CR_DECAL_ZONES],decal_part[CR_DECAL_SLOTS],decal_colour[CR_DECAL_SLOTS];
} FemCarAuxSnapshot;
typedef struct FemRequest { FemReqKind kind; int event_id; char car2[32]; FemCarAuxSnapshot car2_aux;   /* split screen: player two's car, else empty */
                            char car[32], track[16]; int laps, difficulty; RrOptions rules; FeMapDestination destination;
                            int sponsor_index; int paint_index; int perf_cat, perf_lvl, perf_comp; FeVinylRequest vinyl; } FemRequest;
struct ChyronSong;                       /* music_chyron.h */
typedef enum { FEM_SCR_NONE = 0, FEM_SCR_MAIN, FEM_SCR_QR_MODE, FEM_SCR_QR_TRACK, FEM_SCR_QR_OPTIONS, FEM_SCR_QR_CAR, FEM_SCR_LOADING, FEM_SCR_OPTIONS, FEM_SCR_PROFILE, FEM_SCR_CAREER, FEM_SCR_GARAGE, FEM_SCR_CAREER_LOT, FEM_SCR_WORLD_MAP, FEM_SCR_CAREER_PERF, FEM_SCR_CAREER_PAINT, FEM_SCR_SMS, FEM_SCR_SPONSOR, FEM_SCR_CAREER_VINYL, FEM_SCR_CAREER_STATUS, FEM_SCR_MAGAZINE, FEM_SCR_AWARD, FEM_SCR_CRIB, FEM_SCR_CRIB_REWARDS, FEM_SCR_DYNO, FEM_SCR_TITLE, FEM_SCR_LAN, FEM_SCR_LAN_ROOM } FemScreen;
typedef struct FeMenu FeMenu;
void fem_open_award(FeMenu *, const CrAwardFlow *, const CareerState *, const CareerData *);
void fem_award_back_draw(FeMenu *, const CrAwardFlow *, const CareerData *, int width, int height);
int fem_award_photo(FeMenu *, const unsigned char *rgb, int width, int height);
int fem_award_capture_ready(const FeMenu *);
void fem_set_cover_storage(FeMenu *, const char *root, const char *profile);
void fem_cover_updated(FeMenu *, CrAward award);
/* Crib save: opens the memory-card confirmation or starts an autosave. The
 * host answers FEM_REQ_CRIB_SAVE_WRITE with a success/failure result. */
void fem_open_crib_save(FeMenu *, const char *profile, int autosave, int exists);
void fem_crib_save_result(FeMenu *, int success);
int fem_crib_save_page(const FeMenu *);


/* `cat` is borrowed (must outlive the menu); NULL is allowed (race modes then report an error and stay).
 * `allow_quit`: Back on the main menu requests FEM_REQ_QUIT (off on iOS). Needs a current GL context. */
FeMenu *fem_create(const char *dataroot, const struct GameCatalog *cat, int allow_quit);
void fem_destroy(FeMenu *m);
/* Opens (or switches to) a screen; FEM_SCR_NONE closes. */
void fem_open(FeMenu *m, FemScreen screen);
/* Prepare a complete Main while the previously presented loading frame stays up. */
int fem_prepare_main(FeMenu *m);
void fem_close(FeMenu *m);
/* Reopens QR_TRACK and exposes the launch failure through fem_status(). */
void fem_show_error(FeMenu *m, const char *message);
int fem_is_open(const FeMenu *m);
/* Whether finger gestures can navigate the current list without crossing a modal. */
int fem_browse(const FeMenu *m);
FemScreen fem_screen(const FeMenu *m);
/* A career shop screen: its own retail room shows behind it. */
int fem_in_career_shop(const FeMenu *m);
int fem_uses_main_preview(FemScreen screen);
int fem_uses_showroom(const FeMenu *m);
int fem_wants_picture(const FeMenu *m);
int fem_showroom_car_ready(const FeMenu *m, const char *car);
void fem_set_showroom(FeMenu *m, int drawn);
/* The car and track the world currently shows (NUL-terminated names; NULL leaves one unchanged). */
void fem_set_current(FeMenu *m, const char *car, const char *track);
/* Opens the loading screen (PC_Loading.fng) for a launch; event_id < 0 for Free Run. */
void fem_set_loading(FeMenu *m, int event_id);
void fem_event(FeMenu *m, const SDL_Event *e, SDL_Window *win);
/* Advances UI time; returns the request produced by a completed choice (kind NONE otherwise). */
FemRequest fem_update(FeMenu *m, float seconds);
/* Draws the screen over its assigned backdrop. Inside a frame, outside a pass. */
void fem_draw(FeMenu *m, int w, int h);
/* Display the authored boot splash when its resources are available. */
int fem_boot_splash_open(FeMenu *m);
/* Retail boot Save/Load dialog: opens "Would you like to create a new profile?" (Yes -> Create
 * flow then Main, No -> Main without a profile) when no profile exists on disk. Returns 1 when
 * shown; once per run, normal boots only. */
int fem_boot_profile_prompt(FeMenu *m);
/* The same prompt over the title picture, as retail shows it (screen FEM_SCR_TITLE; keeps the
 * loaded boot splash behind). Returns 1 when shown: run events/update/draw until
 * !fem_boot_prompt_open, then open Main and call fem_boot_profile_resume. */
int fem_boot_title_prompt(FeMenu *m);
void fem_boot_profile_resume(FeMenu *m);     /* after Yes on the title: enter the Create flow */
int fem_boot_prompt_open(const FeMenu *m);   /* the boot dialog is up (or exiting) */
void fem_boot_splash_draw(FeMenu *m, int w, int h, float dt_ms);
void fem_boot_splash_close(FeMenu *m);
int fem_lot_confirming(const FeMenu *m);
/* Car shown in the 3D preview behind the screen ("" when the screen has none). */
const char *fem_preview_car(const FeMenu *m);
int fem_visual_available(const FeMenu *m);
const char *fem_status(const FeMenu *m);

/* Shared Phase-2 model and renderer adapters (no host/world ownership). */
#include "game_catalog.h"
#include "fe_profile.h"
#include "garage.h"
#include "gui_view.h"
enum { FEM_APPLY_GRAPHICS=1, FEM_APPLY_REINIT=2, FEM_APPLY_PROFILE=4, FEM_APPLY_PREVIEW=8 };
/* Optional storage/caps overrides before opening Options/Profile. No writes on creation. */
int fem_set_storage(FeMenu *,const char *settings_path,const char *profile_root);
void fem_set_caps(FeMenu *,const StGfxCaps *);
struct OmHostRow;
void fem_set_resolution(FeMenu *,const struct OmHostRow *);
void fem_set_camera_option(FeMenu *,const int *);
void fem_set_graphics(FeMenu *,const StGraphics *);
unsigned fem_take_apply(FeMenu *);
const StGraphics *fem_graphics(const FeMenu *);
const StProfile *fem_current_profile(const FeMenu *);
int fem_options_page(const FeMenu *);
/* EA TRAX page: the song texts it lists (borrowed, music_chyron.h) and the song picked with Accept, else -1. */
void fem_set_songs(FeMenu *, const struct ChyronSong *);
int fem_take_song(FeMenu *);
/* Controls page: the bindings it edits and how the host stores them and reads a pad during a capture.
 * Without this the options hub has no Controls entry. */
typedef struct FemControls {
    struct CbBindings *bindings;
    CmPlatform platform;
    int  (*save)(void *user);                                   /* 0 = stored */
    void (*sample)(void *user, int pad, CbPadSample *out);
    void *user;
} FemControls;
void fem_set_controls(FeMenu *, const FemControls *);
/* Profile-manager delete: the retail three-button question (GenericDialog_ThreeButton:
 * Delete / No / Cancel) answers through the same in-menu dialog path the options screen uses, so
 * the keyboard (arrows/Return/Escape), controller (D-pad/A/B) and a row tap all work.
 * fem_update returns FEM_REQ_PROFILE_DELETE when Delete completes; No and Cancel close the dialog
 * and return to the profile manager. `fem_profile_delete_result` keeps the menu locked until the
 * host has run the deletion (rc 0 = deleted; non-zero reopens the manager with `msg` shown).
 * Without a `del` hook the manager falls back to the historic second-press confirm. */
int fem_set_profile_delete(FeMenu *, int (*del)(FeMenu *, const char *name));
int fem_save_question(const FeMenu *);       /* 1 while "Save the profile named ...?" is up (leaving Options) */
FeProfile *fem_profile_handle(FeMenu *);      /* the menu's profile handle for host hooks (NULL-safe) */
int fem_profile_delete_pending(const FeMenu *);   /* waiting on the host (no-hook path) */
int fem_profile_delete_question(const FeMenu *);
/* The last answer the profile-delete question gave (GD_RES_NONE until one has;
 * cleared when the next question opens). Lets a caller tell Delete from No/Cancel
 * even though the request channel only carries the delete itself. */
GdResult fem_profile_delete_answer(const FeMenu *);  /* the retail question is on screen */
void fem_profile_delete_result(FeMenu *, int rc, const char *msg);

/* M6: enables Main > Career (career data loaded) and says whether the current profile has a save.
 * Choosing Career returns FEM_REQ_CAREER with event_id 1 = new career, 0 = continue, car = current car. */
void fem_set_career(FeMenu *, int available, int has_save);
void fem_set_track_data(FeMenu *, const CareerData *, const CareerState *, const char *profile);
/* Two players can race on this machine: shows "2 Player Split-Screen" on the main menu. */
void fem_set_split(FeMenu *, int available);
struct LapRecords_;
void fem_set_records(FeMenu *, const struct LapRecords_ *);   /* borrowed: the player's best per track */
struct Lan;
void fem_set_lan(FeMenu *, struct Lan *);   /* borrowed; the host updates it every frame. NULL: LAN on Main does nothing */
/* M6 Car Lot (UI_CareerCarLot.fng): left/right browse `cars` (previewed through fem_preview_car), Accept asks
 * CAR_SELECT_CONFIRM_CHOOSE_CAR and a second Accept returns FEM_REQ_LOT_BUY (car = name). Back returns
 * FEM_REQ_CAREER_ROAM unless `must_buy` (then the CAR_LOT_MUST_BUY caption). An owned car shows
 * CAR_SELECT_SAME_CAR. `bank` fills PLAYER_CASH. The menu is locked after a request until the host reopens. */
void fem_open_lot(FeMenu *, const FeLotCar *cars, int n, int must_buy, long long bank);
void fem_lot_full(FeMenu *);
void fem_lot_buy_failed(FeMenu *, const char *model, int save_failed);
/* Keep the lot selection available for an explicit Back retry. */
void fem_lot_exit_failed(FeMenu *);
/* Retail sponsor popup -> choice -> saved signing reward. */
void fem_open_sponsor(FeMenu *, const CareerData *, const CareerState *);
void fem_open_signed_sponsors(FeMenu *, const CareerData *, const CareerState *);
void fem_sponsor_signed(FeMenu *, long long bank);
int fem_sponsor_page(const FeMenu *);              /* 0 popup, 1 choice, 2 reward (NULL-safe) */
/* Bound text_override of a sponsor-screen scene node by name hash; NULL off-screen/unknown. Test hook. */
const char *fem_sponsor_bound_text(const FeMenu *, uint32_t hash);

/* Career Performance Shop (fe_perf.h): category -> package -> optional single part, two-step purchase. Accept on a
 * purchase question returns FEM_REQ_PERF_BUY; Back from the categories returns FEM_REQ_CAREER_ROAM. The menu is locked
 * after a request until the host calls fem_perf_refresh (new data, kept position, `msg` caption, FepMsg). */
void fem_open_paint(FeMenu *, const FePaintShop *);
void fem_visual_context(FeMenu *,const CareerState *,const CareerData *,FegVisualBuyFn,void *);
void fem_paint_refresh(FeMenu *, const FePaintShop *, int msg);
/* Borrowed browsing colour; NULL outside the palette, so Back restores saved paint. */
const CdPaint *fem_paint_preview(const FeMenu *, int slot);
/* Accept on the paint shop's vinyl row walks into the layer screen instead of buying a
   colour; `key` is the selected paint part's group key, and the host answers with
   fem_open_vinyl (or fem_paint_refresh to unlock the menu again). */
int fem_paint_wants_vinyl(const FeMenu *);
void fem_open_perf(FeMenu *, const FePerfShop *shop);
void fem_perf_refresh(FeMenu *, const FePerfShop *shop, int msg);
/* Career graphics-shop vinyl layers (fe_vinyl.h): layer -> design -> colours, two-step
 * purchase. Accept on the invoice question returns FEM_REQ_VINYL_BUY with the design and
 * its colours in `vinyl`; Back out of the layers returns FEM_REQ_CAREER_ROAM. The menu is
 * locked after a request until the host calls fem_vinyl_refresh (new data, kept position,
 * `msg` caption, FvtMsg). The preview calls read the design the shop is holding for the
 * car (NULL = none) so it can be drawn on the car before it is actually bought. */
/* Retail leaves the category carousel where the shopper left it, so the roam host keeps the
 * chosen tab (fem_vinyl_cat) and asks for it on the way back in (fem_open_vinyl_at). */
int fem_vinyl_cat(const FeMenu *);
void fem_open_vinyl_at(FeMenu *, const FeVinylShop *shop, int cat);
void fem_open_vinyl(FeMenu *, const FeVinylShop *shop);
void fem_vinyl_refresh(FeMenu *, const FeVinylShop *shop, int msg);
const char *fem_vinyl_preview(const FeMenu *);
int fem_vinyl_preview_layer(const FeMenu *);
void fem_vinyl_preview_colours(const FeMenu *, uint32_t colour[CR_VINYL_COLORS]);
/* Career mailbox, with host-owned transactional read/save callback. */
void fem_set_sms_delete(FeMenu *, int (*remove)(void *,uint32_t));
const FeSms *fem_sms_state(const FeMenu *);
int fem_sms_delete_question(const FeMenu *);
/* Centre in 640x480 of a help-bar pill of the last draw (GV_BAR_*); 0 when it is not shown. */
int fem_bar_point(const FeMenu *,unsigned bit,float *x,float *y);
void fem_open_sms(FeMenu *, const CareerData *, const CareerState *, int (*read)(void *,uint32_t), void *);
int fem_open_sms_message(FeMenu *, const CareerData *, const CareerState *, int (*read)(void *,uint32_t), void *, uint32_t);
/* M6: the Garage hub opened from career free roam; leaving it returns FEM_REQ_CAREER_ROAM, not Main. */
void fem_open_career_garage(FeMenu *);
void fem_open_career_shop(FeMenu *,int type,uint32_t slots,
                         int (*save)(void *,const char *,const GarageRequest *),void *user);
/* Task S: copied bounded snapshot of available career races/open shops. World XY;
 * heading radians. Accept requests a destination; Back requests CAREER_ROAM. */
void fem_open_world_map(FeMenu *, const FeMapIcon *icons, int n,
                        float player_x, float player_y, float heading);
/* Host supplies whether GPS guidance is active, including an unsolved request. */
void fem_world_map_guidance(FeMenu *, int active);
/* Task AS: career Status family (UI_Status_Master/Career/Region/DVD). `cs`/`cd`/`profile_name` are
 * borrowed and must outlive the screen. Back from the master requests FEM_REQ_CAREER_ROAM. The host
 * calls this wherever retail opens it: the career pause/career-hub route documented in decision 8 of
 * TASK-AS-LOG.md. */
int fem_has_cover_viewer(const FeMenu *m, int magazines);
void fem_open_status(FeMenu *, const CareerState *cs, const CareerData *cd, const char *profile_name);
/* Task AS: career magazine cover screens (UI_MagazineSelect/View). `photo` is the library index + 1 of
 * the render texture substituted for the retail runtime cover photo (decision 4: no cover artwork
 * ships in the data). Back from select requests FEM_REQ_CAREER_ROAM. */
void fem_open_magazines(FeMenu *, const CareerState *cs, const CareerData *cd, int photo);
void fem_open_dvd_covers(FeMenu *, const CareerState *cs, const CareerData *cd);
/* Read-only current model, for inspection; NULL outside World Map. */
const FeWorldMap *fem_world_map_state(const FeMenu *);
/* Directory holding the profile folders (career saves live inside them); NULL before storage opens. */
const char *fem_profile_root(const FeMenu *);
/* Writes the current profile if it only exists in memory (a career save needs its folder). ST_OK or ST_E_*. */
int fem_persist_profile(FeMenu *);
/* Current host config is copied outside Garage; preview requests require a host acknowledgement. */
/* ST_E_NOTFOUND: use stock for this profile/car; other errors refuse launch. */
int fem_garage_saved(const FeMenu *,const char *car,GarageConfig *out);
/* The saved look for one car of a named profile, without a live menu: the same file and
 * rules as fem_garage_saved, for a host that has to decide before fem_create (the boot
 * display car). ST_E_NOTFOUND: use stock for this profile/car; other errors refuse launch. */
int fem_garage_saved_profile(const char *root,const char *profile,const char *car,GarageConfig *out);
int fem_garage_current(FeMenu *,const char *car,const GarageConfig *);
void fem_set_gauge_car(FeMenu *,float limiter,float redline,int imperial);
int fem_visual_preview(const FeMenu *,unsigned *slot,uint32_t *key);
int fem_garage_take(FeMenu *,GarageRequest *);
/* Returns true when the matching request was applied, including any Keep save. */
int fem_garage_ack(FeMenu *,uint32_t serial,int success,const char *error);
int fem_open_slot(const FeMenu *);   /* slot whose panels stand open */
int fem_panel_slot(const FeMenu *);
/* Slot whose parts or colours are open, for the part view; -1 on the category
 * pages. `vinyl` receives the design category of the vinyl pages, else -1. */
int fem_view_slot(const FeMenu *, int *vinyl);
int fem_garage_page(const FeMenu *);
/* Whether the front end owns the input this frame: the profile-delete question, or a screen request
 * fem_update has posted and the host has not answered yet. fem_event returns while this is set, so a
 * host-side key reader has to stay off the scene too - otherwise it reads a key the menu also took. */
int fem_input_locked(const FeMenu *);


enum { FEM_CAR_STOCK, FEM_CAR_CUSTOM, FEM_CAR_CAREER };
int fem_car_setup(const FeMenu *);
int fem_take_car_reload(FeMenu *);
const CareerState *fem_car_career(FeMenu *);

typedef struct FeChoice {
    const GameCatalog *cat;
    const CareerState *owned_filter;
    int kind, event_index, car_index, laps, difficulty, option;
    RrOptions rules;
    int event_indices[GC_MAX_EVENTS], nevents;
    uint8_t event_locked[GC_MAX_EVENTS];
    int remembered[7], network_event;
    const CareerData *track_career_data;
    const CareerState *track_career_state;
    int cars[64], ncars, selected;
    uint8_t custom_cars[64];
    const CareerState *filter_career;
    int car_filter, filter_ready, car_region;
    uint32_t make_logo[64];
    float preview_wait;
    char preview[32], label[96], laps_text[16], distance[32], best[64];
    const struct LapRecords_ *records;   /* the player's best per track; NULL = none */
    GvList list;
    uint32_t track_name_keys[GC_MAX_EVENTS];
    int track_map_ids[GC_MAX_EVENTS], map_textures[GC_MAX_EVENTS];
    UgBuf map_buffers[GC_MAX_EVENTS]; int nmap_buffers;
    int split;                           /* split screen: whose car is being chosen (1 or 2), 0 = one player */
    int split_session;                   /* split-screen event selection, independent of car selection */
    char split_title[96];
    int lan_create, password_on;
    uint8_t outrun_target, outrun_minutes;
    uint32_t outrun_seed;
    char outrun_points[16], outrun_time[48];
    char password[LAN_PASSWORD], confirmation[LAN_PASSWORD];
    int network;                         /* the event is for a network game */
    int customize;                       /* the page before the car shop: "Customize Car Select" (0x4b2524) */
    int resolved_kind, resolved_network, metric;           /* metric: km, else miles */
    char track_status[160],car_status[160];

} FeChoice;
int fet_open(FeChoice *, GvScreen *, UgAssets *, int options);
int fet_build_events(FeChoice *);
int fet_selected_unlocked(const FeChoice *);
void fet_free(FeChoice *);
void fet_rail(GvScreen *,int count,int current);
int fet_name_is_real(const char *);
uint32_t fet_event_name(const GameCatalog *,const UgAssets *,const GcEvent *,int *map_id /* or NULL */);   /* language key, 0 = unnamed */
int fet_map_opaque(uint8_t *,size_t pixels);
int fet_same_layout(const void *,size_t,const void *,size_t);
void fet_sync(FeChoice *, GvScreen *, float ms, int options);
void fet_move(FeChoice *, int direction, int vertical, int options);
RrOptions fet_race_options(RrOptions,int kind,int id,int downhill,int allows_reverse);
int fet_opponent_car(const GameCatalog *,const char *player,int row_region,uint32_t *seed);
int fet_row_count(const FeChoice *);
int fet_password_entry(const FeChoice *);
int fet_password_valid(const FeChoice *);
int fet_row_enabled(const FeChoice *, int row);
int fec_open(FeChoice *, GvScreen *, const UgAssets *);
void fec_sync(FeChoice *, GvScreen *, float seconds);
void fec_move(FeChoice *, int direction);
int fec_filter(FeChoice *, int filter);
#ifdef __cplusplus
}
#endif
/* Career crib "The Garage" (UI_CareerCrib.fng). Choosing an entry returns FEM_REQ_CRIB with event_id =
 * FE_CRIB_*, except Back to Main Menu, which the menu handles itself. */
void fem_open_crib(FeMenu *m);
void fem_open_crib_car(FeMenu *m, const CareerState *state);
/* Crib View Rewards submenu; Back returns to the crib. */
void fem_open_crib_rewards(FeMenu *m, unsigned available);
/* Copies records into an editing session. Save callback returns zero on success. */
void fem_open_dyno(FeMenu *m, const uint8_t records[5][41], uint32_t available, int (*save)(void *, const uint8_t *), void *user);
void fem_dyno_nos_setup(FeMenu *m, float base0, float low0, float high0,
                        float base1, float low1, float high1);
void fem_dyno_scalar_setup(FeMenu *m, int id, float base, float low, float high);
void fem_dyno_scalar_display_setup(FeMenu *m, int id, float car_low, float car_high,
                                   float display_low, float display_high, int defaults);
void fem_dyno_gear_setup(FeMenu *m, int slot, int count, float numerator, float final_drive,
                         const float base[6], const float value[6], const float low[6], const float high[6]);
void fem_dyno_graph_setup(FeMenu *m, int slot, int id, const float base[9], const float low[9],
                          const float high[9], const float value[9]);
void fem_dyno_set_curve_source(FeMenu *m, int (*source)(void *, const uint8_t *, float *));
void fem_dyno_start(FeMenu *m, const float torque[9], float min_rpm, float max_rpm);

/* Profile name-entry inspection: the modal and the shared keyboard-page text. */
int fem_create_profile_dialog(const FeMenu *);
const char *fem_profile_edit_name(const FeMenu *);
int fem_name_tap(const FeMenu *);

#endif

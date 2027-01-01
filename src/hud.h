/* Native asset-driven HUD, independently implemented from the approved
 * bounded interoperability specification. Numeric telemetry comes from the
 * host; authoring samples and unavailable telemetry are hidden.
 * Font baseline, needle direction and minimap projection remain provisional. */
#ifndef OPENUG2_HUD_H
#define OPENUG2_HUD_H

#include "render.h"
#include "hud_minimap.h"   /* HudMapIcon, HMI_* */
#include "race_notices.h"  /* RnView */

/* Everything the HUD draws, sampled by the caller once per frame. The HUD
 * never reaches into engine globals: this struct is the whole contract, which
 * is what makes the layout and transform maths testable without a GL context. */
typedef struct {
    /* Approved bounded HUD inputs; map axes are translated at this boundary. */
    int skin_index, hide_map, hide_gauge;
    int hide_position, hide_laps, hide_leaderboard, hide_score;   /* the Player options, race HUD only */
    int career_context, suppress_cash;
    int engage_icon; /* 0 none; 1..7 shop types, 8..13 race kinds */
    int map_heading_explicit;
    double map_heading_clockwise, map_window_world;
    /* --- drivetrain readouts --- */
    float speed_kmh;          /* legacy consumers */
    float speed_mps;
    unsigned char have_speed_mps;
    int imperial_units;      /* display only: 0 = KMH, nonzero = MPH */
    float rpm, rpm_redline;   /* live drivetrain RPM and redline */
    float replay_rpm, tach_debug_rpm;
    unsigned char have_replay_rpm; /* host has an eligible replay sample */
    float rpm_maximum;        /* limiter/upper bound, separate from redline;
                                0 retains the provisional redline fallback */
    int   gear;               /* <0 reverse, 0 neutral, 1..n forward */
    int   nitro_active;       /* REAL, but binary: there is no tank model */

    /* --- availability. 0 = no live system; draw the empty state. --- */
    unsigned char have_rpm;      /* provisional source present */
    unsigned char have_nos;      /* a nitrous system is FITTED to this car.
                                    0 removes the N2O arc entirely. */
    unsigned char have_turbo;    /* a turbo is FITTED. 0 removes the boost
                                    dial entirely (not a greyed-out dial). */
    unsigned char have_nitro_tank;
    unsigned char have_boost;
    unsigned char have_money;
    float nitro_tank;         /* 0..1 bottle, 1..2 with reserve; requires have_nitro_tank */
    float boost;              /* signed retail boost (about -0.5..1), meaningful only if have_boost */
    long  money;              /* meaningful only if have_money */

    /* --- world placement --- */
    float car_x, car_y;
    float car_heading;        /* radians, world +X = 0, CCW */

    /* --- mode --- */
    int   race_kind;
    int   race_event_id;      /* positive for an authored event, 0 otherwise */
    float drift_score,drift_chain,engine_heat;
    float drift_multiplier;          /* M7 P3: x1..x5 */
    int shift_ready,engine_failed;
    unsigned char drag_late_shift;    /* retail signed shift sample was negative */
    unsigned drag_shift_serial;      /* accepted forward-shift sample */
    uint32_t shift_quality_key;      /* installed language key of its grade caption, 0 = hide */
    float shift_quality_seconds;     /* remaining feedback time */
    const char *shift_quality_text;  /* M9: host-resolved retail caption for shift_quality_key, NULL = hide */
    int   racing;             /* 0 = free roam, 1 = in an event */
    uint32_t neighbourhood_key;
    const char *neighbourhood_text;
    int neighbourhood_enabled; /* retail feature-mask bit 0 */
    int   circuit;            /* race only: 1 = laps, 0 = sprint (progress) */
    int   lap, laps;          /* circuit only */
    float sprint_progress;    /* sprint only, 0..1 */
    int   position, cars;     /* 0 = unknown/no opponents */
    int race_phase;           /* HUD_RACE_*; zero withholds phase/banner */
    int show_race_outcome;    /* ordinary race result, excluding Outrun */
    int race_failure;         /* RR_FAIL_* for this player */
    unsigned char have_race_time;
    double elapsed_seconds, countdown_seconds, lap_seconds;
    int intro_scene, gauge_only;   /* race intro: no 3/2/1/GO text; before GO only the tachometer */
    /* Ordered race progress: player first, then rivals. Negative count means unavailable. */
    int leaderboard_count, leaderboard_event;
    float leaderboard_progress[6]; /* route progress used for gap sampling */
    float leaderboard_sort_value[6]; /* route progress or drift score */
    int leaderboard_place[6];
    unsigned char leaderboard_slot[6]; /* room slot plus one, or zero when unavailable */
    unsigned char leaderboard_out[6], leaderboard_drift, leaderboard_downhill;
    unsigned char leaderboard_finished[6];
    const char *leaderboard_finished_text; /* localized retail status */
    const char *leaderboard_name[6]; /* borrowed racer names */
    float drift_angle;

    /* --- minimap geometry: world-space polyline, borrowed, not owned --- */
    const float *route_xy;    /* interleaved x,y */
    int   route_n;
    const float *nav_xy;      /* free-roam road network */
    int   nav_n;
    float map_radius_m;       /* retained baseline helper radius; asset maps use map_window_world */
    const float *opponent_xy; /* interleaved live rival positions, borrowed */
    int opponent_n;
    /* M9: borrowed, opponent_n entries, same convention as car_heading
       (radians, world +X = 0, CCW). NULL = not supplied: the procedural
       markers stay (the rotated retail Car icon needs a heading). */
    const float *opponent_heading;
    /* M9: host-supplied minimap icons (hud_minimap.h), borrowed. Kinds and
       variants without a data-backed legend tint are not drawn (fail closed). */
    const HudMapIcon *map_icons;
    int map_icon_n;
    int   route_loop;         /* 1 = circuit: close the polyline */
    int   route_next;         /* index of the armed gate, -1 = none */

    /* --- navigation --- */
    int   nav_active;         /* a destination is set AND a route was solved */
    int gps_destination;      /* a free-roam destination exists */
    int gps_state;            /* 0 searching, 1 unavailable, 2 no path, 3 connected, 4 inactive */
    float nav_target_x, nav_target_y;
    float nav_bearing;        /* radians, world bearing to the next route node */
    float nav_dist_m;

    /* --- message indicator (free roam only) --- */
    int   message_waiting;    /* engine never sets this yet; see HUD_MSG_* */
    const char *notice;       /* short banner text (outrun prompt/result), NULL = none */

    /* --- M9 data-backed retail nodes. Zero = absent: nothing drawn. --- */
    int wrong_way;            /* host wrong-way predicate: icon_Wrongway */
    int have_outrun;          /* free-roam outrun live: Getaway_Distance group */
    float outrun_lead_m;      /* current lead in metres (negative = behind) */
    float outrun_goal_m;      /* escape threshold in metres */

    /* --- capture-amendment inputs (approved SPEC capture sets 1-3) ---
       Explicit "supplied" flags: an absent value hides the opt-in element
       rather than being read as zero. */
    unsigned char have_redline_rpm; /* rpm_redline is a real host value */
    unsigned char have_shift_rpm;   /* shift_rpm is a real host value */
    float shift_rpm;                /* host shift-up RPM for the indicator */
    unsigned char have_shift_window;
    float shift_window;             /* tuned retail RPM window, before the HUD cutoff */
    /* Capture set 6 (F1). Optional host input "gear change in progress",
       true for the host's own gear-change interval; zero (the default, i.e.
       absent) means not in progress. With it set, forward gears use the
       gear-colour setting; gear 1 at standstill uses it regardless.
       Capture set 5: clock_ms is the monotonic host clock (ms) shared with
       HUD style awards and the shift icon flash. */
    unsigned char gear_change_in_progress;
    unsigned char gear_clutch_locked;  /* retail gauge tint input */
    double clock_ms;
    /* Optional simulation clock for style popups and awards. Other HUD timing
       continues to use clock_ms. */
    double style_clock_ms;
    unsigned char have_style_clock;
    /* Capture set 7 (H3/H4): clock_ms also times the shift-icon flash.
       Optional transmission mode, HA_TRANSMISSION_* (0 = absent). */
    unsigned char transmission;
    /* Diagnostic route-guidance arrow (--route-arrow-diag only): an OpenUG2
       geometric marker, NOT recovered retail art. Zero = not drawn. */
    unsigned char route_diag;
    float route_diag_angle;   /* screen rotation vs the camera, CCW+, 0 = up */

    /* --- M11 2-player split screen. Every field is zero with one player, so no
       1P code path reads them. Unused by 1P by construction. --- */
    int   have_player2;       /* a second local player exists */
    float player2_x, player2_y;    /* P2 world position, for the shared Top-package
                                      PLAYERCARINDICATOR_2 (host-supplied, borrowed) */
    float player2_heading;    /* radians, world +X = 0, CCW, as car_heading */
    /* Host caption for the shared banner node (0xa7806ddb, "Race Over Message
       Goes Here"): the retail per-half end-of-race text. NULL or empty leaves the
       authored HR_BANNER logic in charge. */
    const char *race_over_text;
    /* LAN Outrun reuses the race text rows and the single-player getaway bar. */
    int network_outrun,outrun_clock;
    int outrun_lead_serial;            /* changes when the lead message is to be shown */
    const char *outrun_lead_text;
    uint32_t outrun_points;
    const char *outrun_points_label,*outrun_time_label;
    double outrun_remaining_seconds;
    float outrun_gaps[6];
    int drift_panel,drift_cancelled,drift_next,drift_next_bright;
    float drift_gain_age_ms,drift_bank_age_ms;
    float drift_best;
    uint32_t drift_comment;
    int lap_clock;            /* lap race: the running time is the current lap's */
    RnView notices;           /* split and lap notices, all zero = none */
} HudState;
static inline double hud_style_clock(const HudState *s) {
    return s->have_style_clock?s->style_clock_ms:s->clock_ms;
}

/* Named HUD settings from the capture amendments. Gear and shift colours
 * replace RGB only (authored alpha kept; the shift icon's alpha also follows
 * its flash); the highlight replaces RGBA. The inferred redline, NOS level and
 * N2O glow are opt-in and default off; the shift icon is default on (set 7,
 * H3 item 1) and still needs a host shift RPM (hud_default_settings). */
typedef struct {
    unsigned char gear_colour[3];      /* standard gear RGB while clutch is unlocked */
    unsigned char highlight_colour[4]; /* D2 right-arrow highlight RGBA: 255,190,50,255 */
    unsigned char shift_colour[3];     /* shift-up icon RGB override, white by default */
    int inferred_redline;              /* C1-5 trimmed fallback, default 0 */
    int inferred_nos_level;            /* C3-4 NOS fallback without mask, default 0 */
    int shift_indicator;               /* H3 item 1 shift-up icon, default 1 */
    int shift_flash;                   /* H3 capture-based flash, default 0 */
    int shift_icon_automatic;          /* H4 icon with an automatic transmission, default 1 (guessed) */
    double nos_a0_degrees, nos_a1_degrees; /* C3-4 dial span: 91, 239 */
    double gear_standstill_mps;        /* F1 gear-1 standstill threshold: 0.5 (guessed) */
    double glow_ms_per_unit;           /* E3 fitted time unit: 0.82 ms per unit; also the H1 shift flash unit */
    int glyph_half_texel_inset;        /* set 8 G6 item 4 compatibility setting, default 0:
                                          glyphs are sampled edge to edge (no inset) */
    int fit_policy;                    /* project widescreen policy (not original behaviour),
                                          HA_FIT_WIDE (default, 0) or HA_FIT_43; see hud_asset.h */
    /* Minimap width in world metres. Zero selects the retail TrackInfo crop.
       A positive map_window_m or a speed table overrides that default.
       The host's explicit map_window_world takes precedence. icon_ring is in
       logical 640x480 units (default 70), scaled to output pixels. */
    double map_window_m;
#define HUD_MAP_WINDOW_POINTS 8
    int map_window_points;
    double map_window_speed_mps[HUD_MAP_WINDOW_POINTS], map_window_world_m[HUD_MAP_WINDOW_POINTS];
    double icon_ring;
} HudSettings;

double hud_map_window(const HudState *state, const HudSettings *settings, double extent, double scale);

/* Opaque GL-side resources. */
typedef struct Hud Hud;

/* Load the HUD art from `dataroot`. Returns NULL only if allocation fails; a
 * missing container or texture is NOT fatal — the affected element is skipped
 * and named by hud_missing(). */
Hud *hud_init(const char *dataroot);
/* M11 2-player split screen. `hud_split_package` gives the retail 2P layout name for
 * a race kind (N2_RACE_*), an outrun flag and a slot (0 = the top half, anything
 * else = the bottom half): 2PHudTop/2PHudBot, plus _DRAG, _DRIFT and _OUTRUN. There
 * is no 2P short-track layout, so Street X names the base pair, and _OUTRUN wins
 * over the kind. A never-null pointer to static text; the `.fng` suffix is included.
 * `hud_set_split` makes the layout loader pick that pair instead of the 1P package
 * (slot 0 top, 1 bottom; any other value returns to the 1P layouts) and drops the
 * loaded layout so the change takes effect on the next frame. `hud_init_view` returns
 * a second Hud that borrows every resource the owner loaded (packs, fonts, atlases,
 * shader, pipelines, buffers, baseline) and owns only its own layout, so the two
 * halves can show 2PHudTop and 2PHudBot at once. Borrowed GL objects are shared, which
 * is only sound while draws stay sequential on the GL thread; free the view before the
 * owner, and drive map baking through the owner only. NULL on allocation failure.
 * `hud_split_report` logs the pair the host now drives ("hud split: 2PHudTop.fng ok,
 * 2PHudBot.fng ok"); call it once both halves loaded, since neither handle knows about
 * the other. It never claims a pair that did not load: a half that failed logs
 * "requested 2P HUD package unavailable" from its own loader instead. */
const char *hud_split_package(int kind, int outrun, int slot);
void hud_set_split(Hud *h, int slot);
Hud *hud_init_view(Hud *owner);
void hud_split_report(Hud *top, Hud *bot);
#ifdef HUD_TEST_HOOKS
/* Test only (compiled with -DHUD_TEST_HOOKS, see hud.h): selects the _OUTRUN pair on
 * top of hud_set_split. No host asks for a 2P Outrun event yet (the lead rule is still
 * open, design open question 4), so the game cannot reach that pair; the hook exists so
 * tools/hud_split_test.c can still prove both _OUTRUN packages load and resolve through
 * the real loader. */
void hud_set_split_outrun(Hud *h, int on);
#endif
/* Sharp minimaps. The size follows the detail setting; 0 keeps the retail
 * images. The HUD reads the world only when a map must be baked and is not in the
 * cache. Everything else runs on a worker thread, and a
 * finished map replaces the retail image on a later frame. Pointers are borrowed. */
void hud_set_map_source(Hud *h, const N2Scene *scene, const float *nav, int nnav,
                        const int *start, const int *list, int size);
/* Request the free-roam map, from the source above. */
void hud_request_city_map(Hud *h);
/* Block until a requested map is ready: for captures, which need one fixed frame. */
void hud_set_map_sync(Hud *h, int on);
/* Keep finished maps in <game>/OpenUG2Cache (default on). Off bakes every time. */
void hud_set_map_cache(Hud *h, int on);
void hud_free(Hud **h);
void hud_draw_loading(Hud *h,unsigned elapsed,int width,int height);
void hud_engage_world(Hud *h,const RProg *rp,GpuMesh *quad,RhiPipeline pipe,
                      const float vp[16],const float pos[3],const float look[3],int icon,float distance);
#ifdef HUD_TEST_HOOKS
/* Test only: a HUD with one white image node shown as the career widget backing; needs a GL context, no game data. */
Hud *hud_test_white_widget(void);
#endif

/* One frame. Restores every GL state and uniform it touches. */
void hud_draw(Hud *h, const RProg *rp, GpuMesh *quad,
              const HudState *s, int width, int height);

void hud_default_settings(HudSettings *out);
void hud_configure(Hud *h, const HudSettings *settings);

/* Queue a signed style award for the authored Gamebreaker response. */
void hud_style_award(Hud *h, int points, double now_ms);
void hud_reset_style(Hud *h);
void hud_reset_neighbourhood(Hud *h);
typedef enum { HUD_POPUP_NEAR_MISS, HUD_POPUP_POWER_SLIDE } HudPopupKind;
void hud_style_popup(Hud *h, HudPopupKind kind, double now_ms);
void hud_style_slide_score(Hud *h, int score, double now_ms);
void hud_style_slide_bank(Hud *h, int score, double now_ms);
void hud_style_slide_crash(Hud *h, double now_ms);
void hud_style_collision(Hud *h);
struct StyleConfig;
const struct StyleConfig *hud_style_config(const Hud *h);
/* Row-backed caption in the active display package; phases: show/update/bank/crash. */
enum { HUD_STYLE_SHOW=1, HUD_STYLE_UPDATE, HUD_STYLE_BANK, HUD_STYLE_CRASH };
void hud_style_row(Hud *h,int row,int score,int multiplier,int phase,double now_ms);

/* Retained preview request flag; telemetry is never fabricated by this HUD. */
void hud_set_preview(Hud *h, int on);
int  hud_preview(const Hud *h);

/* Space-separated names of art that failed to load, "" when all present. */
const char *hud_missing(const Hud *h);

/* Independent verification report contains counts and resource status only.
 * The hud2_* fields (M11) describe the layout of a split view: 0 in a 1P layout. */
typedef struct { unsigned nodes,images,texts,groups,resources,fonts,original_atlases; int gauge_targets,map_targets,track_metadata; unsigned resource_resolved,resource_drawn; int hud2_speed,hud2_gear,hud2_player1,hud2_player2,hud2_ring,hud2_getaway,hud2_map; } HudAudit;
int hud_pick(Hud *h,float ndc_x,float ndc_y,float *world_x,float *world_y);
void hud_audit(const Hud *h,HudAudit *out);
/* M9: the minimap frame of the last hud_draw (output pixels, as consumed by
 * hud_minimap_place / ha_map_pick). Returns 1 when a map was drawn, else 0
 * with *out zeroed. */
int hud_map_frame(const Hud *h,HaMapFrame *out);

/* Legacy helper API retained for engine compatibility. The standard driving
 * renderer uses the asset contracts in hud_asset.h and race roles in hud_race.h. */
float hud_angle_delta(float from,float to);
int hud_speed_value(float speed_kmh,int imperial);
float hud_tach_fraction(const HudState *s,float dial_scale);
void hud_map_project(float wx,float wy,float cx,float cy,float radius_m,float rot,float *mx,float *my);
void hud_status_text(const HudState *s,char *out,int cap);
int hud_shows_nos(const HudState *s);
int hud_shows_money(const HudState *s);
#define HUD_ART_RUN_MIN 0.50f
int hud_catalog_has(const unsigned char *data,size_t len,uint32_t key);
float hud_art_run_fraction(const unsigned char *rgb,int w,int h);
int hud_map_pick(float x,float y,int width,int height,const HudState *s,float *wx,float *wy);
void hud_place(float aspect,float anchor_x,float anchor_y,float off_x,float off_y,float *x,float *y);
#endif

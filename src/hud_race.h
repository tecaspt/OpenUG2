#ifndef OPENUG2_HUD_RACE_H
#define OPENUG2_HUD_RACE_H
#include "hud.h"
#include "hud_asset.h"
#include "ugui/ugui_fng.h"

enum { HUD_RACE_NONE, HUD_RACE_COUNTDOWN, HUD_RACE_RUNNING, HUD_RACE_FINISHED, HUD_RACE_FAILED };
enum { HR_POSITION, HR_ORDINAL, HR_CARS, HR_LAP_LABEL, HR_LAP, HR_LAPS,
       HR_TIME_LABEL, HR_TIME, HR_BANNER, HR_DRIFT_CHAIN, HR_DRIFT_TOTAL,
       HR_DRIFT_TOTAL_LABEL, HR_DRIFT_ANGLE,
       HR_SHIFT_GRADE,      /* M9: HUD_Drag "Perfect Shift!" slot, host caption while feedback runs */
       HR_DRIFT_MULTIPLIER, /* M9: HUD_Drift "X5" slot beside the chain score */
       HR_COUNT,            /* 3, 2, 1, GO! of a race without a start scene */
       HR_DRIFT_TITLE, HR_DRIFT_BEST, HR_DRIFT_BEST_LABEL, HR_DRIFT_NEXT, HR_DRIFT_GAIN, HR_DRIFT_COMMENT,
       HR_FIELD_COUNT };
#define HUD_COUNT_SECONDS 0.9   /* each of 3, 2, 1 and GO! */
typedef struct { int event, phase, active, lap; double elapsed, lap_start; } HudRaceClock;
const char *hud_race_package(int kind);
int hud_race_package_read(const unsigned char *data, size_t len,
                          const char *name, HaPackage *out);
typedef void (*HudPackageVisitor)(const unsigned char *, size_t, void *);
int hud_race_package_visit(const unsigned char *data, size_t len, const char *name,
                           HaPackage *out, HudPackageVisitor visit, void *context);
void hud_race_clock_step(HudRaceClock *clock, int event, int phase, double dt);
void hud_race_clock_lap(HudRaceClock *clock, int lap);
/* 3, 2, 1, 4 = GO!, 0 = nothing to show; phase runs 0..1 within each. */
int hud_race_count(const HudState *state, float *phase);
int hud_race_time(double seconds, char out[64]);
int hud_race_leaderboard_names(double seconds);
void hud_race_drift_gap(const HudState *s,int player,char out[64]);
void hud_race_leaderboard_order(const HudState *state, int order[6]);
uint32_t hud_race_leaderboard_script(int player);
/* Host fallback: recent course-position samples, at 10 Hz plus the live sample.
 * These are crossing times, not the retail geometry/surface timing profile. */
enum { HUD_GAP_SAMPLES = 2048 };
typedef struct { double time; float progress[6]; } HudGapSample;
typedef struct {
    HudGapSample sample[HUD_GAP_SAMPLES], live;
    int begin, count, event, cars, phase;
} HudRaceGaps;
void hud_race_gaps_step(HudRaceGaps *gaps,const HudState *state);
int hud_race_gap(const HudRaceGaps *gaps,int car,double *seconds);
int hud_race_clock_format(double seconds,char out[64]);   /* 8.15, 1:01.72, 4h:36:10 */
int hud_race_gap_format(double seconds,char out[64]);
/* Gap history for the Leader split notice, one per local player (that car
 * first). `seconds` follows the notice: T(other) - T(player). */
void hud_race_notice_gaps(HudRaceGaps gaps[RN_PLAYERS],const RnInput *in,double seconds);
int hud_race_notice_gap(void *gaps,int player,int me,int other,double *seconds);
void hud_race_leaderboard_text(const HudRaceGaps *gaps,const HudState *state,int car,char out[64]);
/* Retail track-time profile: each rate covers 1/256 of a lap. */
typedef struct { float lap_time, rate[256], elapsed[256]; } HudTrackTime;
int hud_race_track_time(const HudTrackTime *profile,double progress,double *seconds);
int hud_race_text(const HudState *state, int field, char out[64]);
uint32_t hud_race_field_key(int kind, int field);
uint32_t hud_drift_field_key(int field);

/* Project a world point into the displayed authored map (logical pixels). */
int hud_race_map_point(const HaMapFrame *frame,double x,double y,double out[2]);

/* Retail style popups (docs/parity/STYLE-POPUPS.md). Power slide: detector 0x56f4c0,
   timed update 0x56e920. Near miss: 0x56f170. Times in seconds, speeds in m/s. */
enum { HUD_PS_IDLE, HUD_PS_BUILD, HUD_PS_SHOW, HUD_PS_BANK, HUD_PS_CRASH };
enum { HUD_PS_EV_NONE, HUD_PS_EV_SHOW, HUD_PS_EV_BANK, HUD_PS_EV_CRASH };
typedef struct { int state; double last, start, score, raw, last_impact; float f; int banked; } HudPowerSlide;
/* slip: radians, 0 below 1 m/s forward. enabled: all external vetoes passed. impulse: player collision impulse. */
int hud_powerslide_step(HudPowerSlide *s, double now, float dt, int enabled, float speed3d,
                        float slip, int wheels, float impulse);
float hud_powerslide_slip(float forward, float lateral);
typedef struct { int multiplier; } HudAccidentChain;
int hud_accident_chain_award(HudAccidentChain *chain); /* returns multiplier to display, then bumps (max 5) */
void hud_accident_chain_reset(HudAccidentChain *chain);

typedef struct { int active, invalid; } HudNearMiss;
static inline void hud_style_detectors_reset(HudNearMiss *near,size_t count,
                                              HudPowerSlide *slide,double *last_contact) {
    for(size_t i=0;i<count;i++)near[i]=(HudNearMiss){0};
    *slide=(HudPowerSlide){0};
    if(last_contact)*last_contact=-1e9;
}
int hud_nearmiss_step(HudNearMiss *state, int present, float gap, float rel_speed,
                      float player_speed, double now, double last_contact, int contact);
int hud_popup_phase(double age_ms, double entrance_ms, double fade_ms, double *script_ms);
typedef struct { const UgScript *script; uint32_t delay_ms; } HudStyleScript;
typedef struct {
    struct { double posted_ms; int crash; } pending[8];
    unsigned count;
    int active; /* signed one-based script index, negative before fadeout */
    double started_ms;
} HudStyleQueue;

void hud_race_style_enqueue(HudStyleQueue *queue, int points, double now_ms);
HudStyleScript hud_race_style_next(HudStyleQueue *queue, const HudStyleScript scripts[2], int split,
                                  double now_ms, double *elapsed);
HudStyleScript hud_race_style_script(const UgFngObject *caption,const UgFngObject *label,int crash);
int hud_race_style_sample(HudStyleScript style,double elapsed,UgProps *props);
int hud_race_shift_visible(const HudState *s);
enum { HUD_DRAG_PULSE_OFF, HUD_DRAG_PULSE_BLUE, HUD_DRAG_PULSE_GREEN, HUD_DRAG_PULSE_RED };
float hud_race_drag_quality(float rpm,float optimal,float window);
int hud_race_drag_pulse(const HudState *s, const unsigned char authored[4], unsigned char tint[4]);
float hud_race_tach_rpm(const HudState *s);
uint32_t hud_race_drag_grade_key(float quality);
int hud_race_drag_blink(const HudState *s, int caption_latched);
float hud_race_drag_angle(double rpm,double maximum);

/* M9 pure decisions (GL-free, unit-tested in hud_race_test).
 * 3rdperson_BoxLaps: lap races only (racing, circuit, laps > 0, not drag). */
int hud_race_box_laps(const HudState *state);
/* Getaway_Distance group. Returns 1 with clamped magnitude/goal and whole
 * metres or feet, 0 when absent, or -1 for invalid gap or goal. */
int hud_race_outrun(const HudState *state,double *fraction,char text[64]);
double hud_race_outrun_bar(double gap_fraction,int texture_width);
/* Screen-clockwise rotation (radians) of an icon for a world heading in the
 * car_heading convention (+X = 0, CCW) on a map turned by map_heading
 * (clockwise from north, as HaMapFrame.heading). 0 = icon art points up. */
double hud_race_icon_angle(double map_heading,double world_heading);

#endif

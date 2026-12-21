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
       HR_FIELD_COUNT };
typedef struct { int event, phase, active; double elapsed; } HudRaceClock;
const char *hud_race_package(int kind);
int hud_race_package_read(const unsigned char *data, size_t len,
                          const char *name, HaPackage *out);
typedef void (*HudPackageVisitor)(const unsigned char *, size_t, void *);
int hud_race_package_visit(const unsigned char *data, size_t len, const char *name,
                           HaPackage *out, HudPackageVisitor visit, void *context);
void hud_race_clock_step(HudRaceClock *clock, int event, int phase, double dt);
int hud_race_time(double seconds, char out[64]);
int hud_race_leaderboard_names(double seconds);
uint32_t hud_race_leaderboard_script(int player);
/* Retail track-time profile: each rate covers 1/256 of a lap. */
typedef struct { float lap_time, rate[256], elapsed[256]; } HudTrackTime;
int hud_race_track_time(const HudTrackTime *profile,double progress,double *seconds);
int hud_race_text(const HudState *state, int field, char out[64]);
uint32_t hud_race_field_key(int kind, int field);

/* Project a world point into the displayed authored map (logical pixels). */
int hud_race_map_point(const HaMapFrame *frame,double x,double y,double out[2]);

/* Provisional port-side encounter thresholds; see FREEROAM-HUD.md. */
typedef struct { float seconds; int awarded; } HudPowerSlide;
int hud_powerslide_score(float seconds);
typedef struct { double last_ms; int multiplier; } HudAccidentChain;
int hud_accident_chain_event(HudAccidentChain *chain, double now_ms);
int hud_powerslide_step(HudPowerSlide *state, int enabled, float forward, float lateral, float dt);

typedef struct { float closest, previous; unsigned generation; int active, invalid, seen; } HudNearMiss;
int hud_nearmiss_step(HudNearMiss *state, int present, unsigned generation,
                      float distance, float vertical, float speed, int contact);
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

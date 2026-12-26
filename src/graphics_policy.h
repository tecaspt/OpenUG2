/* graphics_policy.h -- what the renderer draws, from the graphics settings.
 *
 * Header-only and GL-free: tools/settings_test.c drives it directly. */
#ifndef OPENUG2_GRAPHICS_POLICY_H
#define OPENUG2_GRAPHICS_POLICY_H

#include "settings.h"

typedef struct {
    int original;    /* original game's projected headlight pool; --lighting modern picks the beams */
    int headlight;   /* Car Headlight: beams or pool light the road; off leaves lit lenses */
    int glow;        /* Light Glow: lamp halos and district flares */
} LightingPolicy;

/* Every level lights the road in the original manner. Level 1's preset also turns
 * Car Headlight and Light Glow off, as the original does. A level of 0 means no
 * saved setting: every value then reads 0, so the headlights and glow are kept
 * rather than switched off for everyone who never opened the menu. */
static LightingPolicy lighting_policy(const StGraphics *g) {
    LightingPolicy p = { 1, 1, 1 };
    int level = g ? g->v[ST_GFX_PERF_LEVEL] : 0;
    if (level <= 0) return p;
    p.headlight = g->v[ST_GFX_CAR_HEADLIGHT] != 0;
    p.glow = g->v[ST_GFX_LIGHT_GLOW] != 0;
    return p;
}

/* Car Reflection, Car Shadow and Road Reflection Detail. apply is 0 when there is
 * no saved setting, so the built-in defaults stay. Reflection Update Rate 0 skips
 * the scene capture (the preset for Level Of Detail 1 and 2). 1..3 are retail's
 * face schedules (0x7feea0): one face a frame, three of six with four of them only
 * every fourth frame, or all six every frame; the built-in default is all six, as
 * retail at its highest level. Car Reflection Detail picks 64 or 128 px faces. Car Shadow 0 draws the square footprint and 1..2 the
 * textured ground shadow. Road Reflection Detail 0..1 keeps the
 * surface highlights only; 2 adds the wet-road scene reflections and 3 traces
 * them with twice the steps. */
typedef struct {
    int apply;
    int car_reflection_rate, car_reflection_detail;
    int car_shadow;
    int road_reflections, road_reflection_quality;
    int road_reflection_level;   /* retail g_RoadReflectionEnable 0..3 (0x870cd4): 1 lamps only,
                                    2 adds scenery and cars (0x5cab54), 3 the blur (0x5cac3c) */
    int room_reflections;        /* shop floors mirror the room at Road Reflection Detail 1 and up */
} DetailPolicy;

static DetailPolicy detail_policy(const StGraphics *g) {
    DetailPolicy p = { 0, 3, 0, 1, 0, 1, 3, 1 };
    int level = g ? g->v[ST_GFX_PERF_LEVEL] : 0;
    if (level <= 0) return p;
    int rate = g->v[ST_GFX_CAR_ENV_MAP], road = g->v[ST_GFX_ROAD_REFLECTION];
    p.apply = 1;
    p.car_reflection_rate = rate < 0 ? 0 : rate > 3 ? 3 : rate;
    p.car_reflection_detail = g->v[ST_GFX_CAR_ENV_MAP_UPDATE] != 0;
    p.car_shadow = g->v[ST_GFX_CAR_SHADOW] > 0;
    p.road_reflections = road >= 2;
    p.road_reflection_quality = road >= 3 ? 2 : 1;
    p.road_reflection_level = road < 0 ? 0 : road > 3 ? 3 : road;
    p.room_reflections = road >= 1;
    return p;
}

/* The world grade and glow chain and scene multisampling. Enhanced Contrast
 * (g_BleachByPassEnable) gates the grade and Over Bright the glow; with no
 * saved level both stay on. Motion Blur and Light Streaks follow their own
 * bytes and are on with no saved level; streaks also need Light Glow.
 * Anti-aliasing follows its row (1 = 4 samples, 2 = 8). With no saved level
 * iOS draws 4 samples and everything else 1. ladder_floor is the lowest
 * rung of perf_ladder.h the saved level asks for, used only where the ladder
 * is on. */
typedef struct { int grade, glow, samples, streaks, blur, ladder_floor; } PostPolicy;

static PostPolicy post_policy(const StGraphics *g, int ios) {
    PostPolicy p = { 1, 1, 1, 1, 1, 0 };
    int level = g ? g->v[ST_GFX_PERF_LEVEL] : 0;
    if (level <= 0) { p.samples = ios ? 4 : 1; return p; }
    p.samples = g->v[ST_GFX_FSAA] <= 0 ? 1 : g->v[ST_GFX_FSAA] == 1 ? 4 : 8;
    p.ladder_floor = level <= 2 ? 2 : level == 3 ? 1 : 0;
    p.grade = g->v[ST_GFX_BLEACH_BYPASS] != 0;
    p.glow = g->v[ST_GFX_OVER_BRIGHT] != 0;
    p.streaks = g->v[ST_GFX_LIGHT_STREAKS] != 0 && g->v[ST_GFX_LIGHT_GLOW] != 0;
    p.blur = g->v[ST_GFX_MOTION_BLUR] != 0;
    return p;
}

#endif

/* GL-free host-side construction of the HUD's context inputs. main.c owns the
 * live engine values; this header owns the policies that decide which spec
 * inputs are supplied (docs/cleanroom-hud/SPEC.md: "Inputs to the HUD", Cash,
 * C2-4/C3-8 admissions, C3-2, C3-4). Kept static-inline so the unit tests can
 * exercise it without linking the engine. */
#ifndef OPENUG2_HUD_HOST_H
#define OPENUG2_HUD_HOST_H

#include <math.h>
#include "hud.h"
#include "hud_asset.h"
#include "ugui/ugui_core.h"
#include <string.h>
#include "drivetrain.h"

/* Retail 0x4f7027 tests the maximum of the fitted secondary torque curve. */
static inline int hud_host_turbo_present(const DrvCar *car) {
    if (!car) return 0;
    for (int i = 0; i < DRV_TORQUE_SAMPLES; ++i)
        if (car->torque_secondary[i] > 0.0f) return 1;
    return 0;
}

/* Default forward entries of the fitted table built at 0x5ac90a. */
static inline float hud_host_drag_shift_rpm(float redline, int gear, int top) {
    return isfinite(redline) && redline > 100.0f && gear > 0 && gear < top
        ? redline - 100.0f : 0.0f;
}

/* The last fitted shift-table entry is limiter + 500 (0x5ac96b). */
static inline float hud_host_gauge_shift_rpm(float forward, float limiter, int gear, int top) {
    if (top > 0 && gear == top)
        return isfinite(limiter) && limiter > 0.0f ? limiter + 500.0f : 0.0f;
    return forward;
}

/* 0x594f00 uses retail gear indices, with first gear at index two. */
static inline float hud_host_shift_window(int performance_class, int gear, float scale) {
    static const float windows[4][8] = {
        {560, 360, 175, 160, 140, 140, 0, 0},
        {600, 400, 230, 220, 160, 160, 0, 0},
        {850, 550, 300, 250, 200, 180, 0, 0},
        {1100, 750, 400, 325, 290, 230, 0, 0},
    };
    if (performance_class < 0 || performance_class > 3 || gear < 0 || gear > 7) return 0.0f;
    float base=windows[performance_class][gear];
    float window=base*scale;
    return isfinite(window)&&window>=0.0f?window:base;
}

static inline void hud_host_tuned_shift(HudState *s, float optimal, int top,
                                        int performance_class, float scale, int drag) {
    s->have_shift_rpm = s->gear > 0 && s->gear <= top && isfinite(optimal) && optimal > 0.0f;
    s->shift_rpm = optimal;
    s->have_shift_window = 1;
    s->shift_window = hud_host_shift_window(performance_class, s->gear, scale);
    if (drag) s->transmission = HA_TRANSMISSION_MANUAL;
}

/* Countdown consumes the current serial so a stale grade cannot reappear at GO. */
static inline void hud_host_drag_caption(UgPlayer *player, UgProps *props,
                                         const HudState *s, int countdown,
                                         unsigned *seen, int *late, const char **text) {
    if (countdown || !s->drag_shift_serial) {
        player->running = 0;
        *seen = s->drag_shift_serial;
        *late = 0;
        *text = NULL;
        return;
    }
    if (s->drag_shift_serial == *seen) return;
    *seen = s->drag_shift_serial;
    if (!player->running && s->shift_quality_seconds > 0 &&
        s->shift_quality_text && ug_player_start(player, ug_hash_upper("ZoomIn"), props)) {
        *late = s->drag_late_shift;
        *text = s->shift_quality_text;
    }
}

/* The sampled pose starts at the authored node pose when no track changes it. */
static inline void hud_host_caption_pose(HaNode *node, const UgProps *props) {
    memcpy(node->position, props->w + UG_P_POS, sizeof node->position);
    memcpy(node->size, props->w + UG_P_SIZE, sizeof node->size);
}

/* 0x60177b converts the signed accepted score delta; 0x592640 applies
 * it to the two segments and rounds the stored duration to timer ticks. */
static inline float hud_host_style_nos(float remaining, float capacity, int points) {
    if (!isfinite(remaining) || !isfinite(capacity) || capacity <= 0.0f || points == 0)
        return remaining;
    const double tick_seconds = 0.00025f;
    double level = remaining / (double)capacity;
    double next = fmin(2.0, fmax(0.0, level + points * (double)0.01f / 15.0));
    if (next == level) return remaining;
    return (float)fmin(2.0 * capacity, trunc(next * capacity * 4000.0 + 0.5) * tick_seconds);
}

/* 0x56ef44–0x56ef9d checks the clean-lap latch, row 19 of chunk 0x34a07. */
static inline int hud_host_clean_lap(int *dirty, int contact, int lap_completed) {
    *dirty |= !!contact;
    if (!lap_completed) return 0;
    int points = *dirty ? 0 : 500;
    *dirty = 0;
    return points;
}

/* Context input. The engine has no career layer, so the only context it can
 * honestly state is "free roam" (not in an event). Spec: the Bank panel and
 * the top-left widget are career free-roam elements; this supplies that
 * context and nothing else. The Bank additionally needs a real balance, so it
 * stays hidden without --hud-preview. */
static inline void hud_host_context(HudState *s) {
    s->career_context = s->racing ? 0 : 1;
}

/* --hud-preview sample values. Used only for readouts with no live source;
 * a live value is never replaced. Samples are limited to free roam, where
 * the auxiliary renderer displays the preview banner. */
#define HUD_PREVIEW_MONEY 250000L
#define HUD_PREVIEW_TANK_START 0.75f
#define HUD_PREVIEW_TANK_DRAIN_PER_S 0.25f   /* about 4 s from full (E4) */
#define HUD_PREVIEW_TANK_REFILL_PER_S 0.05f  /* slow refill, 20 s empty to full */

/* The engine has no tank model, so the preview tank drains while N is held
 * and refills slowly otherwise. Bad inputs leave a clamped, finite level. */
static inline float hud_host_preview_tank_step(float level, int n_held, float dt) {
    if (!isfinite(level)) level = HUD_PREVIEW_TANK_START;
    if (!isfinite(dt) || dt < 0.0f) dt = 0.0f;
    if (dt > 0.25f) dt = 0.25f;           /* a stalled frame must not empty it */
    level += (n_held ? -HUD_PREVIEW_TANK_DRAIN_PER_S : HUD_PREVIEW_TANK_REFILL_PER_S) * dt;
    return level < 0.0f ? 0.0f : level > 1.0f ? 1.0f : level;
}

static inline void hud_host_preview_apply(HudState *s, float tank_level) {
    if (s->racing) return; /* race layouts have no sample-value banner */
    if (!s->racing) {                     /* career free-roam readouts */
        s->career_context = 1;
        if (!s->have_money) { s->have_money = 1; s->money = HUD_PREVIEW_MONEY; }
        if (!s->message_waiting) s->message_waiting = 1;
    }
    if (!s->have_nitro_tank) { s->have_nitro_tank = 1; s->nitro_tank = tank_level; }
}

#endif

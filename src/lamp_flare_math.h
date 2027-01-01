#ifndef LAMP_FLARE_MATH_H
#define LAMP_FLARE_MATH_H

/* Distance-squared fade: 0x490f61-0x490ffc, thresholds at 0x78d798. */
static inline float lamp_flare_mode0_fade(float d2) {
    if (d2 >= 40000.0f) return 0.0f;
    if (d2 <= 32000.0f) return 1.0f;
    return (40000.0f - d2) / 8000.0f;
}

/* Mode 1 is used by the environment-view district pass (0x5cadd0). */
static inline float lamp_flare_mode1_fade(float d2) {
    if (d2 >= 4000.0f) return 0.0f;
    if (d2 <= 3900.0f) return 1.0f;
    return (4000.0f - d2) / 100.0f;
}

/* Layer interpolation and depth scaling, 0x4912cc-0x49134e. */
static inline float lamp_flare_half_size(float lo, float hi, float intensity,
                                         float depth, float divisor,
                                         float depth_min, float depth_max) {
    float scale = depth < depth_min ? depth_min : depth / divisor;
    if (scale > depth_max) scale = depth_max;
    return (lo + (hi - lo) * intensity) * scale;
}

/* Layer alpha before colour packing, 0x491387-0x4913b4. */
static inline float lamp_flare_alpha(float layer_alpha, float intensity, float fade) {
    float alpha = 2.0f * layer_alpha * intensity * fade / 255.0f;
    return alpha > 1.0f ? 1.0f : alpha;
}

/* Per-car lamp gains, selector 0x615704-0x615902 (CAR-LIGHT-FLARES.md).
   type3: [[car+0x14]+4]==3 starts with front 0.  headlights: car +0x93d or
   global bit 0.  brake: car +0x944 (brake input > 0.05, 0x5f62b0).
   front_present: the front sockets are skipped while +0x93d is clear. */
typedef struct { float front, rear, centre; int front_present; } LampGains;
static inline LampGains lamp_flare_gains(int type3, int headlights, int brake) {
    LampGains g;
    g.front = type3 ? 0.0f : 1.0f;            /* 0x7a6680 */
    g.rear = 0.85f;                           /* 0x7a6684 / 0x7a6688 */
    g.centre = 0.0f;
    if (headlights) g.front += 1.0f;          /* 0x6157a3-0x6157b1 */
    if (brake) { g.rear += 16.0f; g.centre = 0.5f * g.rear; }   /* 0x7a6694 */
    g.front_present = headlights;
    return g;
}

/* Player brake lamps use the processed service brake and grid hold. */
static inline int lamp_player_braking(float service_brake, int grid_held) {
    return grid_held || service_brake > 0.05f;
}

/* Brake-lamp state from brake input, 0x5f62b0-0x5f6343: on above 0.05;
   object types 2 and 4 hold it 0.5 s after the last press. */
static inline int lamp_flare_brake_on(float brake, float now, float *last_press, int hold_type) {
    if (lamp_player_braking(brake, 0)) { *last_press = now; return 1; }
    return hold_type && *last_press >= 0.0f && now - *last_press <= 0.5f;
}
#endif

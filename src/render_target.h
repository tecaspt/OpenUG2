#ifndef RENDER_TARGET_H
#define RENDER_TARGET_H

#include "rhi.h"
#include "post_chain.h"

/* Zero-initialize. Begin once per frame before scene drawing; present before
 * full-resolution UI. Scale 1 bypasses GPU work when post is disabled; failure leaves direct rendering
 * at effective_scale 1. Destroy while the device still exists. */
typedef struct RenderTarget {
    RhiSceneTarget target;
    PostChain post;
    RhiShader shader, tint_shader;
    RhiPipeline pipeline, tint_pipeline;
    RhiBuffer vertices;
    int drawable_w, drawable_h, scene_w, scene_h, active;
    int failed_w, failed_h;
    int view_x, view_y, partial;    /* split screen: lower-left corner of the view on the drawable; partial = the rest
                                     * of the drawable belongs to other views, so it is kept and no bypass is taken */
    float effective_scale;
    int tint_enabled;
    float tint[4], gain;
    int no_grade, no_glow;          /* quality switches; zero keeps both passes on */
    int ladder;                     /* perf_ladder.h rung in force; 1 and up: cheaper glow */
    int samples, scene_samples;     /* requested / target multisampling, 0 or 1 = off */
    float overbright;               /* eased over-bright state, 0 = front-end value */
    /* Light streaks: draws the frame's flares into the current target, depth
     * tested against the scene. Set before present, which clears it. */
    void (*streaks)(void *user);
    void *streaks_user;
    float history_frames;           /* PostInputs.frames */
} RenderTarget;

int render_target_parse_scale(const char *text, float *out);
int render_target_begin(RenderTarget *, int drawable_w, int drawable_h, float scale);
/* The seven screen-tint curve values enable the post chain; NULL disables it. */
void render_target_set_tint(RenderTarget *, const float values[7]);
/* Resets the over-bright easing to its front-end value. */
void render_target_front_end(RenderTarget *);
/* Whether the frame just begun can take light streaks: the merged chain with
 * glow, below ladder rung 1. */
int render_target_streaks(const RenderTarget *);
void render_target_present(RenderTarget *);
void render_target_destroy(RenderTarget *);
#endif

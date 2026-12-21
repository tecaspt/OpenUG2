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
    float effective_scale;
    int tint_enabled;
    float tint[4], gain;
} RenderTarget;

int render_target_parse_scale(const char *text, float *out);
int render_target_begin(RenderTarget *, int drawable_w, int drawable_h, float scale);
/* A non-NULL value enables the capture-2 post constants; NULL disables it. */
void render_target_set_tint(RenderTarget *, const float values[7]);
void render_target_present(RenderTarget *);
void render_target_destroy(RenderTarget *);
#endif

#ifndef POST_CHAIN_H
#define POST_CHAIN_H

#include "rhi.h"

/* Programs of the merged chain. */
enum { POST_HALF, POST_BRIGHT, POST_HIST, POST_GRADE_GLOW, POST_PLAIN_GLOW,
       POST_GRADE, POST_COPY, POST_PROGRAMS };

/* The merged chain draws grade_half, bright_h, hist_v, grade_glow and, when the
 * drawable differs from the scene, copy. The old chain of one pass per retail
 * target stays for Vulkan and for comparison (OPENUG2_OLD_POST_CHAIN=1). */
typedef struct PostChain {
    RhiTexture full[2], half[3], history[2], gain_map, ramp, no_streaks;
    RhiShader shader;                   /* old chain */
    RhiPipeline pipeline;
    RhiShader merged_shader[POST_PROGRAMS];
    RhiPipeline merged_pipeline[POST_PROGRAMS];
    int old_chain;
    int width, height, history_valid, history_index;
    float gain_built;            /* bias the gain map was last built with */
} PostChain;

typedef struct PostInputs {
    float tint[4];
    float gain;                  /* gain-map bias */
    float bright_offset, bright_gain;   /* over-bright threshold and history gain */
    int grade, glow;
    int half_mean;               /* cheaper half pass: grade of the 2x2 mean */
    /* Light streaks (merged chain only): a scene-size layer of flares added to
     * the history after its decay. {0} = none. */
    RhiTexture streaks;
    /* 60 Hz frames this one stands for: 0 = one, negative = hold the history. */
    float frames;
    int view_x, view_y;          /* lower-left corner of the output on the main target */
} PostInputs;

int post_chain_prepare(PostChain *, int width, int height, RhiBackend);
int post_chain_draw(PostChain *, RhiTexture source, RhiBuffer vertices,
                    int drawable_w, int drawable_h, const PostInputs *);
void post_chain_destroy(PostChain *);

/* Retained resources for a depth-of-field pass over the current view. */
typedef struct DepthOfField {
    RhiTexture scene, depth, half[2];
    RhiShader shader;
    RhiPipeline pipeline;
    RhiBuffer vertices;
    int width, height, failed_width, failed_height;
} DepthOfField;

int depth_of_field_draw(DepthOfField *, int x, int y, int width, int height,
                        float center, float extent, const float projection[16]);
void depth_of_field_destroy(DepthOfField *);
#endif

#ifndef POST_CHAIN_H
#define POST_CHAIN_H

#include "rhi.h"

typedef struct PostChain {
    RhiTexture full[2], half[3], history[2], gain_map, ramp;
    RhiShader shader;
    RhiPipeline pipeline;
    int width, height, history_valid, history_index;
} PostChain;

int post_chain_prepare(PostChain *, int width, int height, RhiBackend);
int post_chain_draw(PostChain *, RhiTexture source, RhiBuffer vertices,
                    int drawable_w, int drawable_h, const float tint[4], float gain);
void post_chain_destroy(PostChain *);
#endif

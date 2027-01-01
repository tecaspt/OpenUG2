/* Stereo placement shared by wind, vehicle horns and passing traffic. */
#ifndef OPENUG2_SFX_POSITIONED_H
#define OPENUG2_SFX_POSITIONED_H
#include "sfx_play.h"
#include <math.h>
#include <stdint.h>
#include <string.h>

static inline void sfx_pan_gains(int pan,float *left,float *right) {
    /* A stereo pair folds the rear half of a 256-step turn onto the front. */
    int a=(uint16_t)pan>>8;
    if (a>=128) a-=256;
    if (a>64) a=128-a;
    else if (a< -64) a=-128-a;
    float angle=.7853981633974483f+a*(3.1415926535897932f/256.f);
    /* The original packs the second mixer plane first for stereo
     * (0x7295ed). A positive quarter turn is on the right. */
    *left=roundf(255.f*cosf(angle))/255.f;
    *right=roundf(255.f*sinf(angle))/255.f;
}

/* Mix a mono player additively. A mono device takes the average of the
 * two folded stereo gains, including the position-dependent level. */
static inline void sfx_positioned_render(SfxPlayer *player,float left,float right,
                                         float *out,int frames,int channels,float gain) {
    if (!player || !out || frames<=0 || (channels!=1 && channels!=2) || !isfinite(gain)) return;
    int16_t samples[256];
    float l=left*gain,r=right*gain;
    for (int offset=0;offset<frames;) {
        int n=frames-offset;
        if (n>256) n=256;
        memset(samples,0,(size_t)n*sizeof *samples);
        sfx_mix_s16(player,samples,n);
        for (int i=0;i<n;i++) {
            float v=samples[i];
            if (channels==2) { out[(offset+i)*2]+=v*l; out[(offset+i)*2+1]+=v*r; }
            else out[offset+i]+=v*((l+r)*.5f);
        }
        offset+=n;
    }
}
#endif

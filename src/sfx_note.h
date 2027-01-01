/* One independently positioned note. */
#ifndef OPENUG2_SFX_NOTE_H
#define OPENUG2_SFX_NOTE_H
#include "sfx_positioned.h"
#include <math.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    SfxPlayer *player;
    const SfxClip *clip;
    int handle, node;
    float level, left, right;
} SfxNote;

static inline int sfx_note_create(SfxNote *p,uint32_t rate) {
    if (!p) return 0;
    memset(p,0,sizeof *p);
    p->player=sfx_player_create(rate);
    return p->player!=NULL;
}

static inline void sfx_note_destroy(SfxNote *p) {
    if (!p) return;
    sfx_player_destroy(p->player); memset(p,0,sizeof *p);
}

static inline void sfx_note_reset(SfxNote *p) {
    if (!p) return;
    if (p->player) sfx_stop_all(p->player);
    p->clip=NULL; p->handle=p->node=0; p->level=p->left=p->right=0;
}

static inline void sfx_note_set(SfxNote *p,const SfxClip *clip,int node,
                                int pitch,int pan,float sample_gain,int loop) {
    if (!p || !p->player) return;
    if (!clip || !clip->pcm || !clip->frames || !clip->rate || node<0 ||
        !isfinite(sample_gain) || sample_gain<0) { sfx_note_reset(p); return; }
    if (node>32767) node=32767;
    sfx_pan_gains(pan,&p->left,&p->right);
    if (p->clip!=clip) { sfx_stop(p->player,p->handle); p->handle=0; p->clip=clip; }
    float rate=pitch/4096.f;
    if (!sfx_active(p->player,p->handle)) {
        if (p->handle && !loop) return; /* one-shot restart requires an explicit reset */
        /* A fresh note takes the high seven bits. The graph only writes
         * a full-resolution level on a change of that input (0x720c7c).
         * Pitch and pan can move while this initial level is held. */
        p->level=(node/256)/127.f;
        p->handle=sfx_play(p->player,clip,p->level*sample_gain,rate,loop);
    } else {
        if (p->node!=node) p->level=node/32767.f;
        sfx_set(p->player,p->handle,p->level*sample_gain,rate);
    }
    p->node=node;
}

static inline void sfx_note_render(SfxNote *p,float *out,int frames,int channels,float gain) {
    if (!p || !p->handle) return;
    sfx_positioned_render(p->player,p->left,p->right,out,frames,channels,gain);
}
#endif

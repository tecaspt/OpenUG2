/* Independent positional wind loops, mixed into an interleaved float bus. */
#ifndef OPENUG2_WIND_VOICE_H
#define OPENUG2_WIND_VOICE_H
#include "sfx_positioned.h"
#include <math.h>
#include <stdint.h>
#include <string.h>

/* Q15 gain, Q12 pitch ratio and a 16-bit turn. */
typedef struct { int gain, pitch, pan; } WindVoice;
typedef struct {
    SfxPlayer *bus[4];
    int handle[10];
    float left[4], right[4];
} WindPlayer;

static inline void wind_player_destroy(WindPlayer *p) {
    if (!p) return;
    for (int i=0;i<4;i++) sfx_player_destroy(p->bus[i]);
    memset(p,0,sizeof *p);
}
/* A shallow replay copy belongs to its source; never release it here. */
static inline int wind_player_create(WindPlayer *p,uint32_t rate) {
    if (!p) return 0;
    memset(p,0,sizeof *p);
    for (int i=0;i<4;i++) {
        p->bus[i]=sfx_player_create(rate);
        if (!p->bus[i]) { wind_player_destroy(p); return 0; }
    }
    return 1;
}

static inline void wind_player_reset(WindPlayer *p) {
    if (!p) return;
    for (int i=0;i<4;i++) if (p->bus[i]) sfx_stop_all(p->bus[i]);
    memset(p->handle,0,sizeof p->handle);
    memset(p->left,0,sizeof p->left); memset(p->right,0,sizeof p->right);
}

static inline int wind_voice_group(int i) { return i<3?0:i<6?1:(i==6 || i==9)?2:3; }

static inline void wind_player_set(WindPlayer *p,const SfxClip *const clips[10],const WindVoice voice[10]) {
    if (!p) return;
    if (!clips || !voice) { wind_player_reset(p); return; }
    /* Weather nodes 6 and 9 share one angle, 7 and 8 the other. */
    static const int leader[4]={0,3,6,7};
    for (int i=0;i<4;i++) sfx_pan_gains(voice[leader[i]].pan,&p->left[i],&p->right[i]);
    for (int i=0;i<10;i++) {
        SfxPlayer *bus=p->bus[wind_voice_group(i)];
        if (!bus) continue;
        if (voice[i].gain<=0 || !clips[i] || !clips[i]->pcm || !clips[i]->frames) {
            sfx_stop(bus,p->handle[i]); p->handle[i]=0; continue;
        }
        float level=fminf(1,voice[i].gain/32767.f), pitch=voice[i].pitch/4096.f;
        if (!sfx_active(bus,p->handle[i])) p->handle[i]=sfx_play(bus,clips[i],level,pitch,1);
        else sfx_set(bus,p->handle[i],level,pitch);
    }
}

static inline void wind_player_render(WindPlayer *p,float *out,int frames,int channels,float gain) {
    if (!p) return;
    for (int group=0;group<4;group++)
        sfx_positioned_render(p->bus[group],p->left[group],p->right[group],out,frames,channels,gain);
}
#endif

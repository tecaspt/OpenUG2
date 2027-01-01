/* Wind bank lifecycle and sample-exact 50 Hz control updates. */
#ifndef OPENUG2_WIND_AUDIO_H
#define OPENUG2_WIND_AUDIO_H
#include "wind_control.h"
#include <stdint.h>
#include <string.h>

typedef struct {
    WindBank dry;
    WindWeather wet;
    WindControl control;
    WindPlayer player;
    SfxClip clip[4];
    int sample_id[4], clip_index[10], clips_used;
    int dry_loaded, weather_loaded, replay_copy, clock_started;
    uint32_t rate;
    uint64_t phase;
} WindAudio;

static inline void wind_audio_destroy(WindAudio *a) {
    if (!a) return;
    wind_player_destroy(&a->player);
    if (!a->replay_copy) for (int i=0;i<4;i++) sfx_clip_free(&a->clip[i]);
    memset(a,0,sizeof *a);
}

static inline int wind_audio_clip(WindAudio *a,const SfxBank *bank,int sample) {
    for (int i=0;i<a->clips_used;i++) if (a->sample_id[i]==sample) return i;
    if (a->clips_used>=4) return -1;
    int i=a->clips_used;
    if (!sfx_clip_from_bank(&a->clip[i],bank,sample)) return -1;
    a->sample_id[i]=sample; a->clips_used++; return i;
}

static inline int wind_audio_create(WindAudio *a,const SfxBank *bank,uint32_t rate) {
    if (!a) return 0;
    memset(a,0,sizeof *a);
    for (int i=0;i<10;i++) a->clip_index[i]=-1;
    if (!bank || !rate) return 0;
    a->rate=rate;
    a->dry_loaded=wind_bank_parse(bank,&a->dry);
    a->weather_loaded=wind_weather_parse(bank,&a->wet);
    if (a->dry_loaded) {
        for (int i=0;i<6;i++) {
            int band=a->dry.band[i/3][i%3];
            a->clip_index[i]=wind_audio_clip(a,bank,a->dry.sample[band]);
            if (a->clip_index[i]<0) a->dry_loaded=0;
        }
    }
    if (a->weather_loaded) {
        for (int i=0;i<4;i++) {
            a->clip_index[6+i]=wind_audio_clip(a,bank,a->wet.sample[i]);
            if (a->clip_index[6+i]<0) a->weather_loaded=0;
        }
    }
    if ((!a->dry_loaded && !a->weather_loaded) || !wind_player_create(&a->player,rate)) {
        wind_audio_destroy(a); return 0;
    }
    return 1;
}

/* Called on a shallow copy. Decoded samples remain borrowed from its source. */
static inline int wind_audio_replay(WindAudio *a,uint32_t rate) {
    if (!a) return 0;
    memset(&a->player,0,sizeof a->player);
    a->replay_copy=1; a->rate=rate; a->phase=0; a->clock_started=0;
    memset(&a->control,0,sizeof a->control);
    if (!rate || (!a->dry_loaded && !a->weather_loaded)) return 0;
    return wind_player_create(&a->player,rate);
}

static inline void wind_audio_replay_end(WindAudio *a) {
    if (a && a->replay_copy) wind_player_destroy(&a->player);
}

static inline void wind_audio_reset(WindAudio *a) {
    if (!a) return;
    wind_player_reset(&a->player); memset(&a->control,0,sizeof a->control);
    a->phase=0; a->clock_started=0;
}

static inline void wind_audio_render(WindAudio *a,const WindMix *map,float speed_mps,int view,int boosted,int zone,
                                     float *out,int frames,int channels,float gain) {
    if (!a || !map || !out || frames<=0 || !a->rate || !a->player.bus[0] ||
        (channels!=1 && channels!=2) || !isfinite(gain)) return;
    const SfxClip *clips[10];
    for (int i=0;i<10;i++) {
        int index=a->clip_index[i];
        clips[i]=(index>=0 && index<a->clips_used && (i<6?a->dry_loaded:a->weather_loaded)) ? &a->clip[index] : NULL;
    }
    /* Count 50 units per sample. Carry the remainder across callbacks, even
     * for rates with a fractional number of samples in a control step. */
    if (!a->clock_started) { a->phase=a->rate; a->clock_started=1; }
    int offset=0;
    while (offset<frames) {
        while (a->phase>=a->rate) {
            WindVoice voice[10]={{0}};
            wind_tick(&a->control,a->dry_loaded?&a->dry:NULL,a->weather_loaded?&a->wet:NULL,
                      map,speed_mps,view,boosted,zone,voice);
            wind_player_set(&a->player,clips,voice);
            a->phase-=a->rate;
        }
        uint64_t remain=(a->rate-a->phase+49)/50;
        int n=frames-offset;
        if (remain<(uint64_t)n) n=(int)remain;
        wind_player_render(&a->player,out+(size_t)offset*channels,n,channels,gain);
        a->phase+=(uint64_t)n*50; offset+=n;
    }
}
#endif

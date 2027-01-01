/* One loop per authored selector. Each side owns a separate cursor. */
#ifndef OPENUG2_RAIN_AUDIO_H
#define OPENUG2_RAIN_AUDIO_H
#include "rain_graph.h"
#include "sfx_note.h"

typedef struct {
    RainVoice voice;
    RainGraph graph;
    SfxClip clip[2];
    SfxNote note[4];
    uint32_t rate;
    uint64_t phase;
    int replay_copy,running,level,mounted,stop;
} RainAudio;

static inline void rain_audio_destroy(RainAudio *a) {
    if (!a) return;
    for (int i=0;i<4;i++) sfx_note_destroy(&a->note[i]);
    if (!a->replay_copy) for (int i=0;i<2;i++) sfx_clip_free(&a->clip[i]);
    memset(a,0,sizeof *a);
}
static inline int rain_audio_create(RainAudio *a,const SfxBank *bank,uint32_t rate) {
    if (!a) return 0;
    memset(a,0,sizeof *a);
    if (!rate || !rain_voice_parse(bank,&a->voice)) return 0;
    /* A player loops the full clip and clamps pitch to [1/4, 4].
     * Reject a bank we could only reproduce by clipping its range. */
    const RainVoice *v=&a->voice;
    if (v->bank.pitch[0]<1024 || v->bank.pitch[1]<1024 ||
        v->pitch-v->width[0]<1024 || v->pitch+v->offset-v->width[1]<1024) goto fail;
    for (int i=0;i<2;i++) {
        int id=v->bank.sample[2*i];
        const SfxSample *s=&bank->samples[id];
        if (s->loop_start || s->loop_end!=s->frames-1 ||
            !sfx_clip_from_bank(&a->clip[i],bank,id)) goto fail;
    }
    for (int i=0;i<4;i++) if (!sfx_note_create(&a->note[i],rate)) goto fail;
    a->rate=rate;
    return 1;
fail:
    rain_audio_destroy(a);
    return 0;
}
static inline void rain_audio_reset(RainAudio *a) {
    if (!a) return;
    for (int i=0;i<4;i++) sfx_note_reset(&a->note[i]);
    a->graph=(RainGraph){0};
    a->phase=0;
    a->running=a->level=a->mounted=a->stop=0;
}
/* Call once on a shallow copy. Only the live instance owns the PCM. */
static inline int rain_audio_replay(RainAudio *a,uint32_t rate) {
    if (!a) return 0;
    memset(a->note,0,sizeof a->note);
    a->replay_copy=1;
    a->rate=0;
    rain_audio_reset(a);
    if (!rate || !a->clip[0].pcm || !a->clip[1].pcm) return 0;
    for (int i=0;i<4;i++) if (!sfx_note_create(&a->note[i],rate)) {
        for (int j=0;j<4;j++) sfx_note_destroy(&a->note[j]);
        return 0;
    }
    a->rate=rate;
    return 1;
}
/* Camera and level still change during the tail. They cannot start
 * a player or cancel a stop request. */
static inline void rain_audio_controls(RainAudio *a,int mounted,int level) {
    if (!a || !a->running || level<0 || level>32767) return;
    a->mounted=!!mounted;
    a->level=level;
}
static inline void rain_audio_play(RainAudio *a,int mounted,int level) {
    if (!a || !a->rate || level<0 || level>32767 || a->stop) return;
    if (!a->running) {
        a->graph=(RainGraph){0};
        a->phase=a->rate;
        a->running=1;
    }
    rain_audio_controls(a,mounted,level);
}
static inline void rain_audio_stop(RainAudio *a) {
    if (a && a->rate && a->running) a->stop=1;
}
static inline void rain_audio_render(RainAudio *a,float *out,int frames,int channels,float gain) {
    if (!a || !a->rate || !a->running || !out || frames<=0 ||
        (channels!=1 && channels!=2) || !isfinite(gain)) return;
    enum { HZ=1000/SFX_GRAPH_MS };
    int offset=0;
    while (offset<frames && a->running) {
        while (a->phase>=a->rate && a->running) {
            RainRequest request[4];
            a->phase-=a->rate;
            if (!rain_graph_tick(&a->graph,&a->voice,a->mounted,a->level,7000,a->stop,request)) {
                rain_audio_reset(a);
                break;
            }
            for (int i=0;i<4;i++) {
                if (!request[i].gate) sfx_note_reset(&a->note[i]);
                else sfx_note_set(&a->note[i],&a->clip[i/2],request[i].level,request[i].pitch,
                                  request[i].pan,a->voice.bank.sample_gain[i],1);
            }
        }
        if (!a->running) break;
        uint64_t remaining=(a->rate-a->phase+HZ-1)/HZ;
        int n=frames-offset;
        if (remaining<(uint64_t)n) n=(int)remaining;
        for (int i=0;i<4;i++) sfx_note_render(&a->note[i],out+(size_t)offset*channels,n,channels,gain);
        a->phase+=(uint64_t)n*HZ;
        offset+=n;
    }
}
#endif

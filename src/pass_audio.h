/* Delayed single-play traffic layers. The game thread publishes the
 * slots under the audio lock. The callback owns the 50 Hz bank clock. */
#ifndef OPENUG2_PASS_AUDIO_H
#define OPENUG2_PASS_AUDIO_H
#include "pass_bank.h"
#include "pass_control.h"
#include "sfx_note.h"
#include "traffic_sound.h"

enum { PASS_GRAPH_MS=20, PASS_GRAPH_HZ=1000/PASS_GRAPH_MS };

typedef struct {
    double started;
    int event,elapsed,finished;
    int gain[STITCH_PASS_LAYERS],pitch[STITCH_PASS_LAYERS];
    unsigned playing;
} PassGraph;

typedef struct {
    PassBank bank;
    const SfgEvent *events;
    SfxClip clip[PASS_SAMPLES];
    SfxNote note[TRS_VOICES][STITCH_PASS_LAYERS];
    PassGraph graph[TRS_VOICES];
    uint32_t rate,seed;
    uint64_t phase;
} PassAudio;

static inline void pass_audio_destroy(PassAudio *a) {
    if (!a) return;
    for (int i=0;i<TRS_VOICES;i++)
        for (int j=0;j<STITCH_PASS_LAYERS;j++) sfx_note_destroy(&a->note[i][j]);
    for (int i=0;i<PASS_SAMPLES;i++) sfx_clip_free(&a->clip[i]);
    memset(a,0,sizeof *a);
}

/* Retain the game's immutable definitions. Decode just the recordings
 * referenced by the eighteen passing events before playback. */
static inline int pass_audio_create(PassAudio *a,const SfxBank *bank,const SfgEvent *events,uint32_t rate) {
    if (!a) return 0;
    memset(a,0,sizeof *a);
    if (!events || !rate || !pass_bank_parse(bank,&a->bank)) return 0;
    for (int i=0;i<STITCH_PASS_COUNT;i++) {
        const SfgEvent *e=&events[i];
        if (!e->valid || !stitch_pass_ok(e)) goto fail;
        for (int j=0;j<e->count;j++) {
            int k=e->layer[j].sample;
            if (!a->clip[k].pcm && !sfx_clip_from_bank(&a->clip[k],bank,a->bank.sample[k])) goto fail;
        }
    }
    for (int i=0;i<TRS_VOICES;i++)
        for (int j=0;j<STITCH_PASS_LAYERS;j++)
            if (!sfx_note_create(&a->note[i][j],rate)) goto fail;
    a->events=events;
    a->phase=a->rate=rate;
    return 1;
fail:
    pass_audio_destroy(a);
    return 0;
}

static inline void pass_audio_clear(PassAudio *a,int i) {
    for (int j=0;j<STITCH_PASS_LAYERS;j++) sfx_note_reset(&a->note[i][j]);
    a->graph[i]=(PassGraph){0};
}

static inline void pass_audio_reset(PassAudio *a) {
    if (!a) return;
    for (int i=0;i<TRS_VOICES;i++) pass_audio_clear(a,i);
    a->phase=a->rate;
}

/* Cancel active and pending layers together on detach. Randomization is
 * once per start, on a private stream, in layer order. Completion is
 * acknowledged only for the start the callback actually finished. */
static inline void pass_audio_update(PassAudio *a,PassSlot *slots) {
    if (!a || !a->rate || !slots) return;
    for (int i=0;i<TRS_VOICES;i++) {
        PassGraph *g=&a->graph[i];
        PassSlot *v=&slots[i];
        if (v->event==g->event && v->started==g->started) {
            if (g->finished) { pass_detach(v); pass_audio_clear(a,i); }
            continue;
        }
        if (g->event) pass_audio_clear(a,i);
        if (v->event<STITCH_PASS_FIRST || v->event>=STITCH_PASS_FIRST+STITCH_PASS_COUNT) continue;
        g->started=v->started;
        g->event=v->event;
        const SfgEvent *e=&a->events[g->event-STITCH_PASS_FIRST];
        for (int j=0;j<e->count;j++)
            stitch_variation(&a->seed,&e->layer[j],&g->gain[j],&g->pitch[j]);
    }
}

/* The delay timer compares before advancing. Zero opens on the first
 * bank update. Even a silent voice consumes its recording once. */
static inline void pass_audio_tick(PassAudio *a,const PassSlot *slots) {
    for (int i=0;i<TRS_VOICES;i++) {
        PassGraph *g=&a->graph[i];
        if (!g->event || g->finished) continue;
        const SfgEvent *e=&a->events[g->event-STITCH_PASS_FIRST];
        const PassSlot *v=&slots[i];
        int waiting=0;
        g->playing=0;
        for (int j=0;j<e->count;j++) {
            const SfgLayer *l=&e->layer[j];
            if (g->elapsed<l->delay) { waiting=1; continue; }
            int k=l->sample;
            SfxNote *note=&a->note[i][j];
            int node=(v->level*g->gain[j])>>15;
            sfx_note_set(note,&a->clip[k],node,g->pitch[j],(uint16_t)(v->pan+l->angle),
                         a->bank.sample_gain[k],0);
            if (sfx_active(note->player,note->handle)) g->playing|=1u<<j;
        }
        if (waiting) g->elapsed+=PASS_GRAPH_MS;
        if (!waiting && !g->playing) g->finished=1;
    }
}

static inline void pass_audio_render(PassAudio *a,const PassSlot *slots,float *out,
                                      int frames,int channels,float gain) {
    if (!a || !a->rate || !slots || !out || frames<=0 ||
        (channels!=1 && channels!=2) || !isfinite(gain)) return;
    int offset=0;
    while (offset<frames) {
        while (a->phase>=a->rate) {
            pass_audio_tick(a,slots);
            a->phase-=a->rate;
        }
        uint64_t remain=(a->rate-a->phase+PASS_GRAPH_HZ-1)/PASS_GRAPH_HZ;
        int n=frames-offset;
        if (remain<(uint64_t)n) n=(int)remain;
        for (int i=0;i<TRS_VOICES;i++) {
            unsigned mask=a->graph[i].playing;
            for (int j=0;mask;j++,mask>>=1)
                if (mask&1) sfx_note_render(&a->note[i][j],out+(size_t)offset*channels,n,channels,gain);
        }
        a->phase+=(uint64_t)n*PASS_GRAPH_HZ;
        offset+=n;
    }
}
#endif

/* Installed traffic horn loops and their independent gain controls. */
#ifndef OPENUG2_HORN_AUDIO_H
#define OPENUG2_HORN_AUDIO_H
#include "horn_bank.h"
#include "horn_control.h"
#include "horn_envelope.h"
#include "horn_voice.h"

typedef struct {
    double started;
    int patch,pick,curve,node;
    HornEnvelopeState envelope;
} HornGraph;

typedef struct {
    HornBank bank;
    HornEnvelopes envelopes;
    SfxClip clip[3];
    SfxNote player[TRS_VOICES];
    HornGraph graph[TRS_VOICES];
    HornSequence chooser;
    uint32_t rate;
    uint64_t phase;
} HornAudio;

static inline void horn_audio_destroy(HornAudio *a) {
    if (!a) return;
    for (int i=0;i<TRS_VOICES;i++) sfx_note_destroy(&a->player[i]);
    for (int i=0;i<3;i++) sfx_clip_free(&a->clip[i]);
    memset(a,0,sizeof *a);
}

static inline int horn_audio_create(HornAudio *a,const SfxBank *bank,uint32_t rate) {
    if (!a) return 0;
    memset(a,0,sizeof *a);
    if (!rate || !horn_bank_parse(bank,&a->bank) || !horn_envelopes_parse(bank,&a->envelopes)) return 0;
    for (int i=0;i<3;i++)
        if (!sfx_clip_from_bank(&a->clip[i],bank,a->bank.sample[i])) goto fail;
    for (int i=0;i<TRS_VOICES;i++)
        if (!sfx_note_create(&a->player[i],rate)) goto fail;
    a->phase=a->rate=rate;
    return 1;
fail:
    horn_audio_destroy(a);
    return 0;
}

static inline void horn_audio_reset(HornAudio *a) {
    if (!a) return;
    for (int i=0;i<TRS_VOICES;i++) sfx_note_reset(&a->player[i]);
    memset(a->graph,0,sizeof a->graph);
    a->phase=a->rate;
}

/* Gate changes restart only the recording. A new host event starts a new
 * envelope and makes both selections, even if the patch is unchanged. */
static inline void horn_audio_tick(HornAudio *a,const HornRequest *request) {
    for (int i=0;i<TRS_VOICES;i++) {
        const HornRequest *r=&request[i];
        HornGraph *g=&a->graph[i];
        SfxNote *p=&a->player[i];
        if (r->patch<5 || r->patch>7) {
            if (g->patch) { sfx_note_reset(p); *g=(HornGraph){0}; }
            continue;
        }
        if (r->patch!=g->patch || r->started!=g->started) {
            sfx_note_reset(p);
            *g=(HornGraph){.patch=r->patch,.started=r->started};
            g->pick=1+(int)(((uint64_t)horn_draw(&a->chooser)*3)>>32);
            g->curve=(int)(horn_draw(&a->chooser)>>30);
        }
        int value=horn_curve_tick(&g->envelope,&a->envelopes.curve[g->curve]);
        g->node=horn_node_gain(r->level,g->pick,value);
        int k=g->patch-5;
        horn_player_set(p,&a->clip[k],g->node,a->envelopes.gate,r->pitch,r->pan,a->bank.sample_gain[k]);
    }
}

/* The bank runs at 50 Hz. Carry fractional sample intervals across
 * callbacks so all six slots see the same update boundary. */
static inline void horn_audio_render(HornAudio *a,const HornRequest *request,float *out,
                                      int frames,int channels,float gain) {
    if (!a || !a->rate || !request || !out || frames<=0 ||
        (channels!=1 && channels!=2) || !isfinite(gain)) return;
    enum { hz=1000/HORN_GRAPH_MS };
    int offset=0;
    while (offset<frames) {
        while (a->phase>=a->rate) {
            horn_audio_tick(a,request);
            a->phase-=a->rate;
        }
        uint64_t remain=(a->rate-a->phase+hz-1)/hz;
        int n=frames-offset;
        if (remain<(uint64_t)n) n=(int)remain;
        for (int i=0;i<TRS_VOICES;i++)
            sfx_note_render(&a->player[i],out+(size_t)offset*channels,n,channels,gain);
        a->phase+=(uint64_t)n*hz;
        offset+=n;
    }
}
#endif

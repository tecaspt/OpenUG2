/* Installed hydraulic recordings. Playback belongs to the audio callback.
 * The game publishes wheel transitions under the same device lock. */
#ifndef OPENUG2_HYDRAULIC_AUDIO_H
#define OPENUG2_HYDRAULIC_AUDIO_H
#include "hydraulic_graph.h"
#include "hydraulic_triggers.h"
#include "sfx_note.h"

/* One transition per simulation tick. Leave room for a second of
 * overlapping release tails as well as four held corners. */
enum { HYD_INSTANCES=64, HYD_HZ=1000/SFX_GRAPH_MS };
typedef struct {
    HydraulicGraph graph;
    int corner,level;
    SfxNote note[HYD_PLAYERS];
} HydMovement;
typedef struct {
    HydraulicBank bank;
    HydraulicVoice voice;
    HydTriggers triggers;
    SfxClip clip[7];
    HydMovement motion[HYD_INSTANCES];
    SfxNote bounce;
    int bounce_draw,bouncing,level;
    uint32_t rate,seed;
    uint64_t phase;
} HydraulicAudio;

static inline void hydraulic_audio_destroy(HydraulicAudio *a) {
    if (!a) return;
    /* All three notes of a movement share its centred mono player. */
    for (int i=0;i<HYD_INSTANCES;i++) sfx_note_destroy(&a->motion[i].note[0]);
    sfx_note_destroy(&a->bounce);
    for (int i=0;i<7;i++) sfx_clip_free(&a->clip[i]);
    memset(a,0,sizeof *a);
}

static inline int hydraulic_audio_create(HydraulicAudio *a,const SfxBank *bank,uint32_t rate) {
    if (!a) return 0;
    memset(a,0,sizeof *a);
    if (!rate || !hydraulic_bank_parse(bank,&a->bank) || !hydraulic_voice_parse(bank,&a->voice)) return 0;
    for (int i=0;i<7;i++) {
        if (i==4 || i==5) continue;
        if (!sfx_clip_from_bank(&a->clip[i],bank,a->bank.sample[i])) goto fail;
    }
    if (!sfx_note_create(&a->bounce,rate)) goto fail;
    for (int i=0;i<HYD_INSTANCES;i++) {
        SfxNote *notes=a->motion[i].note;
        if (!sfx_note_create(&notes[0],rate)) goto fail;
        for (int j=1;j<HYD_PLAYERS;j++) notes[j].player=notes[0].player;
    }
    a->phase=a->rate=rate;
    return 1;
fail:
    hydraulic_audio_destroy(a);
    return 0;
}

static inline void hyd_movement_clear(HydMovement *m) {
    SfxPlayer *player=m->note[0].player;
    sfx_stop_all(player);
    *m=(HydMovement){0};
    for (int j=0;j<HYD_PLAYERS;j++) m->note[j].player=player;
}

static inline void hydraulic_audio_reset(HydraulicAudio *a) {
    if (!a || !a->rate) return;
    for (int i=0;i<HYD_INSTANCES;i++)
        if (a->motion[i].graph.direction) hyd_movement_clear(&a->motion[i]);
    sfx_note_reset(&a->bounce);
    a->triggers=(HydTriggers){0};
    a->bouncing=a->level=0;
    a->phase=a->rate;
}

/* A bank-local stream keeps new pitch draws independent of traffic. */
static inline int hyd_draw(HydraulicAudio *a,unsigned span) {
    a->seed=a->seed*1664525u+1013904223u;
    return (int)(((uint64_t)a->seed*span)>>32);
}

static inline void hydraulic_audio_update(HydraulicAudio *a,const int status[4],unsigned force,int level) {
    if (!a || !a->rate || !status || level<0 || level>32767 || (force & ~15u)) return;
    for (int i=0;i<4;i++) if (status[i]<0 || status[i]>3) return;
    unsigned finished=a->triggers.attached;
    HydMovement *available=NULL;
    for (int i=0;i<HYD_INSTANCES;i++) {
        HydMovement *m=&a->motion[i];
        if (!m->graph.direction) { if (!available) available=m; }
        else if (!m->graph.released) finished&=~(1u<<m->corner);
    }
    HydEvents ev=hydraulic_triggers_tick(&a->triggers,status,force,finished,a->bouncing);
    a->level=level;
    if (ev.bounce) {
        a->bounce_draw=hyd_draw(a,31);
        a->bouncing=1;
    }
    for (int i=0;i<HYD_INSTANCES;i++) {
        HydMovement *m=&a->motion[i];
        if (!m->graph.direction || m->graph.released) continue;
        /* Detachment freezes the last gain on the outgoing instance. */
        if (m->corner==ev.corner) m->graph.released=1;
        else m->level=level;
    }
    if (!ev.direction || !available) return;
    int draw=hyd_draw(a,31);
    (void)hyd_draw(a,1); /* unused pitch input advances the random stream */
    if (hydraulic_graph_begin(&available->graph,&a->bank,ev.direction,draw,1+hyd_draw(a,2))) {
        available->corner=ev.corner;
        available->level=level;
    }
}

static inline int hyd_note_tick(HydraulicAudio *a,SfxNote *note,HydRequest r,int loop) {
    if (!r.gate) {
        /* Only the selected note stops, its neighbours can still play. */
        if (note->handle) {
            sfx_stop(note->player,note->handle);
            *note=(SfxNote){.player=note->player};
        }
        return 0;
    }
    sfx_note_set(note,&a->clip[r.row],r.level,r.pitch,0,a->bank.sample_gain[r.row],loop);
    return sfx_active(note->player,note->handle);
}

static inline void hydraulic_audio_tick(HydraulicAudio *a) {
    if (a->bouncing) {
        HydRequest q=hydraulic_bounce_note(&a->bank,&a->voice,a->level,a->bounce_draw);
        if (!hyd_note_tick(a,&a->bounce,q,0)) {
            a->bouncing=0;
            sfx_note_reset(&a->bounce);
        }
    }
    for (int i=0;i<HYD_INSTANCES;i++) {
        HydMovement *m=&a->motion[i];
        if (!m->graph.direction) continue;
        HydRequest r[HYD_PLAYERS];
        hydraulic_graph_tick(&m->graph,&a->bank,&a->voice,m->level,0,r);
        int playing=0;
        for (int j=0;j<HYD_PLAYERS;j++)
            playing|=hyd_note_tick(a,&m->note[j],r[j],j==HYD_TRAVEL);
        if (!playing) hyd_movement_clear(m);
    }
}

static inline void hydraulic_audio_render(HydraulicAudio *a,float *out,int frames,int channels,float gain) {
    if (!a || !a->rate || !out || frames<=0 || (channels!=1 && channels!=2) || !isfinite(gain)) return;
    int offset=0;
    while (offset<frames) {
        while (a->phase>=a->rate) {
            hydraulic_audio_tick(a);
            a->phase-=a->rate;
        }
        uint64_t remain=(a->rate-a->phase+HYD_HZ-1)/HYD_HZ;
        int n=frames-offset;
        if (remain<(uint64_t)n) n=(int)remain;
        float *dest=out+(size_t)offset*channels;
        if (a->bouncing) sfx_note_render(&a->bounce,dest,n,channels,gain);
        for (int i=0;i<HYD_INSTANCES;i++) {
            HydMovement *m=&a->motion[i];
            if (!m->graph.direction) continue;
            const SfxNote *first=&m->note[0];
            sfx_positioned_render(first->player,first->left,first->right,dest,n,channels,gain);
        }
        a->phase+=(uint64_t)n*HYD_HZ;
        offset+=n;
    }
}
#endif

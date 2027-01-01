#ifndef OPENUG2_SCENE_DRAW_H
#define OPENUG2_SCENE_DRAW_H
#include <stdint.h>
#include <limits.h>

/* One game-thread sequence for the scene event. Index zero is the
 * newest one-based ordinal. Zero marks an unused entry. */
typedef struct { uint32_t rng; unsigned recent[4]; } SceneDraw;
static inline void scene_draw_record(SceneDraw *draw,unsigned ordinal) {
    for (int i=3;i>0;i--) draw->recent[i]=draw->recent[i-1];
    draw->recent[0]=ordinal;
}
/* A draw skips the newest half of this selector's count. The match
 * list can change between calls, but the history belongs to the event.
 * Return the zero-based take. Keep the existing host random sequence. */
static inline unsigned scene_draw(SceneDraw *draw,unsigned count) {
    if (!draw || count<2 || count>9) return UINT_MAX;
    unsigned take=0,oldest=0,oldest_rank=0;
    for (unsigned attempt=0;attempt<32;attempt++) {
        draw->rng=draw->rng*1664525u+1013904223u;
        take=((draw->rng>>16)*count)>>16;
        unsigned ordinal=take+1,rank=0;
        while (rank<count/2 && draw->recent[rank]!=ordinal) rank++;
        if (rank==count/2) {
            scene_draw_record(draw,ordinal);
            return take;
        }
        if (!attempt || rank>oldest_rank) { oldest=ordinal; oldest_rank=rank; }
    }
    /* At the retry limit playback and the history update can differ. */
    scene_draw_record(draw,oldest);
    return take;
}
#endif

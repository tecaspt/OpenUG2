/* Horn threshold gate for an independently positioned loop. */
#ifndef OPENUG2_HORN_VOICE_H
#define OPENUG2_HORN_VOICE_H
#include "sfx_note.h"
static inline void horn_player_set(SfxNote *p,const SfxClip *clip,int node,int threshold,
                                   int pitch,int pan,float sample_gain) {
    if (node<threshold) { sfx_note_reset(p); return; }
    sfx_note_set(p,clip,node,pitch,pan,sample_gain,1);
}
#endif

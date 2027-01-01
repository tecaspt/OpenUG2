#ifndef OPENUG2_LAN_PROGRESS_H
#define OPENUG2_LAN_PROGRESS_H
#include "lan_crossing.h"
#include <stddef.h>

/* Keep the adjacent positions until the host confirms that crossing.
 * Later gates can be recorded while an earlier report is in flight. */
typedef struct {
    uint32_t count, ack;
    LanCrossing history[LAN_CROSSING_LIMIT];
} LanProgress;

static inline int lan_progress_record(LanProgress *q,uint32_t tick,
                                      float x0,float y0,float x1,float y1) {
    if(!q || q->count>=LAN_CROSSING_LIMIT || q->ack>q->count || !tick ||
       (q->count && tick<=q->history[q->count-1].tick) ||
       !lan_crossing_position(x0,y0) || !lan_crossing_position(x1,y1))return 0;
    q->history[q->count]=(LanCrossing){.number=q->count+1,.tick=tick,.from={x0,y0},.to={x1,y1}};
    q->count++;return 1;
}
static inline const LanCrossing *lan_progress_next(const LanProgress *q) {
    if(!q || q->count>LAN_CROSSING_LIMIT || q->ack>=q->count)return NULL;
    return &q->history[q->ack];
}
static inline int lan_progress_ack(LanProgress *q,uint32_t number) {
    const LanCrossing *pending=lan_progress_next(q);
    if(!pending || pending->number!=number)return 0;
    q->ack++;return 1;
}
#endif

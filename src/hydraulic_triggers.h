/* Wheel status transitions for hydraulic sound requests. */
#ifndef OPENUG2_HYDRAULIC_TRIGGERS_H
#define OPENUG2_HYDRAULIC_TRIGGERS_H

typedef struct {
    unsigned char state[4], history[4];
    unsigned attached;
} HydTriggers;
typedef struct { int corner, direction, bounce; } HydEvents;

static inline HydEvents hydraulic_triggers_tick(HydTriggers *t, const int state[4],
                                                 unsigned force, unsigned finished,
                                                 int bounce_busy) {
    HydEvents event={-1,0,0};
    if (!t || !state || (force & ~15u) || (finished & ~15u) ||
        (t->attached & ~15u) || (bounce_busy!=0 && bounce_busy!=1)) return event;
    for (int i=0;i<4;i++)
        if (state[i]<0 || state[i]>3 || t->state[i]>3 || t->history[i]>3) return event;
    /* Release ends that completed since the last motion update. */
    for (int i=0;i<4;i++) {
        unsigned bit=1u<<i;
        if ((t->attached & bit) && t->state[i]<2 && (finished & bit)) {
            t->attached &= ~bit;
            t->history[i]=t->state[i];
        }
    }
    for (int i=0;i<4;i++) t->state[i]=(unsigned char)state[i];
    event.bounce=force && !bounce_busy;
    /* Dispatch the first changed corner only. An extension synchronizes
     * even a held wheel. Retraction leaves other attached wheels pending. */
    for (int i=0;i<4;i++) {
        if (t->state[i]==t->history[i]) continue;
        event.corner=i;
        event.direction=t->state[i]<2 ? 0 : t->state[i]-1;
        t->history[i]=t->state[i];
        if (t->state[i]<2) {
            t->attached &= ~(1u<<i);
        } else {
            t->attached |= 1u<<i;
            for (int j=0;j<4;j++)
                if (t->state[j]==2 || (t->state[j]==3 && !(t->attached & (1u<<j))))
                    t->history[j]=t->state[j];
        }
        break;
    }
    return event;
}
#endif

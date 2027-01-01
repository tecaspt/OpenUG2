#ifndef OPENUG2_LAN_LAYOUT_H
#define OPENUG2_LAN_LAYOUT_H

#include "lan_crossing.h"
#include "race.h"
#include <float.h>
#include <math.h>

/* Drift ranks banked points. Outrun has its own round state. */
static inline int lan_timed_mode(int kind) {
    return race_ranks_by_time(kind);
}

/* Drift shares the course and gate order with timed races. Its result
 * depends on banked points, so time ranking stays a separate predicate. */
static inline int lan_replay_mode(int kind) {
    return race_uses_shared_course(kind);
}

enum { LAN_LAYOUT_GATES = 40 };

typedef struct { float x,y,dx,dy,half; } LanGate;
typedef struct { int count,circuit; LanGate gate[LAN_LAYOUT_GATES]; } LanLayout;

/* Course binding divides the tangent by its length. Allow roundoff from
 * the float sum of squares, square root and division. A scaled direction
 * would change the physical width of the gate in race_progress_update. */
static inline int lan_gate_valid(LanGate gate) {
    if(!lan_crossing_position(gate.x,gate.y) || !isfinite(gate.dx) || !isfinite(gate.dy) ||
       !isfinite(gate.half) || gate.half<=0 || gate.half>1e5f)return 0;
    return fabs(hypot((double)gate.dx,(double)gate.dy)-1.0)<=2.0*FLT_EPSILON;
}

static inline int lan_layout_valid(const LanLayout *layout) {
    if(!layout || layout->count<1 || layout->count>LAN_LAYOUT_GATES ||
       (layout->circuit!=0 && layout->circuit!=1))return 0;
    for(int i=0;i<layout->count;i++)if(!lan_gate_valid(layout->gate[i]))return 0;
    return 1;
}

/* Compare published planes only. Unused capacity and structure padding
 * are local implementation details. */
static inline int lan_layout_matches(const LanLayout *a,const LanLayout *b) {
    if(!a || !b || a->count<1 || a->count>LAN_LAYOUT_GATES ||
       a->count!=b->count || a->circuit!=b->circuit)return 0;
    for(int k=0;k<a->count;k++) {
        const LanGate *x=&a->gate[k],*y=&b->gate[k];
        if(x->x!=y->x || x->y!=y->y || x->dx!=y->dx ||
           x->dy!=y->dy || x->half!=y->half)return 0;
    }
    return 1;
}
#endif

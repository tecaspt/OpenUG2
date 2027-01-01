/* Player Drag line on the prepared road. Slots 2..5 increase to the right.
 * The road owns its samples. The input network may be freed after preparation. */
#ifndef OPENUG2_DRAG_LANES_H
#define OPENUG2_DRAG_LANES_H

#include "ai.h"
#include "drag_lane_limits.h"

typedef struct DragLanes DragLanes;
typedef struct {
    int node, validation_node, target_node; /* source node indices */
    PhysDragLane lane;
    int closest, selected; /* normalized slot, or -1 for no usable centre */
    float position, side, offset, target[2]; /* station, actual / requested right offsets, world XY */
} DragLaneAim;

DragLanes *drag_lanes_prepare(const AiRoadNet *net,int reverse,const DragLaneLimits *limits);
DragLanes *drag_lanes_load(const char *root,const char *tracks,int event,int reverse);
void drag_lanes_free(DragLanes *road);
/* On relocation, discard the previous arm, prepared window and input latch. */
void drag_lanes_reset(DragLanes *road);
float drag_lanes_lookahead(const DragLanes *road,int performance,float speed,float prior);

/* Course station comes from the event spline and is independent of the
 * prepared road's local station. Positive direction means right. */
int drag_lanes_aim(DragLanes *road,const float pos[3],const float vel[2],float half_width,
                   float speed_mps,float look_m,float station,float seconds,int direction,DragLaneAim *aim);

#endif

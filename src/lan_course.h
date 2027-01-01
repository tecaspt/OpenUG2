#ifndef OPENUG2_LAN_COURSE_H
#define OPENUG2_LAN_COURSE_H
#include "lan_crossing.h"
#include "lan_layout.h"
#include "world.h"
#include <math.h>
#include <stdint.h>

_Static_assert(LAN_LAYOUT_GATES == WORLD_MAXGATE, "network layout must hold each race gate");
_Static_assert(LAN_CROSSING_LIMIT >= WORLD_MAXGATE * LAN_COURSE_LAPS,
               "crossing history must hold a full network race");

/* A layout carries only the host's gate planes. Grid positions, path segment
 * indices, race progress and other locally prepared fields remain local. */
static inline int lan_course_layout_race_valid(const WRace *race,int circuit) {
    if(!race || !race->active || race->ngate<1 || race->ngate>WORLD_MAXGATE ||
       race->maxlaps<1 || race->maxlaps>LAN_COURSE_LAPS || (circuit!=0 && circuit!=1) ||
       (!circuit && race->maxlaps!=1))return 0;
    return lan_replay_mode(race->kind);
}

static inline int lan_course_export(LanLayout *out,const WRace *race,int circuit) {
    if(!out || !lan_course_layout_race_valid(race,circuit))return 0;
    LanLayout layout={0};layout.count=race->ngate;layout.circuit=circuit;
    for(int i=0;i<layout.count;i++) {
        const WGate *g=&race->gate[i];
        layout.gate[i]=(LanGate){g->x,g->y,g->dx,g->dy,g->half};
    }
    if(!lan_layout_valid(&layout))return 0;
    *out=layout;return 1;
}

static inline int lan_course_apply(WRace *race,int circuit,const LanLayout *layout) {
    if(!lan_course_layout_race_valid(race,circuit) || !lan_layout_valid(layout) ||
       layout->count!=race->ngate || layout->circuit!=circuit)return 0;
    for(int i=0;i<layout->count;i++) {
        WGate *g=&race->gate[i];const LanGate *v=&layout->gate[i];
        g->x=v->x;g->y=v->y;g->dx=v->dx;g->dy=v->dy;g->half=v->half;
    }
    return 1;
}

typedef struct { WRace race; uint32_t number,tick; int circuit; } LanCourse;
static inline int lan_course_begin(LanCourse *out,const WRace *race,int circuit,float x,float y) {
    if(!out || !lan_course_layout_race_valid(race,circuit) || !lan_crossing_position(x,y))return 0;
    for(int i=0;i<race->ngate;i++) {
        const WGate *g=&race->gate[i];
        if(!lan_gate_valid((LanGate){g->x,g->y,g->dx,g->dy,g->half}))return 0;
    }
    LanCourse c={0}; c.race=*race;c.circuit=circuit;
    world_race_begin(&c.race,x,y);*out=c;return 1;
}
/* 1 accepts a crossing, 2 finishes, 0 defers ordering or time, -1 rejects. */
static inline int lan_course_cross(LanCourse *course,const LanCrossing *event,uint32_t host_tick) {
    if(!course || !event || !course->race.active || !event->number ||
       event->number>LAN_CROSSING_LIMIT || !event->tick ||
       !lan_crossing_position(event->from[0],event->from[1]) ||
       !lan_crossing_position(event->to[0],event->to[1]))return -1;
    if(event->number<=course->number)return 0;
    if(course->race.finished || event->tick<=course->tick)return -1;
    if(event->number!=course->number+1 || event->tick>host_tick)return 0;
    LanCourse next=*course;
    world_race_rebase(&next.race,event->from[0],event->from[1]);
    if(!world_race_progress_update(&next.race,next.circuit,event->to[0],event->to[1]))return -1;
    next.number=event->number;next.tick=event->tick;*course=next;
    return next.race.finished?2:1;
}
#endif

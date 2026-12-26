#ifndef OPENUG2_LAN_OUTRUN_GAME_H
#define OPENUG2_LAN_OUTRUN_GAME_H
/* Game-facing, allocation-free Outrun decisions. Rules remain in lan_outrun.h.
 * Explicit slot maps make sparse rooms and departed participants stable. */
#include "lan.h"

static inline int log_participant(const lan_outrun *s,const int slots[4],int slot) {
    for(unsigned i=0;s && i<s->count;i++)if(slots[i]==slot)return (int)i;
    return -1;
}
/* Results put leavers last, then total points; tied totals use final round place, then stable ID.
 * This presentation tie break does not decide the match (0x5027C0-0x502838). */
static inline int log_place(const lan_outrun *s,unsigned id) {
    int place=1;
    for(unsigned i=0;i<s->count;i++)if(i!=id &&
        ((!s->left[i] && s->left[id]) || (s->left[i]==s->left[id] &&
        (s->points[i]>s->points[id] || (s->points[i]==s->points[id] &&
        (s->place[i]<s->place[id] || (s->place[i]==s->place[id] && i<id)))))))place++;
    return place;
}
/* 0x5DD360/0x401B20 supply retail's reference/tangent. Port approximation:
 * nearest authored free-roam segment within 30 m, at the car's height because
 * AiRoadNet has no heights. No road means no pass, never no escape. */
static inline lan_outrun_sample log_sample(const LanPose *p,const float *xy,
                                          const int *next,int n) {
    lan_outrun_sample s={0};double best=900.0;
    s.present=1;
    s.position=(lor_vec){p->pos[0],p->pos[1],p->pos[2]};
    s.velocity=(lor_vec){p->vel[0],p->vel[1],p->vel[2]};
    s.heading=(lor_vec){cos(p->heading)*cos(p->pitch),sin(p->heading)*cos(p->pitch),sin(p->pitch)};
    for(int i=0;xy && next && i<n;i++) {
        int j=next[i];if(j<0 || j>=n)continue;
        double dx=xy[2*j]-xy[2*i],dy=xy[2*j+1]-xy[2*i+1],len=dx*dx+dy*dy;
        if(len<.0001)continue;
        double t=((p->pos[0]-xy[2*i])*dx+(p->pos[1]-xy[2*i+1])*dy)/len;
        t=fmax(0,fmin(1,t));
        lor_vec ref={xy[2*i]+t*dx,xy[2*i+1]+t*dy,p->pos[2]};
        double d=lor_len2(lor_sub(ref,s.position));
        if(d<best) {
            best=d;s.road_valid=1;s.road_reference=ref;
            s.road_direction=(lor_vec){dx/sqrt(len),dy/sqrt(len),0};
        }
    }
    return s;
}
/* 0x5FC551-0x5FC5AE: per-car 3D separation from designated leader.
 * Leader's bar uses the nearest remaining challenger, not an arbitrary peer. */
static inline double log_gap(const lan_outrun *s,unsigned own,const lan_outrun_sample p[4]) {
    double gap=INFINITY;
    if(own!=s->leader)return -sqrt(lor_len2(lor_sub(p[own].position,p[s->leader].position)));
    for(unsigned i=0;i<s->count;i++)if(i!=own && s->live[i] && s->eliminated[i]==LOR_NONE) {
        double d=sqrt(lor_len2(lor_sub(p[i].position,p[own].position)));
        if(d<gap)gap=d;
    }
    return isfinite(gap)?gap:0;
}
/* Installed result captions. No fabricated round text; the lead has its own message (ng_outrun_hud). */
static inline uint32_t log_message(unsigned kind,int own,int participant) {
    if(kind==LOR_SETTLED)return own==participant?0xdc089c64u:0x5d1621b2u;
    if(kind==LOR_ELIMINATED && own==participant)return 0x5d1621b2u;
    return 0;
}
static inline double log_remaining(const lan_outrun *s) {
    return s->minutes?fmax(0,(double)s->minutes*60-s->tick/60.0):0;
}
#endif

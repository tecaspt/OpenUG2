#ifndef OPENUG2_LAN_STANDINGS_H
#define OPENUG2_LAN_STANDINGS_H

#include "lan.h"
#include <stdint.h>
#include <string.h>

enum { LAN_ROW_EMPTY=0, LAN_ROW_RACING, LAN_ROW_FINISHED,
       LAN_ROW_ENGINE, LAN_ROW_CRASH, LAN_ROW_QUIT };
typedef struct { uint32_t tick; uint8_t status; uint32_t score; } LanStanding;
typedef struct { uint32_t revision; LanStanding row[LAN_PLAYERS]; int by_score; } LanStandings;

/* The revision identifies a race attempt, including revision zero. */
static inline void lan_standings_begin(LanStandings *s,uint32_t revision,unsigned present_mask) {
    if(!s)return;
    memset(s,0,sizeof *s);s->revision=revision;
    for(int i=0;i<LAN_PLAYERS;i++)
        if(present_mask & (1u<<i))s->row[i].status=LAN_ROW_RACING;
}

/* A terminal row is immutable. A time is meaningful only for a finish. */
static inline int lan_standings_finish_row(LanStandings *s,uint32_t revision,int slot,
                                            int status,uint32_t tick,uint32_t score) {
    if(!s || s->revision!=revision || slot<0 || slot>=LAN_PLAYERS ||
       s->row[slot].status!=LAN_ROW_RACING || status<LAN_ROW_FINISHED || status>LAN_ROW_QUIT ||
       (status==LAN_ROW_FINISHED ? tick==0 : tick!=0) || score>LAN_SCORE_MAX)return 0;
    s->row[slot]=(LanStanding){.tick=tick,.status=(uint8_t)status,.score=score};
    return 1;
}
static inline int lan_standings_record(LanStandings *s,uint32_t revision,int slot,int status,uint32_t tick) {
    return s && s->by_score==0 && lan_standings_finish_row(s,revision,slot,status,tick,0);
}

/* Drift retains banked points for every terminal outcome. */
static inline int lan_standings_record_score(LanStandings *s,uint32_t revision,int slot,
                                            int status,uint32_t tick,uint32_t score) {
    return s && s->by_score==1 && lan_standings_finish_row(s,revision,slot,status,tick,score);
}

static inline int lan_standings_valid(const LanStandings *s,int final) {
    if(!s || (s->by_score!=0 && s->by_score!=1) || s->row[0].status==LAN_ROW_EMPTY)return 0;
    for(int i=0;i<LAN_PLAYERS;i++) {
        const LanStanding *r=&s->row[i];
        if(r->status>LAN_ROW_QUIT || (final && r->status==LAN_ROW_RACING) ||
           (r->status==LAN_ROW_FINISHED ? r->tick==0 : r->tick!=0) ||
           r->score>LAN_SCORE_MAX || ((!s->by_score || r->status<=LAN_ROW_RACING) && r->score))return 0;
    }
    return 1;
}

/* Returns whether slot a is behind slot b in a completed table. */
static inline int lan_standings_after(const LanStandings *s,int a,int b) {
    if(!lan_standings_valid(s,1) || a<0 || a>=LAN_PLAYERS || b<0 || b>=LAN_PLAYERS ||
       s->row[a].status==LAN_ROW_EMPTY || s->row[b].status==LAN_ROW_EMPTY)return 0;
    const LanStanding *x=&s->row[a],*y=&s->row[b];
    int gx=x->status==LAN_ROW_FINISHED?0:x->status==LAN_ROW_QUIT?2:1;
    int gy=y->status==LAN_ROW_FINISHED?0:y->status==LAN_ROW_QUIT?2:1;
    if(gx!=gy)return gx>gy;
    if(s->by_score && x->score!=y->score)return x->score<y->score;
    if(!s->by_score && gx==0 && x->tick!=y->tick)return x->tick>y->tick;
    return a>b;
}
/* Equal Drift scores share a place. Timed finishes use slot order for ties. */
static inline int lan_standings_place(const LanStandings *s,int slot) {
    if(!lan_standings_valid(s,1) || slot<0 || slot>=LAN_PLAYERS ||
       s->row[slot].status!=LAN_ROW_FINISHED)return 0;
    int place=1;
    for(int k=0;k<LAN_PLAYERS;k++) {
        if(k==slot || s->row[k].status!=LAN_ROW_FINISHED)continue;
        if(s->by_score ? s->row[k].score>s->row[slot].score :
           lan_standings_after(s,slot,k))place++;
    }
    return place;
}
#endif

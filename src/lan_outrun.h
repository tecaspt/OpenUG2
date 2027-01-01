#ifndef LAN_OUTRUN_H
#define LAN_OUTRUN_H
/* Standalone 60 Hz coordinator rules. IDs are stable slots 0..count-1.
 * Call init once per match, step once per race tick, next_round after settlement.
 * Units: metres, velocity in m/s, x/y horizontal and z vertical. Clocks are
 * 60 Hz race ticks. No retained poses. LOR_NONE means no stamp/winner/district.
 * Events include complete authoritative state: the greatest revision wins,
 * making duplicate, late and arbitrarily reordered delivery harmless, including
 * across rounds. Deliver the latest event (or full state) for recovery. A new
 * match needs a fresh receiver; revisions never wrap. No transport is defined.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>

#define LOR_MAX 4u
#define LOR_NONE UINT32_MAX
#define LOR_MAX_TICK (UINT32_MAX - 121u)
#define LOR_STATE_BYTES 196u
#define LOR_MAX_EVENTS 8u

enum { LOR_RUNNING, LOR_ROUND_OVER, LOR_MATCH_OVER, LOR_ABORTED };
enum { LOR_CLOCK, LOR_HANDOFF, LOR_ELIMINATED, LOR_LEFT,
       LOR_SETTLED, LOR_NEXT, LOR_HOST_LEFT };

typedef struct {
    uint32_t revision, round, tick, count, host, leader, phase;
    uint32_t minutes, target, imperial, seed, district, previous_district;
    uint32_t lead_since, pass_after, timed, winner;
    uint32_t grid[4], lead_ticks[4], eliminated[4], points[4];
    uint32_t live[4], left[4], place[4], reserved[3];
} lan_outrun;

typedef struct { double x, y, z; } lor_vec;
typedef struct {
    lor_vec position, velocity, heading;
    /* Leader's road reference from 0x5DD360 and base direction from 0x401B20.
     * road_valid=0 disables passing, but never escape. Direction need not be
     * normalized by this module; supply the program's unit road/heading vectors.
     * 0x40CBC0 is a linear dot projection, not a curved-route distance. */
    lor_vec road_reference, road_direction;
    uint32_t present, terminal, road_valid;
} lan_outrun_sample;

typedef struct {
    uint32_t kind, participant, race_tick;
    lan_outrun state;
} lan_outrun_event;

static inline double lor_dot2(lor_vec a, lor_vec b) { return a.x*b.x+a.y*b.y; }
static inline lor_vec lor_sub(lor_vec a, lor_vec b) {
    lor_vec r = {a.x-b.x,a.y-b.y,a.z-b.z}; return r;
}
static inline double lor_len2(lor_vec a) { return lor_dot2(a,a)+a.z*a.z; }
static inline int lor_vec_ok(lor_vec a) {
    return isfinite(a.x) && isfinite(a.y) && isfinite(a.z) &&
           fabs(a.x)<=1e12 && fabs(a.y)<=1e12 && fabs(a.z)<=1e12;
}
/* 0x43C140: return OLD seed modulo bound, then update the shared generator. */
static inline uint32_t lor_random(uint32_t *seed, uint32_t bound) {
    uint32_t r=*seed%bound, a=*seed^UINT32_C(0x1d872b41), b=a^(a>>5);
    *seed=(b<<27)^b^a; return r;
}
static inline uint32_t lor_district(uint32_t seed, uint32_t previous) {
    uint32_t r=seed^UINT32_C(0x1fe6d397), d, tries=0;
    /* 0x5FE403-0x5FE446; 0x4FEF50. Retail caps retries at ten.
     * Port rule: deterministic fallback enforces the requested no-repeat rule. */
    do { d=4091u+(lor_random(&r,UINT32_C(0x7fffffff))&3u); }
    while (d==previous && ++tries<10u);
    return d==previous ? 4091u+(d-4091u+1u)%4u : d;
}
static inline void lor_grid(lan_outrun *s, uint32_t first) {
    uint32_t order[4], n=0, i, k=0, r=s->seed^UINT32_C(0xe59314f2);
    for (i=0;i<s->count;i++) if (s->live[i] && i!=first) ++n;
    for (i=0;i<n;i++) order[i]=i;
    /* 0x5F9339-0x5F9393: n-1 swaps of two independently chosen indices.
     * These are grid values assigned in participant order, not shuffled IDs. */
    for (i=1;i<n;i++) {
        uint32_t a=lor_random(&r,n), b=lor_random(&r,n), t=order[a];
        order[a]=order[b]; order[b]=t;
    }
    for (i=0;i<4;i++) {
        s->grid[i]=0;
        if (s->live[i]) s->grid[i]=i==first ? 1u :
            order[k++]+1u+(first!=LOR_NONE);
    }
    /* 0x609815-0x609825: first race-list participant, not shuffled pole. */
    if (first==LOR_NONE) for (i=0;i<s->count;i++) if (s->live[i]) {
        s->leader=i; break;
    }
}
static inline int lor_valid(const lan_outrun *s) {
    uint32_t i,j,seen=0,places=0, active=0; uint64_t lead=0;
    if (s->count<2 || s->count>4 || s->host>=s->count ||
        s->leader>=s->count || s->phase>LOR_ABORTED || !s->round ||
        s->tick>LOR_MAX_TICK || s->minutes>LOR_MAX_TICK/3600u || s->imperial>1 ||
        s->timed>1 || s->district<4091 || s->district>4094 ||
        (s->previous_district!=LOR_NONE &&
         (s->previous_district<4091 || s->previous_district>4094 ||
          s->previous_district==s->district)) ||
        s->lead_since>s->tick || s->pass_after>s->tick+120u ||
        (s->winner!=LOR_NONE && s->winner>=s->count)) return 0;
    for (i=0;i<3;i++) if (s->reserved[i]) return 0;
    for (i=0;i<4;i++) {
        if (s->live[i]>1 || s->left[i]>1 || s->grid[i]>s->count ||
            s->place[i]>s->count || s->lead_ticks[i]>s->tick ||
            (s->eliminated[i]!=LOR_NONE && s->eliminated[i]>s->tick)) return 0;
        if (i>=s->count && (s->live[i] || s->left[i] || s->grid[i] ||
            s->place[i] || s->points[i] || s->lead_ticks[i] ||
            s->eliminated[i]!=LOR_NONE)) return 0;
        if (i<s->count && s->left[i]+s->live[i]!=1u) return 0;
        if (s->live[i] && !s->grid[i]) return 0;
        if (s->left[i] && s->eliminated[i]==LOR_NONE) return 0;
        if (s->live[i] && s->eliminated[i]==LOR_NONE) active++;
        if (s->grid[i]) { j=1u<<s->grid[i]; if (seen&j) return 0; seen|=j; }
        if (s->place[i]) { j=1u<<s->place[i]; if (places&j) return 0; places|=j; }
        lead+=s->lead_ticks[i];
    }
    if (lead>s->tick || (s->phase!=LOR_MATCH_OVER && s->winner!=LOR_NONE)) return 0;
    if (s->phase==LOR_RUNNING && (places || s->timed || !active ||
        !s->live[s->leader] || s->eliminated[s->leader]!=LOR_NONE ||
        s->winner!=LOR_NONE || lead!=s->lead_since)) return 0;
    if ((s->phase==LOR_ROUND_OVER || s->phase==LOR_MATCH_OVER) &&
        (active || places!=((1u<<(s->count+1u))-2u) ||
         !s->live[s->leader] || lead!=s->tick || s->lead_since!=s->tick)) return 0;
    if (s->phase==LOR_MATCH_OVER &&
        (s->winner==LOR_NONE || !s->live[s->winner])) return 0;
    return 1;
}
/* Fixed-size canonical little-endian state, version 1; no struct/padding casts.
 * Reader is transactional and rejects wrong size, version and invariants. */
static inline void lor_u32_write(uint8_t **p, uint32_t v) {
    unsigned i; for(i=0;i<4;i++) *(*p)++=(uint8_t)(v>>(i*8));
}
static inline uint32_t lor_u32_read(const uint8_t **p) {
    unsigned i; uint32_t v=0; for(i=0;i<4;i++) v|=(uint32_t)*(*p)++<<(i*8); return v;
}
#define LOR_SCALARS(X) X(revision) X(round) X(tick) X(count) X(host) X(leader) X(phase) \
 X(minutes) X(target) X(imperial) X(seed) X(district) X(previous_district) \
 X(lead_since) X(pass_after) X(timed) X(winner)
#define LOR_ARRAYS(X) X(grid,4) X(lead_ticks,4) X(eliminated,4) X(points,4) \
 X(live,4) X(left,4) X(place,4) X(reserved,3)
static inline int lan_outrun_write(const lan_outrun *s, uint8_t *out, size_t n) {
    uint8_t *p=out; unsigned i;
    if (!s || !out || n!=LOR_STATE_BYTES || !lor_valid(s)) return 0;
    lor_u32_write(&p,UINT32_C(0x31524f4c));
#define LOR_W(f) lor_u32_write(&p,s->f);
#define LOR_WA(f,n) for(i=0;i<n;i++) { lor_u32_write(&p,s->f[i]); }
    LOR_SCALARS(LOR_W) LOR_ARRAYS(LOR_WA)
#undef LOR_W
#undef LOR_WA
    return 1;
}
static inline int lan_outrun_read(lan_outrun *s, const uint8_t *in, size_t n) {
    const uint8_t *p=in; lan_outrun t; unsigned i;
    if (!s || !in || n!=LOR_STATE_BYTES) return 0;
    if (lor_u32_read(&p)!=UINT32_C(0x31524f4c)) return 0;
    memset(&t,0,sizeof t);
#define LOR_R(f) t.f=lor_u32_read(&p);
#define LOR_RA(f,n) for(i=0;i<n;i++) { t.f[i]=lor_u32_read(&p); }
    LOR_SCALARS(LOR_R) LOR_ARRAYS(LOR_RA)
#undef LOR_R
#undef LOR_RA
    if (!lor_valid(&t)) return 0;
    *s=t; return 1;
}
#undef LOR_SCALARS
#undef LOR_ARRAYS

static inline int lan_outrun_init(lan_outrun *s, uint32_t count, uint32_t host,
                                  uint32_t seed, uint32_t minutes,
                                  uint32_t target, uint32_t imperial) {
    lan_outrun t; uint32_t i;
    if (!s || count<2 || count>4 || host>=count || minutes>LOR_MAX_TICK/3600u || imperial>1) return 0;
    memset(&t,0,sizeof t);
    /* Minutes and points are numeric rules inputs, without menu restrictions.
     * Duration is bounded only to keep the race-tick representation exact. */
    t.count=count; t.host=host; t.seed=seed; t.minutes=minutes;
    t.target=target; t.imperial=imperial; t.round=1;
    t.winner=t.previous_district=LOR_NONE;
    for(i=0;i<4;i++) { t.live[i]=(i<count); t.eliminated[i]=LOR_NONE; }
    t.district=lor_district(seed,LOR_NONE); lor_grid(&t,LOR_NONE);
    *s=t; return 1;
}
static inline void lor_emit(lan_outrun *s, lan_outrun_event *e,
                            uint32_t kind, uint32_t id) {
    ++s->revision; e->kind=kind; e->participant=id; e->race_tick=s->tick; e->state=*s;
}
/* Only authoritative events from this match belong here. Snapshot versions
 * remove any dependency on arrival order; stale events have no side effects.
 * Returns -1 invalid, 0 duplicate/stale, 1 applied. */
static inline int lan_outrun_apply(lan_outrun *s, const lan_outrun_event *e) {
    if (!s || !e || e->kind>LOR_HOST_LEFT || e->participant>=e->state.count ||
        e->race_tick!=e->state.tick || !lor_valid(&e->state)) return -1;
    if (e->state.revision<=s->revision) return 0;
    *s=e->state; return 1;
}
/* 0x5F9FF2-0x5FA23C, 0x401B20, 0x40CBC0. Returns pass score:
 * slow leader: 3D separation; moving leader: oriented road gap.
 * Largest score wins; equal scores retain the first candidate (0x5FA1DC).
 * All gates use the actual inclusive/strict x87 comparisons. */
static inline int lor_pass(const lan_outrun_sample *l,
                          const lan_outrun_sample *c, double *score) {
    double ls=sqrt(lor_len2(l->velocity)), cs=sqrt(lor_len2(c->velocity));
    lor_vec dir=l->road_direction, delta=lor_sub(c->position,l->position);
    double v;
    if (!l->road_valid || (cs<10.0 && ls>=10.0) ||
        lor_len2(lor_sub(c->position,l->road_reference))>900.0) return 0;
    if (ls<10.0) {
        dir=l->velocity;
        if (lor_dot2(dir,dir)<1.929012417793274) dir=l->heading;
        if (lor_dot2(dir,c->heading)<0 ||
            lor_dot2(lor_sub(l->road_reference,c->position),c->heading)+
            (l->road_reference.z-c->position.z)*c->heading.z>=0) return 0;
        *score=sqrt(lor_len2(delta)); return 1;
    }
    v=lor_dot2(dir,l->velocity);
    /* 0x5FA150-0x5FA23C: below -5 km/h selects reversed direction,
     * above +5 km/h base direction; between (inclusive), use heading. */
    if (v< -1.388888955116272 ||
        (v<=1.388888955116272 && lor_dot2(dir,l->heading)<=0)) {
        dir.x=-dir.x; dir.y=-dir.y;
    }
    if (lor_dot2(dir,c->heading)<0) return 0;
    *score=lor_dot2(delta,dir);
    return *score>=0;
}
static inline void lor_handoff(lan_outrun *s, uint32_t id) {
    /* 0x5FA2AB-0x5FA2F0, replacement 0x5F9DBA-0x5F9DFB. */
    s->lead_ticks[s->leader]+=s->tick-s->lead_since;
    s->leader=id; s->lead_since=s->tick; s->pass_after=s->tick+120u;
}
/* Remove absent participants before a district's first race tick. */
static inline int lan_outrun_prestart(lan_outrun *s, unsigned present_mask,
                                     lan_outrun_event out[LOR_MAX_EVENTS]) {
    if (!s || !out || !lor_valid(s) || s->phase!=LOR_RUNNING || s->tick ||
        (present_mask & ~((1u<<s->count)-1u))) return -1;
    lan_outrun t=*s;
    uint32_t kinds[LOR_MAX_EVENTS], ids[LOR_MAX_EVENTS], n=0, live=0;
    if (!(present_mask & (1u<<t.host))) {
        t.phase=LOR_ABORTED;
        kinds[n]=LOR_HOST_LEFT; ids[n++]=t.host;
    } else {
        for (uint32_t i=0;i<t.count;i++) if(t.live[i] && !(present_mask & (1u<<i))) {
            t.live[i]=0; t.left[i]=1; t.eliminated[i]=0;
            kinds[n]=LOR_LEFT; ids[n++]=i;
        }
        if(!t.live[t.leader]) {
            uint32_t i;
            for(i=0;i<t.count;i++) if(t.live[i] && t.eliminated[i]==LOR_NONE) break;
            if(i<t.count) { lor_handoff(&t,i); kinds[n]=LOR_HANDOFF; ids[n++]=i; }
        }
        for(uint32_t i=0;i<t.count;i++) live+=t.live[i] && t.eliminated[i]==LOR_NONE;
        if(live<2) t.phase=LOR_ABORTED;
    }
    if(n>UINT32_MAX-t.revision || !lor_valid(&t)) return -1;
    for(uint32_t i=0;i<n;i++) lor_emit(&t,&out[i],kinds[i],ids[i]);
    *s=t; return (int)n;
}
static inline int lor_ahead(const lan_outrun *s, uint32_t a, uint32_t b) {
    if (s->left[a]!=s->left[b]) return !s->left[a];
    if (!s->timed) {
        if (a==s->leader || b==s->leader) return a==s->leader;
        if (s->eliminated[a]!=s->eliminated[b]) return s->eliminated[a]>s->eliminated[b];
    } else if (s->lead_ticks[a]!=s->lead_ticks[b]) return s->lead_ticks[a]>s->lead_ticks[b];
    return s->grid[a]<s->grid[b];
}
static inline void lor_settle(lan_outrun *s) {
    uint32_t ids[4]={0},i,j,live=0,top=0,ties=0,best=0;
    s->lead_ticks[s->leader]+=s->tick-s->lead_since; s->lead_since=s->tick;
    for(i=0;i<s->count;i++) {
        ids[i]=i; if(s->eliminated[i]==LOR_NONE) s->eliminated[i]=s->tick;
        live+=s->live[i];
    }
    /* Escape winner first, later elimination before earlier elimination;
     * timed ordering 0x608B53 / 0x5EEEC0: lead time descending, grid ascending.
     * Port rule: simultaneous escape eliminations also use grid ascending;
     * leavers rank last, receive zero points, and cannot return this match. */
    for(i=1;i<s->count;i++) for(j=i;j && lor_ahead(s,ids[j],ids[j-1]);j--) {
        uint32_t t=ids[j]; ids[j]=ids[j-1]; ids[j-1]=t;
    }
    for(i=0;i<s->count;i++) {
        uint32_t id=ids[i], award=i==0?10u:i==1?6u:i==2?3u:0u;
        s->place[id]=i+1;
        /* 0x6095F0-0x609603; port rule: saturate at representable maximum. */
        if(!s->left[id]) s->points[id]=s->points[id]>UINT32_MAX-award ?
            UINT32_MAX : s->points[id]+award;
        if(s->live[id]) {
            if(!ties || s->points[id]>top) { top=s->points[id]; best=id; ties=1; }
            else if(s->points[id]==top) ++ties;
        }
    }
    /* 0x609609-0x60960F: settlement retains the round winner as leader,
     * including a timed winner who was not leading at the deadline. */
    s->leader=ids[0]; s->phase=LOR_ROUND_OVER;
    /* 0x5027B1-0x502838: unique highest at/above target; ties continue.
     * 0x60969C-0x6096ED: no opponent left ends continuation. */
    if ((s->target && top>=s->target && ties==1) || live<2) {
        s->phase=LOR_MATCH_OVER; s->winner=best;
    }
}
/* Output capacity must be LOR_MAX_EVENTS; returns count, or -1 without mutation.
 * A CLOCK snapshot is always last, so ordinary tick/lead-clock state converges
 * too. Intermediate notifications carry the final tick snapshot and revision;
 * consumers deduplicate notifications by (revision, kind, participant). */
static inline int lan_outrun_step(lan_outrun *s, const lan_outrun_sample in[4],
                                 lan_outrun_event out[LOR_MAX_EVENTS]) {
    lan_outrun t; uint32_t i,n=0,active=0,candidate=LOR_NONE;
    uint32_t kinds[7],ids[7]; double best=0;
    if(!s || !in || !out || !lor_valid(s) || s->phase!=LOR_RUNNING ||
       s->tick==LOR_MAX_TICK || s->revision>UINT32_MAX-LOR_MAX_EVENTS) return -1;
    for(i=0;i<s->count;i++) if(in[i].present>1 || in[i].terminal>1 ||
       in[i].road_valid>1 || !lor_vec_ok(in[i].position) ||
       !lor_vec_ok(in[i].velocity) || !lor_vec_ok(in[i].heading) ||
       !lor_vec_ok(in[i].road_reference) || !lor_vec_ok(in[i].road_direction)) return -1;
    t=*s; ++t.tick;
    /* Port rule: host departure aborts, preserving scores; no migration. */
    if(!in[t.host].present || in[t.host].terminal) {
        t.phase=LOR_ABORTED; lor_emit(&t,&out[0],LOR_HOST_LEFT,t.host); *s=t; return 1;
    }
    for(i=0;i<t.count;i++) if(t.live[i] && (!in[i].present || in[i].terminal)) {
        t.live[i]=0; t.left[i]=1;
        if(t.eliminated[i]==LOR_NONE) t.eliminated[i]=t.tick;
        kinds[n]=LOR_LEFT; ids[n++]=i;
    }
    if(!t.live[t.leader]) {
        /* 0x5F9D14-0x5F9DFB: first eligible participant in race-list order. */
        for(i=0;i<t.count;i++) if(t.live[i] && t.eliminated[i]==LOR_NONE) break;
        if(i==t.count) { t.phase=LOR_ABORTED; }
        else { lor_handoff(&t,i); kinds[n]=LOR_HANDOFF; ids[n++]=i; }
    }
    if(t.phase==LOR_RUNNING) {
        /* 0x5F9E21-0x5F9EDE: expiry precedes separation and passing. */
        if(t.minutes && t.tick>=t.minutes*3600u) {
            t.timed=1; lor_settle(&t); kinds[n]=LOR_SETTLED; ids[n++]=t.leader;
        } else {
            double escape=t.imperial?304.9:300.0;
            for(i=0;i<t.count;i++) if(t.live[i] && i!=t.leader && t.eliminated[i]==LOR_NONE) {
                /* 0x5F9F99-0x5F9FC9: strict 3D escape, independently per car. */
                if(lor_len2(lor_sub(in[i].position,in[t.leader].position))>escape*escape) {
                    t.eliminated[i]=t.tick; kinds[n]=LOR_ELIMINATED; ids[n++]=i;
                } else {
                    double score; ++active;
                    if(lor_pass(&in[t.leader],&in[i],&score) &&
                       (candidate==LOR_NONE || score>best)) { candidate=i; best=score; }
                }
            }
            if(!active) { lor_settle(&t); kinds[n]=LOR_SETTLED; ids[n++]=t.leader; }
            /* 0x5FA283-0x5FA2A9: strictly AFTER deadline, only handoffs guarded. */
            else if(candidate!=LOR_NONE && t.tick>t.pass_after) {
                lor_handoff(&t,candidate); kinds[n]=LOR_HANDOFF; ids[n++]=candidate;
            }
        }
    }
    for(i=0;i<n;i++) lor_emit(&t,&out[i],kinds[i],ids[i]);
    lor_emit(&t,&out[n],LOR_CLOCK,t.leader); *s=t; return (int)n+1;
}
static inline int lan_outrun_next_round(lan_outrun *s, lan_outrun_event *out) {
    uint32_t i,first=LOR_NONE; lan_outrun t;
    if(!s || !out || !lor_valid(s) || s->phase!=LOR_ROUND_OVER ||
       s->round==UINT32_MAX || s->revision==UINT32_MAX) return 0;
    t=*s;
    for(i=0;i<t.count;i++) if(t.place[i]==1) first=i;
    /* 0x609609-0x60960F winner leads; 0x609626-0x609726 next district. */
    t.leader=first; ++t.round;
    /* Port rule: advance the owned shared seed once per round using 0x43C140;
     * retail's ownership/update schedule of that seed remains untraced. */
    (void)lor_random(&t.seed,UINT32_C(0x7fffffff));
    t.previous_district=t.district; t.district=lor_district(t.seed,t.district);
    t.tick=t.lead_since=t.pass_after=t.timed=0; t.phase=LOR_RUNNING;
    for(i=0;i<4;i++) {
        t.lead_ticks[i]=t.place[i]=0; t.eliminated[i]=t.left[i]?0:LOR_NONE;
    }
    lor_grid(&t,first); lor_emit(&t,out,LOR_NEXT,first); *s=t; return 1;
}
#endif

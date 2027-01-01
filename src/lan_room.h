/* A discovery reply is only a candidate. The selected event must still
 * match inside the room connection before the player can join. */
#ifndef OPENUG2_LAN_ROOM_H
#define OPENUG2_LAN_ROOM_H
#include "lan.h"
#include "lan_session.h"
#include <string.h>

typedef struct {
    uint32_t room;
    LanEndpoint host;
    unsigned char pin[LAN_PIN_BYTES];
} LanConfirmation;

/* A five-second window covers two batches of up to 32 send frames,
 * plus the once-a-second queries. Keep the actual time of each frame. */
enum { LAN_QUERY_HISTORY = 72 };
typedef struct { uint32_t id; double at; } LanQuery;

typedef struct {
    LanSession *session;
    LanGame wanted;
    int step, checking;
    double check_at;
    LanQuery query[LAN_QUERY_HISTORY];
    int last_query;
    double listed[LAN_FOUND];   /* query time for each row, independent of arrival time */
} LanRoom;

static inline LanEndpoint lan_endpoint(const unsigned char addr[4],uint16_t port) {
    LanEndpoint p={.port=port};
    memcpy(p.addr,addr,4);
    return p;
}

static inline int lan_same_room(const LanGame *a,const LanGame *b) {
    return a->id==b->id && a->port==b->port && !memcmp(a->addr,b->addr,4);
}

/* Roster count and latency can change while the player chooses a car. */
static inline int lan_same_event(const LanGame *a,const LanGame *b) {
    const LanRace *x=&a->race,*y=&b->race;
    return lan_same_room(a,b) && !strncmp(a->name,b->name,LAN_NAME) && a->locked==b->locked &&
        a->restrictions==b->restrictions && a->breaker==b->breaker && a->collision==b->collision &&
        x->event==y->event && x->revision==y->revision && x->kind==y->kind && x->laps==y->laps &&
        x->reverse==y->reverse && x->traffic==y->traffic && x->opponents==y->opponents &&
        x->target==y->target && x->minutes==y->minutes && x->seed==y->seed;
}

static inline int lan_confirmed_before(const LanConfirmation *old,const LanGame *g) {
    return old->room && old->room==g->id && old->host.port==g->port &&
           !memcmp(old->host.addr,g->addr,4);
}
#endif

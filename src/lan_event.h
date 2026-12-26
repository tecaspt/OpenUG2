/* Room admission to the local race adapter. Wire validation in lan.c has no
 * catalogue; keep course/rule validation here, before joining or loading. */
#ifndef OPENUG2_LAN_EVENT_H
#define OPENUG2_LAN_EVENT_H
#include "game_catalog.h"
#include "race.h"
#include "lan.h"

static inline int lan_event_supported(int kind,int downhill) {
    (void)downhill;
    return kind==LAN_RACE_OUTRUN || kind==N2_RACE_CIRCUIT || kind==N2_RACE_SPRINT ||
        kind==N2_RACE_DRAG || kind==N2_RACE_STREETX || kind==N2_RACE_URL || kind==N2_RACE_DRIFT;
}
/* PC 1.2 0x4b3e72–0x4b3ea6: URL uses 2, Street X and lap Drift 4. */
static inline int lan_event_min_laps(int kind) {
    return kind==N2_RACE_DRIFT || kind==N2_RACE_STREETX ? 4 : 2;
}
static inline int lan_event_index(const GameCatalog *cat,const LanRace *race) {
    if(!cat || !race || race->traffic || race->opponents || race->reverse>1)return -1;
    for(int k=0;k<cat->nev;k++) {
        const GcEvent *e=&cat->ev[k];
        if((uint32_t)e->id!=race->event)continue;
        if(race->kind==LAN_RACE_OUTRUN)
            return race->event>=4091 && race->event<=4094 && race->laps==1 && !race->reverse ? k : -1;
        /* 0x4987ed–0x498800 excludes these courses in LAN/online. */
        if((race->kind && race->kind!=e->kind) || e->id==4000 || e->id==4801 || !lan_event_supported(e->kind,e->downhill) ||
           (race->reverse && !e->allows_reverse))return -1;
        if(e->circuit ? race->laps<lan_event_min_laps(e->kind) || race->laps>10 : race->laps!=1)return -1;
        return k;
    }
    return -1;
}
#endif

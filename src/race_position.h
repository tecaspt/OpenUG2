#ifndef OPENUG2_RACE_POSITION_H
#define OPENUG2_RACE_POSITION_H

#include "ai.h"
#include "race_results_projection.h"
#include "world.h"

/* The HUD and style rules read the same live event place. Finished entrants
 * precede unfinished entrants; eliminated entrants no longer occupy a place. */
static inline int race_live_place(const RaceResultsProjection *projection,
        const WRace *player,const float player_pos[3],const AiCar *cars,
        const AiRace *drivers,int count,int slot) {
    const WRace *own=slot<0?player:&drivers[slot].progress;
    const float *pos=slot<0?player_pos:cars[slot].pos;
    int drift=player->kind==N2_RACE_DRIFT,place=1,index=slot+1;
    int projected=!drift && projection && projection->route &&
        projection->count==count+1 && projection->initialized[0];
    for(int k=0;projected && k<count;k++)
        if(!drivers[k].eliminated && !projection->initialized[k+1])projected=0;
    /* At 0x56de46 the ranking list receives completed slides only. */
    float value=drift?own->drift.bank:projected?projection->progress[index]:
        world_race_progress_value(own,pos[0],pos[1]);
    if(slot>=0) {
        float other=drift?player->drift.bank:projected?projection->progress[0]:
            world_race_progress_value(player,player_pos[0],player_pos[1]);
        if((!drift && player->finished) || other>value)place++;
    }
    for(int k=0;k<count;k++)if(k!=slot && !drivers[k].eliminated) {
        const WRace *other=&drivers[k].progress;
        float progress=drift?other->drift.bank:projected?projection->progress[k+1]:
            world_race_progress_value(other,cars[k].pos[0],cars[k].pos[1]);
        if((!drift && other->finished) || progress>value)place++;
    }
    return place;
}
#endif

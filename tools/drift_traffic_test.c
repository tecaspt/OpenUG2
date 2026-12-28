#include "ai.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

int main(void) {
    AiCar cars[N_OPENWORLD_AI]={0};
    AiTraffic routes[N_OPENWORLD_AI]={0};
    AiTrafficWorld world={.ambient=cars,.ambient_routes=routes,.ambient_count=8};
    float pos[3]={10,20,30},distances[N_OPENWORLD_AI];
    for(int k=0;k<8;k++) {
        cars[k].traffic=1;routes[k].present=1;routes[k].to=1;
        cars[k].pos[0]=10;cars[k].pos[1]=20;cars[k].pos[2]=30;
    }
    cars[0].pos[0]+=1;
    cars[1].pos[1]+=10;
    cars[2].pos[2]+=20;
    cars[3].pos[0]+=18;cars[3].pos[1]+=24;
    routes[4].present=0; /* absent */
    routes[5].to=-1;routes[5].stop_reason=7; /* parked */
    cars[6].traffic=0; /* racer */
    routes[7].to=-1;routes[7].stop_reason=9; /* waiting in traffic */
    cars[7].pos[2]+=2;
    int n=ai_drift_traffic_distances(&world,pos,distances);
    assert(n==5);
    assert(fabsf(distances[0]-1)<.0001f && fabsf(distances[1]-10)<.0001f);
    assert(fabsf(distances[2]-20)<.0001f && fabsf(distances[3]-30)<.0001f);
    assert(fabsf(distances[4]-2)<.0001f);
    assert(ai_drift_traffic_distances(NULL,pos,distances)==0);
    puts("drift traffic inputs: ok");
    return 0;
}

#include "career_opponents.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    static CareerData cd;
    RaceAiSourceEvent event={0};
    char cars[][64]={"350Z","ESCALADE","GTO","HUMMER","NAVIGATOR","RX8","SUPRA"};
    CareerOpponentCar chosen[3];
    cd.npreset=1; cd.preset[0].name_hash=42;
    snprintf(cd.preset[0].name,sizeof cd.preset[0].name,"CALEB_GTO");
    snprintf(cd.preset[0].car,sizeof cd.preset[0].car,"GTO");
    event.count=3; event.driver[2].preset_hash=42;
    for(int k=0;k<3;k++)chosen[k]=career_opponent_car(&cd,&event,cars,7,"RX8",0,11,k,chosen,k);
    assert(!strcmp(chosen[2].car,"GTO") && !strcmp(chosen[2].preset,"CALEB_GTO"));
    assert(strcmp(chosen[0].car,chosen[1].car) && strcmp(chosen[0].car,"GTO") && strcmp(chosen[1].car,"GTO"));
    assert(strcmp(chosen[0].car,"RX8") && strcmp(chosen[1].car,"RX8"));
    event.count=0;
    for(int k=0;k<3;k++) {
        chosen[k]=career_opponent_car(&cd,&event,cars,7,"RX8",1,11,k,chosen,k);
        assert(career_opponent_suv(chosen[k].car));
        for(int j=0;j<k;j++)assert(strcmp(chosen[k].car,chosen[j].car));
    }
    for(int k=0;k<3;k++) {
        chosen[k]=career_opponent_car(&cd,&event,cars,7,"HUMMER",1,11,k,chosen,k);
        assert(career_opponent_suv(chosen[k].car));
        for(int j=0;j<k;j++)assert(strcmp(chosen[k].car,chosen[j].car));
    }
    assert(!career_opponent_paint(&cd,11,0));
    for(int k=0;k<130;k++){cd.paint[k].key=1000+k;cd.paint[k].group=k<60?CD_PAINT_GLOSS:k<120?CD_PAINT_METAL:CD_PAINT_RIM;}
    cd.npaint=130;
    for(int k=0;k<5;k++) {
        uint32_t key=career_opponent_paint(&cd,4013,k);
        assert(key>=1000 && key<1120 && key==career_opponent_paint(&cd,4013,k));
        for(int j=0;j<k;j++)assert(key!=career_opponent_paint(&cd,4013,j));
    }
    puts("career opponents: ok");
    return 0;
}

#include "hud_neighbourhood.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    static CareerData cd;
    cd.nhood=2;
    strcpy(cd.hood[0].name,"AIRPORT");
    strcpy(cd.hood[1].name,"CITY_CORE");
    for(int i=0;i<2;i++){
        float x=(float)(i*20);
        cd.hood[i].n=4;
        float p[4][2]={{x,0},{x+10,0},{x+10,10},{x,10}};
        memcpy(cd.hood[i].poly,p,sizeof p);
    }
    HudNeighbourhood s={0};
    hud_neighbourhood_sample(&s,&cd,1,5,5);
    uint32_t airport=ug_hash_upper("NEIGHBOURHOOD_AIRPORT");
    uint32_t city=ug_hash_upper("NEIGHBOURHOOD_CITY_CORE");
    assert(s.key==airport);
    hud_neighbourhood_sample(&s,&cd,7,25,5); assert(s.key==airport);
    hud_neighbourhood_sample(&s,&cd,8,25,5); assert(s.key==city);
    uint32_t shown=0; int visible=0;
    assert(!hud_neighbourhood_changed(&shown,&visible,s.key,0) && !shown && !visible);
    assert(hud_neighbourhood_changed(&shown,&visible,s.key,1) && shown==city && visible);
    assert(!hud_neighbourhood_changed(&shown,&visible,s.key,1));
    assert(!hud_neighbourhood_changed(&shown,&visible,airport,0) && !visible);
    assert(!hud_neighbourhood_changed(&shown,&visible,city,1) && !visible);
    assert(hud_neighbourhood_changed(&shown,&visible,airport,1) && visible);
    hud_neighbourhood_sample(&s,&cd,16,50,50); assert(s.key==city && !s.zone);
    hud_neighbourhood_sample(&s,&cd,17,5,5); assert(s.key==city);
    hud_neighbourhood_sample(&s,&cd,24,5,5); assert(s.key==airport);
    /* A frame in the same drive, including a pause, keeps the sample. */
    assert(!hud_neighbourhood_departed(&s,1) && s.key==airport);
    for (int pending=0;pending<2;pending++) {
        hud_neighbourhood_sample(&s,&cd,32,5,5);
        assert(s.key==airport);
        shown=0; visible=0;
        if (!pending) assert(hud_neighbourhood_changed(&shown,&visible,s.key,1));
        /* Dropping the widget alone would replay A, even at an unknown pose. */
        HudNeighbourhood retained=s;
        shown=0; visible=0;
        hud_neighbourhood_sample(&retained,&cd,35,50,50);
        assert(hud_neighbourhood_changed(&shown,&visible,retained.key,1));
        assert(hud_neighbourhood_departed(&s,0));
        assert(!s.key && !s.sampled && !s.zone && !hud_neighbourhood_departed(&s,0));
        shown=0; visible=0;
        hud_neighbourhood_sample(&s,&cd,35,50,50);
        assert(s.sampled && !s.key && !hud_neighbourhood_changed(&shown,&visible,s.key,1));
        hud_neighbourhood_sample(&s,&cd,40,25,5);
        assert(s.key==city && hud_neighbourhood_changed(&shown,&visible,s.key,1));
        assert(!hud_neighbourhood_changed(&shown,&visible,s.key,1));
        assert(hud_neighbourhood_departed(&s,0));
        hud_neighbourhood_sample(&s,&cd,41,5,5);
        assert(s.key==airport);
    }
    puts("hud_neighbourhood_test: passed");
    return 0;
}

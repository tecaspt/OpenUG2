#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "horn_wind.h"

int main(void) {
    const WindZone z={-120,17,17,8,8}; HornWind s={0};
    assert(horn_wind_tick(&s,&z,1,16383,1.26667f/60)==-3);
    memset(&s,0,sizeof s);
    assert(horn_wind_tick(&s,&z,1,32767,17.f/60)==-119);
    assert(horn_wind_tick(&s,&z,1,16383,1.f/60)==-59);
    assert(horn_wind_tick(&s,&z,3,32767,17.f/60)==-238);
    assert(horn_wind_tick(&s,&z,0,32767,1.f/60)==-238);
    assert(horn_wind_tick(&s,&z,0,32767,17.f/60)==0);
    memset(&s,0,sizeof s);
    int partial=horn_wind_tick(&s,&z,1,32767,8.f/60); assert(partial<0 && partial>-119);
    assert(horn_wind_tick(&s,&z,0,32767,1.f/60)==partial);
    int later=horn_wind_tick(&s,&z,0,32767,4.f/60); assert(later>partial && later<0);
    assert(horn_wind_tick(&s,&z,0,32767,0)==later);
    assert(horn_wind_tick(&s,&z,0,32767,NAN)==later);
    assert(horn_wind_tick(&s,&z,0,0,0)==0);
    assert(horn_wind_tick(&s,NULL,1,32767,1)==0);
    HornWind a={0},b={0};
    (void)horn_wind_tick(&a,&z,1,32767,10.f/60);
    for (int i=0;i<10;i++) (void)horn_wind_tick(&b,&z,1,32767,1.f/60);
    assert(fabsf(a.slot[0].factor-b.slot[0].factor)<1e-6f);
    assert(horn_wind_tick(&a,&z,1,32767,0)==horn_wind_tick(&b,&z,1,32767,0));

    /* All six sources contribute independently, even during overlap. */
    memset(&s,0,sizeof s);
    unsigned mask=(1u<<TRS_VOICES)-1;
    assert(horn_wind_tick(&s,&z,mask,32767,1)==-119*TRS_VOICES);
    assert(horn_wind_tick(&s,&z,mask,16383,1)==-59*TRS_VOICES);
    assert(horn_wind_tick(&s,&z,mask,-1,1)==0);
    assert(horn_wind_tick(&s,&z,mask,33000,1)==-119*TRS_VOICES);
    assert(horn_wind_tick(&s,&z,2,32767,1)==-119*TRS_VOICES);
    assert(horn_wind_tick(&s,&z,2,32767,1)==-119);
    WindZone broken=z; broken.attack=0;
    assert(!horn_wind_tick(&s,&broken,2,32767,1));
    broken=z; broken.release_kind=1;
    assert(!horn_wind_tick(&s,&broken,2,32767,1));
    puts("horn wind tests passed");
    return 0;
}

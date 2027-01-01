#undef NDEBUG
#include <assert.h>
#include <math.h>
#include "rival_tyre.h"
#define NEAR(a,b) assert(fabsf((a)-(b))<1e-6f)
int main(void) {
    NEAR(rival_tyre_body(1,.8f,0,0),306.f/1024);
    NEAR(rival_tyre_body(1,.8f,0,1),384.f/1024);
    NEAR(rival_tyre_body(1,.8f,1,0),445.f/1024);
    NEAR(rival_tyre_body(1,.8f,1,1),445.f/1024);
    NEAR(rival_tyre_body(5,.3f,0,0),rival_tyre_body(5,-.3f,0,0));
    NEAR(rival_tyre_body(.999f,.8f,0,0),0);
    NEAR(rival_tyre_body(NAN,.8f,0,0),0);
    NEAR(rival_tyre_body(INFINITY,.8f,0,0),0);
    NEAR(rival_tyre_body(1,NAN,0,0),0);
    NEAR(rival_tyre_body(1,INFINITY,1,0),0);
    NEAR(rival_tyre_body(1,.1f,0,0),0);
    NEAR(rival_tyre_body(1,.3f,0,0),153.f/1024);
    assert(rival_tyre_material(3,3,7,9)==3);
    assert(rival_tyre_material(3,4,4,7)==4);
    assert(rival_tyre_material(3,4,3,7)==4);
    assert(rival_tyre_material(3,4,3,3)==3);
    assert(rival_tyre_material(3,4,7,3)==3);
    assert(rival_tyre_loose(8) && rival_tyre_loose(9) && !rival_tyre_loose(7));
    NEAR(rival_tyre_ground_gain(0,14),0);
    NEAR(rival_tyre_ground_gain(1,14),.353374f);
    NEAR(rival_tyre_ground_gain(1,15),.353374f);
    NEAR(rival_tyre_ground_gain(1,22),.353374f);
    NEAR(rival_tyre_ground_gain(1,8),1);
    NEAR(rival_tyre_angle(0,65535),6.2831853f/65536);
    NEAR(rival_tyre_angle(6.2831853f,1),-6.2831853f/65536);
    NEAR(rival_tyre_angle(0,32768),3.14159265f);
    NEAR(rival_tyre_angle(NAN,0),0);
    RivalSurface pair={0};
    int id[4]={1,1,1,1};
    assert(rival_tyre_surface(&pair,id)==1);
    id[0]=8; id[1]=14;
    assert(rival_tyre_surface(&pair,id)==1 && pair.id[0]==1 && pair.id[1]==1);
    id[2]=8;
    assert(rival_tyre_surface(&pair,id)==1 && pair.id[0]==8);
    id[3]=14;
    assert(rival_tyre_surface(&pair,id)==14 && pair.id[1]==14);
    return 0;
}

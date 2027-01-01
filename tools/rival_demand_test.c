#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <string.h>
#include "rival_demand.h"
#define STEP(s,v,d,a,st,n,sh,t) assert(rival_demand_step(&(s),v,d,a,st,n,sh,t))
int main(void) {
    RivalDemand s = {0};
    STEP(s,10,1,3,1,0,0,.1f); assert(s.state==1 && !s.accel && !s.steer_positive);
    STEP(s,10,1,3,0,0,0,.1f); assert(s.state==3 && s.active);
    STEP(s,10,1,3,0,0,1,.1f); assert(s.active);
    STEP(s,10,1,3,0,0,0,.11f); assert(s.accel);
    s=(RivalDemand){0}; STEP(s,10,-2,4,0,0,0,.1f); assert(s.brake && s.steer_positive && s.state==3);
    STEP(s,10,-2,4,0,0,0,1.01f); assert(s.state==5);
    STEP(s,10,-2,4,0,0,0,.51f); assert(s.state==4);
    STEP(s,10,-2,4,0,0,0,.51f); assert(s.state==5);
    s=(RivalDemand){0}; STEP(s,10,-2,-4,0,0,0,.1f); STEP(s,10,-2,-4,0,0,0,1.f); assert(s.state==6);
    s=(RivalDemand){0}; STEP(s,0,0,0,0,0,0,.1f); STEP(s,0,0,0,0,0,0,1.f); assert(s.state==2 && !s.active);
    STEP(s,0,2,0,0,1,0,.1f); assert(s.state==2 && !s.accel && s.active);
    STEP(s,3,2,0,0,0,0,.1f); assert(s.state==3 && s.accel && s.active);
    s=(RivalDemand){0}; STEP(s,10,.5f,2,0,0,0,.2f); assert(!s.accel && !s.steer_positive);
    STEP(s,10,.5f,2,0,0,0,.2f); assert(!s.accel && !s.steer_positive);
    STEP(s,10,.5f,2,0,0,0,.02f); assert(s.accel && !s.steer_positive);
    STEP(s,10,.5f,2,0,0,0,.1f); assert(s.steer_positive);
    s=(RivalDemand){0}; STEP(s,10,-.2f,0,0,0,0,.1f); assert(!s.brake);
    STEP(s,10,-.2f,0,0,0,0,.02f); assert(s.brake);
    RivalDemand before=s; assert(!rival_demand_step(&s,NAN,0,0,0,0,0,.1f)); assert(!memcmp(&s,&before,sizeof s));
    assert(!rival_demand_step(&s,0,0,0,0,0,0,0)); assert(!memcmp(&s,&before,sizeof s));
    s=(RivalDemand){0}; STEP(s,0,0,0,1,1,1,.1f); assert(!s.active);
    return 0;
}

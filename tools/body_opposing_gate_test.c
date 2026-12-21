#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include "body_response.h"

static float opposing(int state,int count,float speed) {
    ResBody body={.mass=2,.moment={0,0,3}};
    BodyMotion motion={.omega={0,0,speed}};
    body_opposing(&body,&motion,state,count);
    return body.moment[2];
}

int main(void) {
    float applied=opposing(0,1,.45f);
    assert(applied<3);
    assert(opposing(0,-1,.45f)==applied);
    assert(opposing(0,INT_MIN,.45f)==applied);
    assert(opposing(0,2,.45f)==3);
    assert(opposing(1,-1,.45f)==3);
    assert(opposing(2,-1,.45f)==3);
    assert(opposing(3,-1,.45f)==applied);
    assert(opposing(0,-1,.5f)==3);
    assert(opposing(0,-1,NAN)==3);
    ResBody body={.mass=2,.moment={0,0,3}};
    BodyMotion motion={.omega={nextafterf(.5f,0),.000125f,0}};
    body_opposing(&body,&motion,0,1);
    assert(body.moment[0]==0 && body.moment[1]==0 && body.moment[2]==3);
    ResBody a={.mass=2000000},b=a;
    BodyMotion x={.omega={0,0,.45f}},y={.omega={.0001f,0,.45f}};
    body_opposing(&a,&x,0,1);
    body_opposing(&b,&y,0,1);
    assert(a.moment[2]==b.moment[2]);
    puts("body opposing gates: PASS");
    return 0;
}

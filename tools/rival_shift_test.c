#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <string.h>
#include "rival_shift.h"
#define NEAR(a,b) assert(fabsf((a)-(b))<.001f)
int main(void) {
    RivalShift s={0}, other={0}; float v;
    v=rival_shift_step(&s,1,3,80,.2f,.05f); NEAR(v,40); assert(s.phase==1);
    v=rival_shift_step(&s,0,3,80,.2f,.05f); NEAR(v,0);
    v=rival_shift_step(&s,0,3,80,.2f,.35f); NEAR(v,0); assert(s.phase==1);
    v=rival_shift_step(&s,0,3,80,.2f,.02f); NEAR(v,80); assert(s.phase==2);
    NEAR(s.concurrent,.02f); NEAR(s.elapsed,0);
    v=rival_shift_step(&s,0,3,80,.2f,.33f); NEAR(v,80); assert(s.phase==3);
    v=rival_shift_step(&s,0,3,80,.2f,.19f); assert(s.phase==3);
    v=rival_shift_step(&s,0,3,80,.2f,.02f); assert(s.phase==0); NEAR(v,80);
    v=rival_shift_step(&s,-1,2,80,0,.025f); NEAR(v,40); assert(s.phase==4);
    v=rival_shift_step(&s,0,2,80,0,.225f); NEAR(v,0); assert(s.phase==4);
    v=rival_shift_step(&s,0,2,80,0,.02f); NEAR(v,0); assert(s.phase==5);
    v=rival_shift_step(&s,0,2,80,0,.215f); NEAR(v,100); assert(s.phase==5);
    v=rival_shift_step(&s,0,2,80,0,.21f); NEAR(v,100); assert(s.phase==6);
    v=rival_shift_step(&s,0,2,80,0,.215f); NEAR(v,0); assert(s.phase==6);
    v=rival_shift_step(&s,0,2,80,0,.05f); NEAR(v,0); assert(s.phase==7);
    v=rival_shift_step(&s,0,2,80,0,.02f); NEAR(v,80); assert(s.phase==0);
    v=rival_shift_step(&other,1,6,60,.1f,0); NEAR(v,60); assert(other.phase==1 && s.phase==0);
    RivalShift before=other; v=rival_shift_step(&other,0,6,60,.1f,-1); NEAR(v,60); assert(!memcmp(&other,&before,sizeof other));
    v=rival_shift_step(&other,0,1,60,.1f,.1f); assert(!memcmp(&other,&before,sizeof other));
    v=rival_shift_step(&other,0,6,60,NAN,.1f); assert(!memcmp(&other,&before,sizeof other));
    other=(RivalShift){0}; NEAR(rival_shift_step(&other,0,2,33,0,0),33); assert(other.phase==0);
    return 0;
}

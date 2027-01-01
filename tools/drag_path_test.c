#include "drag_path.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static int near(float a,float b) { return fabsf(a-b)<1e-5f; }
int main(void) {
    const float pos[3]={0,0,0},forward[2]={1,0},zero[2]={0,0};
    float target[2]={99,99};
    assert(drag_path_aim(NULL,0,pos,forward,5,0,target)==-1 && target[0]==0 && target[1]==0);
    const DragPathPoint one[]={{{3,4,0},7}};
    assert(drag_path_aim(one,1,pos,forward,2.5f,0,target)==0);
    assert(near(target[0],1.5f) && near(target[1],2));
    const DragPathPoint straight[]={{{3,0,0},4},{{8,0,0},5},{{13,0,0},6}};
    assert(drag_path_aim(straight,3,pos,forward,6,0,target)==1);
    assert(near(target[0],6) && near(target[1],0));
    assert(drag_path_aim(straight,3,pos,forward,15,0,target)==2);
    assert(near(target[0],15) && near(target[1],0));
    const DragPathPoint elevated[]={{{3,0,4},0},{{6,0,8},1}};
    assert(drag_path_aim(elevated,2,pos,forward,2.5f,0,target)==0);
    assert(near(target[0],1.5f) && near(target[1],0));
    assert(drag_path_aim(elevated,2,pos,forward,12.5f,0,target)==1);
    assert(near(target[0],7.5f) && near(target[1],0));
    const DragPathPoint filtered[]={{{-8,0,0},0},{{0,4,0},1},{{4,0,0},2},{{8,0,0},3}};
    assert(drag_path_aim(filtered,4,pos,forward,2,0,target)==2);
    assert(near(target[0],2) && near(target[1],0));
    assert(drag_path_aim(filtered,4,pos,zero,2,0,target)==2);
    assert(near(target[0],2) && near(target[1],0));
    const float backward[2]={-1,0};
    assert(drag_path_aim(straight,3,pos,backward,2,0,target)==2);
    assert(near(target[0],2) && near(target[1],0)); /* no forward point: final */
    const DragPathPoint bend[]={{{3,0,0},0},{{3,4,0},1}};
    assert(drag_path_aim(bend,2,pos,forward,6,4.99f,target)==1);
    assert(near(target[0],3) && near(target[1],2.f/3.f)); /* 4 + 7*(3+4-5) */
    assert(drag_path_aim(bend,2,pos,forward,6,5.f,target)==1);
    assert(near(target[0],3) && near(target[1],2)); /* 4 + (3+4-5) */
    DragPathPoint accepted[20]={{{2,0,20},1},{{4,0,-20},2}};
    DragPathPoint next={{2.999f,0,100},3};
    assert(drag_path_accept(NULL,0,pos,&next));
    assert(!drag_path_accept(accepted,1,pos,&next)); /* below one metre */
    next.xyz[0]=3;assert(drag_path_accept(accepted,1,pos,&next));
    next.xyz[0]=1;assert(!drag_path_accept(accepted,1,pos,&next));
    next.xyz[0]=2;next.xyz[1]=1;assert(drag_path_accept(accepted,1,pos,&next));
    next.xyz[0]=-17.999f;next.xyz[1]=0;
    assert(!drag_path_accept(accepted,1,pos,&next));
    next.xyz[0]=-18;assert(drag_path_accept(accepted,1,pos,&next));
    next.xyz[0]=3;assert(!drag_path_accept(accepted,2,pos,&next));
    assert(accepted[0].sample==1 && accepted[1].sample==2);
    assert(!drag_path_accept(accepted,20,pos,&next));

    puts("drag path: PASS");return 0;
}

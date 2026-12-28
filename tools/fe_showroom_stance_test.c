#include <stdio.h>
#include <string.h>
#include "fe_showroom_stance.h"
static int near(float a,float b){return fabsf(a-b)<1e-5f;}
int main(void) {
    float verts[]={0,0,-.4f,0,0, 0,0,.4f,0,0, 1,0,0,0,0};
    uint16_t idx[]={0,1,2};
    N2Mesh mesh;memset(&mesh,0,sizeof mesh);mesh.verts=verts;mesh.idx=idx;
    mesh.nverts=3;mesh.nidx=3;mesh.car_mount=N2_MOUNT_WHEEL;mesh.tierid=42;
    N2Scene scene;memset(&scene,0,sizeof scene);scene.meshes=&mesh;scene.count=1;
    float in[4][16]={{0}},out[4][16],ride=0;
    for(int k=0;k<4;k++){in[k][0]=in[k][5]=in[k][10]=in[k][15]=1;in[k][14]=.05f*k;}
    int ok=fe_showroom_seat_wheels(&scene,0,0,(const float (*)[16])in,out,&ride);
    ok=ok && near(ride,.4f);
    for(int k=0;k<4;k++)ok=ok && near(out[k][14],.05f*k) && near(in[k][14],.05f*k);
    /* A front wheel turns about its own hub, on either side of the car. */
    for(int side=-1;side<=1;side+=2)for(int turn=-1;turn<=1;turn++) {
        float wheel[16]={2*side,0,0,0, 0,3*side,0,0, 0,0,4,0,
                         1.3f,.8f*side,.42f,1},steered[16];
        float cosine=turn?.866025404f:1, sine=.5f*turn;
        fe_showroom_steer_wheel(wheel,turn*.523598776f,steered);
        ok=ok && near(steered[0],2*side*cosine) && near(steered[1],2*side*sine);
        ok=ok && near(steered[4],-3*side*sine) && near(steered[5],3*side*cosine);
        ok=ok && near(steered[10],4);
        for(int i=12;i<16;i++)ok=ok && near(steered[i],wheel[i]);
    }
    mesh.car_mount=N2_MOUNT_BODY;
    ok=ok && fe_showroom_seat_wheels(&scene,-1,1,(const float (*)[16])in,out,&ride);
    ok=ok && !fe_showroom_seat_wheels(&scene,0,0,(const float (*)[16])in,out,&ride);
    mesh.car_mount=N2_MOUNT_WHEEL;
    idx[0]=9;ok=ok && !fe_showroom_seat_wheels(&scene,0,0,(const float (*)[16])in,out,&ride);idx[0]=0;
    in[2][10]=NAN;ok=ok && !fe_showroom_seat_wheels(&scene,0,0,(const float (*)[16])in,out,&ride);
    if(ok)puts("fe_showroom_stance_test: steering, shared lift and invalid geometry PASS");
    else fprintf(stderr,"fe_showroom_stance_test: FAIL\n");
    return ok?0:1;
}

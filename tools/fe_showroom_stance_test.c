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
    for(int k=0;k<4;k++)ok=ok && near(ride+out[k][14]-.4f,0) && near(in[k][14],.05f*k);
    mesh.car_mount=N2_MOUNT_BODY;
    ok=ok && fe_showroom_seat_wheels(&scene,-1,1,(const float (*)[16])in,out,&ride);
    ok=ok && !fe_showroom_seat_wheels(&scene,0,0,(const float (*)[16])in,out,&ride);
    mesh.car_mount=N2_MOUNT_WHEEL;
    idx[0]=9;ok=ok && !fe_showroom_seat_wheels(&scene,0,0,(const float (*)[16])in,out,&ride);idx[0]=0;
    in[2][10]=NAN;ok=ok && !fe_showroom_seat_wheels(&scene,0,0,(const float (*)[16])in,out,&ride);
    if(ok)puts("fe_showroom_stance_test: level contact and invalid geometry PASS");
    else fprintf(stderr,"fe_showroom_stance_test: FAIL\n");
    return ok?0:1;
}

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fe_showroom_env.h"

static void wr32(unsigned char *p,uint32_t v) {
    p[0]=(unsigned char)v;p[1]=(unsigned char)(v>>8);
    p[2]=(unsigned char)(v>>16);p[3]=(unsigned char)(v>>24);
}
static int check(int condition,const char *what) {
    if(!condition)fprintf(stderr,"FAIL: %s\n",what);
    return condition;
}
int main(void) {
    enum { RECORD=124, HEADER=6*RECORD, FACE=16, TOTAL=HEADER+6*FACE };
    static const char *const names[]={"XPOS","XNEG","YPOS","YNEG","ZPOS","ZNEG"};
    static const uint32_t keys[]={0x001f87a9u,0x001f7dd1u,0x0020140au,
                                  0x00200a32u,0x0020a06bu,0x00209693u};
    unsigned char bytes[TOTAL];memset(bytes,0,sizeof bytes);
    for(int i=0;i<6;i++) {
        unsigned char *p=bytes+i*RECORD;memcpy(p,names[i],5);
        wr32(p+0x18,keys[i]);wr32(p+0x24,(uint32_t)(i*FACE));wr32(p+0x2c,FACE);
        p[0x38]=2;p[0x3a]=2;p[0x3e]=0x20;
        for(int j=0;j<FACE;j++)bytes[HEADER+i*FACE+j]=(unsigned char)(i*20+j);
    }
    N2TpkBlk block={0,HEADER,HEADER};N2Tpk tpk={&block,1};FeShowroomEnvFaces faces;
    int ok=check(fe_showroom_env_faces(bytes,TOTAL,tpk,&faces),"six valid faces");
    ok&=check(faces.side==2 && faces.bgra[5]==bytes+HEADER+5*FACE,"face order and size");
    unsigned char rgba[4];fe_showroom_env_rgba(rgba,bytes+HEADER,1);
    ok&=check(rgba[0]==2 && rgba[1]==1 && rgba[2]==0 && rgba[3]==3,"BGRA to RGBA");
    ok&=check(!fe_showroom_env_faces(bytes,TOTAL-1,tpk,&faces),"truncated face");
    bytes[0x3e]=0x22;ok&=check(!fe_showroom_env_faces(bytes,TOTAL,tpk,&faces),"wrong format");bytes[0x3e]=0x20;
    bytes[RECORD+0x38]=3;ok&=check(!fe_showroom_env_faces(bytes,TOTAL,tpk,&faces),"mismatched dimension");bytes[RECORD+0x38]=2;
    unsigned char saved[RECORD];memcpy(saved,bytes+RECORD,RECORD);memcpy(bytes+RECORD,bytes,RECORD);
    ok&=check(!fe_showroom_env_faces(bytes,TOTAL,tpk,&faces),"duplicate face");memcpy(bytes+RECORD,saved,RECORD);
    block.hsize=TOTAL+1;ok&=check(!fe_showroom_env_faces(bytes,TOTAL,tpk,&faces),"header outside file");block.hsize=HEADER;
    wr32(bytes+0x24,UINT32_MAX);ok&=check(!fe_showroom_env_faces(bytes,TOTAL,tpk,&faces),"offset overflow");
    if(ok)puts("fe_showroom_env_test: 9 checks, 0 failures");
    return ok?0:1;
}

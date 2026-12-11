/* Validated base-level faces of the front-end showroom reflection pack. */
#ifndef OPENUG2_FE_SHOWROOM_ENV_H
#define OPENUG2_FE_SHOWROOM_ENV_H
#include "nfsu2.h"
#include <string.h>

typedef struct FeShowroomEnvFaces {
    const unsigned char *bgra[6]; /* +X, -X, +Y, -Y, +Z, -Z */
    int side;
} FeShowroomEnvFaces;

/* This pack uses six square BGRA8 0x20 records, each with a mip tail. Keep
 * pointers into the caller-owned bytes only after every face has validated. */
static int fe_showroom_env_faces(const unsigned char *data,long len,N2Tpk tpk,
                                  FeShowroomEnvFaces *out) {
    static const char *const names[6]={"XPOS","XNEG","YPOS","YNEG","ZPOS","ZNEG"};
    static const uint32_t keys[6]={0x001f87a9u,0x001f7dd1u,0x0020140au,
                                    0x00200a32u,0x0020a06bu,0x00209693u};
    FeShowroomEnvFaces found={{0},0};
    if(!data || len<=0 || !out || tpk.nblk<0 || (tpk.nblk && !tpk.blk))return 0;
    memset(out,0,sizeof *out);
    for(int b=0;b<tpk.nblk;b++) {
        long start=tpk.blk[b].hbeg,size=tpk.blk[b].hsize,base=tpk.blk[b].dbase;
        if(start<0 || size<0 || start>len || size>len-start || base<0 || base>len)return 0;
        long end=start+size;
        for(long i=start;i+0x40<end;i++)for(int f=0;f<6;f++) {
            if(memcmp(data+i,names[f],5) || n2_u32(data+i+0x18)!=keys[f])continue;
            if(found.bgra[f] || data[i+0x3e]!=0x20)return 0;
            int w=data[i+0x38]|data[i+0x39]<<8;
            int h=data[i+0x3a]|data[i+0x3b]<<8;
            uint32_t off=n2_u32(data+i+0x24),size_bytes=n2_u32(data+i+0x2c);
            uint64_t bytes=(uint64_t)w*(uint64_t)h*4u;
            if(w<=0 || w>1024 || w!=h || (found.side && w!=found.side) ||
               size_bytes<bytes || (uint64_t)off+bytes>(uint64_t)(len-base))return 0;
            found.side=w;found.bgra[f]=data+base+off;
        }
    }
    for(int f=0;f<6;f++)if(!found.bgra[f])return 0;
    *out=found;return 1;
}

static void fe_showroom_env_rgba(unsigned char *dst,const unsigned char *src,size_t pixels) {
    for(size_t i=0;i<pixels;i++) {
        dst[4*i]=src[4*i+2];dst[4*i+1]=src[4*i+1];
        dst[4*i+2]=src[4*i];dst[4*i+3]=src[4*i+3];
    }
}
#endif

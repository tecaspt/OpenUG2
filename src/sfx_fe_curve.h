#ifndef OPENUG2_SFX_FE_CURVE_H
#define OPENUG2_SFX_FE_CURVE_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>

static inline uint32_t sfx_fe_u32(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
/* The first ABKC graph reference points to a 31-step signed pitch curve. */
static inline int sfx_fe_curve(const unsigned char *data,size_t size,int8_t values[31]) {
    if(!data || size<0x38 || memcmp(data,"ABKC",4))return 0;
    size_t refs=sfx_fe_u32(data+0x34);
    if(refs>size || size-refs<20 || sfx_fe_u32(data+refs)!=4)return 0;
    size_t slot=sfx_fe_u32(data+refs+4);
    if(slot>size || size-slot<4)return 0;
    size_t at=sfx_fe_u32(data+slot);
    if(at>size || size-at<47)return 0;
    const unsigned char *p=data+at;
    if(p[0]!=1 || p[1]!=0 || p[2]!=31 || p[3]!=0 || sfx_fe_u32(p+4)!=0 ||
       sfx_fe_u32(p+8)!=30 || sfx_fe_u32(p+12)!=0x3f800000u)return 0;
    for(int i=0;i<31;i++)values[i]=(int8_t)p[16+i];
    return 1;
}
#endif

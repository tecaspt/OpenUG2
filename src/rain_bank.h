/* Rain uses two loop selectors shared by four player nodes. Only the
 * bank supplies the sounds, voice settings and envelope segments. */
#ifndef OPENUG2_RAIN_BANK_H
#define OPENUG2_RAIN_BANK_H
#include "sfx_selector.h"
#include "sfx_envelope.h"

typedef struct {
    int sample[4]; float sample_gain[4];
    int pitch[4],gain[4],pan[4];
    SfxCurve envelope[2]; int release[2];
} RainBank;

static inline int rain_bank_parse(const SfxBank *bank,RainBank *out) {
    if (!bank || !out || !bank->file || !bank->samples || bank->count<=0) return 0;
    const unsigned char *d=bank->file; size_t n=bank->file_len;
    if (n<0x40 || memcmp(d,"ABKC",4)) return 0;
    size_t m=ops_u32(d+0x1c), sample=ops_u32(d+0x18), refs=ops_u32(d+0x34);
    if (sample>n || n-sample<4 || memcmp(d+sample,"BNKl",4) ||
        m<0x40 || m>sample || sample-m<0x4c || refs<sample+4 || refs>n || n-refs<20 ||
        ops_u32(d+refs)!=4 || ops_u32(d+m)!=36 || d[m+0x24]!=4) return 0;
    size_t t=ops_u32(d+m+0x2c), len=ops_u32(d+m+0x30);
    if (len!=0x33c || ops_u32(d+m+0x34)!=len-16 || t<m+0x4c || t>sample || len>sample-t || sample-t-len<28) return 0;
    size_t list=t+len;
    if (ops_u32(d+list)!=2) return 0;
    int indices[2]; float gains[2];
    for (int i=0;i<2;i++) {
        const unsigned char *row=d+list+4+12*i;
        if (ops_u32(row)!=0xff00 || ops_u32(row+8) || !sfx_selector_sample(bank,row,&indices[i],&gains[i])) return 0;
        const SfxSample *s=&bank->samples[indices[i]];
        if (s->loop_tags!=3 || s->loop_start>s->loop_end || s->loop_end>=s->frames) return 0;
    }
    if (indices[0]==indices[1]) return 0;
    RainBank v={0};
    if (!sfx_curve_parse(d+t+0x7c,0x44,&v.envelope[0],&v.release[0]) ||
        !sfx_curve_parse(d+t+0x100,0x6c,&v.envelope[1],&v.release[1]) ||
        v.release[0]<0 || v.release[1]<0) return 0;
    /* A type 36 player starts with a selector and a gate, followed by
     * three pairs of adjacent parameter values. Pan is signed 16-bit. */
    const unsigned offsets[4]={0x188,0x1d4,0x2a0,0x2ec};
    for (int i=0;i<4;i++) {
        size_t node=t+offsets[i]; unsigned selector=i<2?1:0;
        if (ops_u32(d+m+0x3c+4*i)!=offsets[i] || offsets[i]+0x40>len-16 ||
            ops_u32(d+refs+4+4*i)!=node+4 || ops_u32(d+node+4)!=list ||
            ops_u32(d+node+0x14)!=selector || ops_u32(d+node+0x18)!=1) return 0;
        v.sample[i]=indices[selector]; v.sample_gain[i]=gains[selector];
        int *dest[3]={&v.pitch[i],&v.gain[i],&v.pan[i]};
        for (int j=0;j<3;j++) {
            size_t p=node+0x1c+12*j; unsigned lo=ops_u32(d+p+4),hi=ops_u32(d+p+8);
            if (ops_u32(d+p)!=(unsigned)(j ? j+1 : 0) || lo==UINT32_MAX || hi!=lo+1 ||
                (j==0 && (hi<1 || hi>16384)) || (j==1 && (hi<1 || hi>32767)) ||
                (j==2 && hi>65535)) return 0;
            *dest[j]=j==2 && hi>=32768 ? (int)hi-65536 : (int)hi;
        }
    }
    *out=v; return 1;
}
#endif

/* Dry driving wind graph from the installed wind bank. */
#ifndef OPENUG2_WIND_BANK_H
#define OPENUG2_WIND_BANK_H
#include "sfx_bank.h"
#include "traffic_sound.h"
#include <math.h>
#include <string.h>

/* 0x46000a, 0x473a10. Reverse travel counts, and the top end deliberately
 * distinguishes 40 m/s from a speed above 40. */
typedef struct { int gain_q15, speed; float weather; } WindSpeed;
static inline WindSpeed wind_speed(float mps) {
    double v=isfinite(mps)?fabs((double)mps):0;
    double q=(v>40?39.95:(v<2?2:v))/40;
    double mph=v*2.237;
    return (WindSpeed){(int)(32767*q),(int)(1040*q),(float)(1-.75*fmin(1,mph/70))};
}

typedef struct { int low, count; } WindRange;
typedef struct {
    int sample[3], band[2][3];
    float sample_gain[3], trim[3];
    int pitch_trim[3], pitch_start, pitch_step;
    unsigned ramp_ms, pitch_period_ms, pitch_ramp_ms, pan_period_ms, long_period_ms;
    int pan_offset[2], pan_width;
    WindRange volume[2], duration[2], pan;
    TrsCurve gain[3], pitch, wander, pan_time;
    int gate;    /* lowest Q15 level that starts a voice */
} WindBank;

static inline int wind_bank_range(const unsigned char *p, int min, int max, WindRange *range) {
    int low=(int32_t)ops_u32(p), count=(int32_t)ops_u32(p+4);
    if (low<min || low>max || count<1 || count>max-low+1) return 0;
    *range=(WindRange){low,count};
    return 1;
}

static inline int wind_bank_header(const SfxBank *bank, size_t *first, size_t *list) {
    if (!bank || !bank->file || !bank->samples || bank->count <= 0) return 0;
    const unsigned char *d=bank->file; size_t n=bank->file_len;
    if (n<0x40 || memcmp(d,"ABKC",4)) return 0;
    size_t module=ops_u32(d+0x1c), refs=ops_u32(d+0x34);
    if (module>n || n-module<0x54 || ops_u32(d+module)!=9 || d[module+0x24]!=6 ||
        refs>n || n-refs<4+33*4 || ops_u32(d+refs)!=33) return 0;
    *first=module; *list=refs;
    return 1;
}

/* Both modules select recordings through the bank's four-entry list. */
static inline int wind_bank_sample(const SfxBank *bank, size_t node, int *index, float *gain) {
    const unsigned char *d=bank->file; size_t n=bank->file_len;
    if (node>n || n-node<0x1c) return 0;
    size_t list=ops_u32(d+node+4);
    unsigned selector=ops_u32(d+node+0x14);
    if (list>n || n-list<4+4*12 || ops_u32(d+list)!=4 || selector>=4) return 0;
    const unsigned char *entry=d+list+4+12*selector;
    unsigned id=ops_u32(entry+4);
    if (ops_u32(entry)!=0xff00 || ops_u32(entry+8) || !id || id>(unsigned)bank->count) return 0;
    const SfxSample *sample=&bank->samples[id-1];
    if (!sample->decodable || sample->channels!=1 || !sample->frames || !sample->rate || sample->sample_volume>127) return 0;
    *index=(int)id-1; *gain=sample->sample_volume/127.f;
    return 1;
}

/* The six nodes select each of the three recordings once per side. */
static inline int wind_bank_parse(const SfxBank *bank, WindBank *out) {
    size_t module,refs;
    if (!out || !wind_bank_header(bank,&module,&refs)) return 0;
    const unsigned char *d=bank->file; size_t n=bank->file_len;
    size_t t=ops_u32(d+module+0x2c);
    if (t>n || n-t<0x4c0) return 0;
    WindBank result={0}; unsigned seen[2]={0,0};
    for (int i=0;i<6;i++) {
        size_t off=ops_u32(d+module+0x3c+4*i);
        if (off>n-t || n-t-off<0x1c) return 0;
        size_t node=t+off;
        unsigned selector=ops_u32(d+node+0x14);
        if (selector>=3 || (seen[i/3] & (1u<<selector))) return 0;
        seen[i/3] |= 1u<<selector;
        result.band[i/3][i%3]=(int)selector;
        int index; float gain;
        if (!wind_bank_sample(bank,node,&index,&gain)) return 0;
        if (i<3) { result.sample[selector]=index; result.sample_gain[selector]=gain; }
        else if (result.sample[selector]!=index) return 0;
    }
    if (seen[0]!=7 || seen[1]!=7 || result.sample[0]==result.sample[1] ||
        result.sample[1]==result.sample[2] || result.sample[2]==result.sample[0]) return 0;
    const unsigned offsets[3]={0x84,0xb0,0xc0};
    for (unsigned i=0;i<3;i++)
        if (!trs_bank_curve(d,n,refs,i,t+offsets[i],0,32767,&result.gain[i])) return 0;
    if (!trs_bank_curve(d,n,refs,3,t+0x148,-16384,16384,&result.wander) ||
        !trs_bank_curve(d,n,refs,6,t+0x28c,1,16384,&result.pitch) ||
        !trs_bank_curve(d,n,refs,11,t+0x370,1,60000,&result.pan_time)) return 0;
    result.pitch_start=(int32_t)ops_u32(d+t+0x138);
    result.pitch_step=(int8_t)d[t+0x13c];
    if (ops_u32(d+t+0x130)!=0 || ops_u32(d+t+0x134)!=(unsigned)result.wander.count-1 ||
        (result.pitch_step!=-1 && result.pitch_step!=1) ||
        result.wander.lo!=0 || result.wander.hi!=result.wander.count-1 ||
        result.pitch_start<0 || result.pitch_start>=result.wander.count) return 0;
    const unsigned gate_slot[6]={0x26c,0x27c,0x2fc,0x30c,0x33c,0x360};
    for (unsigned i=0;i<6;i++) {
        TrsCurve curve;
        if (!trs_bank_curve(d,n,refs,i+(i<2?4:5),t+gate_slot[i],0,1,&curve)) return 0;
        int gate=trs_bank_gate(&curve);
        if (!gate || (i && gate!=result.gate)) return 0;
        result.gate=gate;
    }
    const unsigned factor[2]={0x31c,0x2c8};
    for (int i=0;i<2;i++) {
        uint32_t bits=ops_u32(d+t+factor[i]); float f; memcpy(&f,&bits,4);
        int32_t level=(int32_t)ops_u32(d+t+factor[i]+4);
        if (!(f>=0) || level<0) return 0;
        result.trim[i]=f*(float)level;
        if (!isfinite(result.trim[i]) || result.trim[i]<0 || result.trim[i]>1) return 0;
    }
    result.trim[2]=1;
    for (int i=0;i<3;i++) {
        result.pitch_trim[i]=(int32_t)ops_u32(d+t+0x2c4-8*i);
        if (result.pitch_trim[i]<-16384 || result.pitch_trim[i]>16384) return 0;
    }
    result.ramp_ms=ops_u32(d+t+0xa4);
    if (!result.ramp_ms || result.ramp_ms>60000 ||
        ops_u32(d+t+0xe0)!=result.ramp_ms || ops_u32(d+t+0xfc)!=result.ramp_ms) return 0;
    result.pitch_period_ms=ops_u32(d+t+0x110);
    result.pitch_ramp_ms=ops_u32(d+t+0x168);
    result.pan_period_ms=ops_u32(d+t+0x388);
    result.long_period_ms=ops_u32(d+t+0x17c);
    if (!result.pitch_period_ms || result.pitch_period_ms>60000 ||
        !result.pitch_ramp_ms || result.pitch_ramp_ms>60000 ||
        !result.pan_period_ms || result.pan_period_ms>60000 ||
        !result.long_period_ms || result.long_period_ms>60000) return 0;
    /* The first triplet uses the slower volume clock and the second host input. */
    if (!wind_bank_range(d+t+0x1c4,0,32767,&result.volume[0]) ||
        !wind_bank_range(d+t+0x1b4,0,32767,&result.volume[1]) ||
        !wind_bank_range(d+t+0x200,1,60000,&result.duration[0]) ||
        !wind_bank_range(d+t+0x1d4,1,60000,&result.duration[1]) ||
        !wind_bank_range(d+t+0x3a8,-60000,60000,&result.pan)) return 0;
    result.pan_width=(int32_t)ops_u32(d+t+0x64);
    if (result.pan_width<0 || result.pan_width>65535/1040) return 0;
    for (int i=0;i<2;i++) {
        int offset=(int32_t)ops_u32(d+t+(i?0x4bc:0x3c0));
        if (offset<0 || offset>60000) return 0;
        result.pan_offset[i]=offset;
        for (int j=0;j<result.pan_time.count;j++)
            if (offset+result.pan.low+result.pan_time.value[j]<1) return 0;
    }
    *out=result; return 1;
}
#endif

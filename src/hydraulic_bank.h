/* Checked metadata for the installed hydraulic sound bank. */
#ifndef OPENUG2_HYDRAULIC_BANK_H
#define OPENUG2_HYDRAULIC_BANK_H
#include "sfx_selector.h"
#include "sfx_envelope.h"
#include "traffic_sound.h"

typedef struct {
    int sample[7];
    float sample_gain[7];
    TrsCurve pitch;
    int gate;
    SfxCurve envelope[5];
    int release[5];
} HydraulicBank;
static inline int hydraulic_bank_parse(const SfxBank *bank,HydraulicBank *out) {
    if (!bank || !out || !bank->file || !bank->samples || bank->count<=0) return 0;
    const unsigned char *d=bank->file; size_t n=bank->file_len;
    if (n<0x40 || memcmp(d,"ABKC",4)) return 0;
    size_t module=ops_u32(d+0x1c), refs=ops_u32(d+0x34), sample=ops_u32(d+0x18);
    if (sample>n || n-sample<4 || memcmp(d+sample,"BNKl",4) ||
        module<0x40 || module>sample || sample-module<0x88 ||
        refs<sample+4 || refs>n || n-refs<32 || ops_u32(d+refs)!=7) return 0;
    size_t second=module+0x48;
    if (ops_u32(d+module)!=34 || d[module+0x24]!=3 ||
        ops_u32(d+second)!=35 || d[second+0x24]!=1) return 0;
    size_t base[2]={ops_u32(d+module+0x2c),ops_u32(d+second+0x2c)};
    size_t len[2]={ops_u32(d+module+0x30),ops_u32(d+second+0x30)};
    size_t tail[2]={ops_u32(d+module+0x34),ops_u32(d+second+0x34)};
    for (int i=0;i<2;i++)
        if (base[i]>sample || len[i]>sample-base[i] || len[i]<16 || tail[i]!=len[i]-16) return 0;
    if (base[0]<second+0x40 || base[0]+len[0]>base[1]) return 0;
    /* Bind the three corner players and the separate bounce player to
     * the same selector list. The middle corner player can switch loops. */
    const unsigned offsets[4]={0xc4,0x3dc,0x438,0x94}, selectors[4]={2,0,1,6};
    const unsigned ref[4]={1,3,4,6}; size_t list=0;
    for (int i=0;i<4;i++) {
        size_t m=i==3?second:module, which=i==3?1:0, off=ops_u32(d+m+0x3c+4*(i==3?0:i));
        if (off!=offsets[i] || off>tail[which] || tail[which]-off<0x40) return 0;
        size_t node=base[which]+off;
        if (ops_u32(d+refs+4+4*ref[i])!=node+4 || ops_u32(d+node+0x14)!=selectors[i]) return 0;
        size_t current=ops_u32(d+node+4);
        if (!i) list=current; else if (current!=list) return 0;
    }
    if (list<base[1]+len[1] || list>sample || sample-list<4+7*12 || ops_u32(d+list)!=7) return 0;
    HydraulicBank result={0};
    for (int i=0;i<7;i++) {
        const unsigned char *row=d+list+4+12*i;
        if (ops_u32(row)!=0xff00 || ops_u32(row+8) || !sfx_selector_sample(bank,row,&result.sample[i],&result.sample_gain[i])) return 0;
        const SfxSample *s=&bank->samples[result.sample[i]];
        if (i==0 || i==3) {
            if(s->loop_tags!=3 || s->loop_start!=0 || s->loop_end!=s->frames-1) return 0;
        } else if ((i==1 || i==2 || i==6) && s->loop_tags) return 0;
    }
    /* A signed pitch offset is added to Q12 unity. Both modules use the
     * same curve. Only the corner module has a gate for the loop. */
    if (!trs_bank_curve(d,n,refs,0,base[0]+0x94,-4095,4096,&result.pitch) ||
        result.pitch.lo!=0 || result.pitch.hi!=30 || ops_u32(d+refs+4+5*4)!=base[1]+0x64 ||
        ops_u32(d+base[1]+0x64)!=ops_u32(d+base[0]+0x94)) return 0;
    TrsCurve gate;
    if (!trs_bank_curve(d,n,refs,2,base[0]+0x144,0,1,&gate) || !(result.gate=trs_bank_gate_end(&gate,32768))) return 0;
    size_t a=ops_u32(d+base[0]+0x94),b=ops_u32(d+base[0]+0x144);
    if (a<list+4+7*12 || a>sample || b<list+4+7*12 || b>sample) return 0;
    size_t pa=16+(size_t)result.pitch.count*d[a],pb=16+(size_t)gate.count*d[b];
    if (pa>sample-a || pb>sample-b || (a<b+pb && b<a+pa)) return 0;
    /* Pitch and level generators are fixed-trigger records. End each
     * read at the following generator or the selectable loop player. */
    const unsigned edge[6]={0x1a8,0x1ec,0x26c,0x2b0,0x33c,0x3dc};
    for (int i=0;i<5;i++)
        if (!sfx_curve_parse(d+base[0]+edge[i],edge[i+1]-edge[i],
                             &result.envelope[i],&result.release[i])) return 0;
    *out=result; return 1;
}
#endif

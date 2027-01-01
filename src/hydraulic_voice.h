/* Checked authored controls for the hydraulic sound graph. */
#ifndef OPENUG2_HYDRAULIC_VOICE_H
#define OPENUG2_HYDRAULIC_VOICE_H
#include "hydraulic_bank.h"

typedef struct { int trim; float scale; } HydGain;
typedef struct { int base, cap; } HydPitch;
typedef struct {
    int period[3], amplitude[3];
    int ramp_ms, ramp_step, ramp_target;
    float ramp_scale;
    HydGain start, stop[2], loop[2], bounce;
    HydPitch start_pitch, stop_pitch, bounce_pitch;
    int loop_pitch[2];
} HydraulicVoice;

static inline int hydraulic_voice_gain(const unsigned char *p, float scale, HydGain *g) {
    float f=sfx_curve_float(p); unsigned v=ops_u32(p+4);
    if (f!=scale || v>32767) return 0;
    g->scale=f; g->trim=(int)v; return 1;
}
static inline int hydraulic_voice_pitch(const unsigned char *p, HydPitch *v) {
    unsigned cap=ops_u32(p), base=ops_u32(p+8);
    if (!base || base>32767 || !cap || cap>32767 || base>cap) return 0;
    v->base=(int)base; v->cap=(int)cap; return 1;
}
static inline int hydraulic_voice_parse(const SfxBank *bank, HydraulicVoice *out) {
    HydraulicBank checked;
    if (!out || !hydraulic_bank_parse(bank,&checked)) return 0;
    const unsigned char *d=bank->file;
    size_t module=ops_u32(d+0x1c), second=module+0x48;
    size_t base=ops_u32(d+module+0x2c), bounce=ops_u32(d+second+0x2c);
    size_t len=ops_u32(d+module+0x30), blen=ops_u32(d+second+0x30);
    if (len<0x444 || blen<0xb0) return 0;
    const unsigned char *p=d+base, *q=d+bounce;
    if (ops_u32(p+0x64)!=1 || ops_u32(p+0xdc)!=1 || ops_u32(q+0xac)!=1 ||
        ops_u32(p+0x11c)!=0 || ops_u32(p+0x84)!=0 || ops_u32(p+0x88)!=31 ||
        ops_u32(q+0x54)!=0 || ops_u32(q+0x58)!=31 ||
        ops_u32(p+0x30c)!=1 || ops_u32(p+0x310)!=2) return 0;
    /* The three oscillator nodes store their mode and initial phase.
     * The third period is modulated by the second oscillator. */
    const unsigned osc[3]={0x154,0x164,0x17c};
    for (int i=0;i<3;i++)
        if (p[osc[i]]!=0 || sfx_curve_float(p+osc[i]+4)!=0.0f) return 0;
    HydraulicVoice v={0};
    const float normal=1.0f/32767.0f, squared=1.0f/(32767.0f*32767.0f);
    if (!hydraulic_voice_gain(p+0x6c,normal,&v.start) ||
        !hydraulic_voice_gain(p+0x78,normal,&v.stop[0]) ||
        !hydraulic_voice_gain(p+0x41c,normal,&v.stop[1]) ||
        !hydraulic_voice_gain(p+0x23c,squared,&v.loop[0]) ||
        !hydraulic_voice_gain(p+0x18c,normal,&v.loop[1]) ||
        !hydraulic_voice_gain(q+0x88,normal,&v.bounce) ||
        !hydraulic_voice_pitch(p+0xb8,&v.start_pitch) ||
        !hydraulic_voice_pitch(p+0xa8,&v.stop_pitch) ||
        !hydraulic_voice_pitch(q+0x78,&v.bounce_pitch)) return 0;
    unsigned lp0=ops_u32(p+0x3c8), lp1=ops_u32(p+0x334);
    if (!lp0 || lp0>32767 || !lp1 || lp1>32767) return 0;
    v.loop_pitch[0]=(int)lp0; v.loop_pitch[1]=(int)lp1;
    const unsigned po[3]={0x15c,0x16c,0x174}, ao[3]={0x160,0x170,0x188};
    for (int i=0;i<3;i++) {
        unsigned period=ops_u32(p+po[i]), amp=ops_u32(p+ao[i]);
        if (!period || period>60000 || amp>32767) return 0;
        v.period[i]=(int)period; v.amplitude[i]=(int)amp;
    }
    if (v.period[2]<=v.amplitude[1]) return 0;
    unsigned ms=ops_u32(p+0x12c), step=ops_u32(p+0x130), target=ops_u32(p+0x118);
    v.ramp_scale=sfx_curve_float(p+0x138);
    if (!ms || ms>60000 || !step || step>32767 || !target || target>32767 || v.ramp_scale!=normal) return 0;
    v.ramp_ms=(int)ms; v.ramp_step=(int)step; v.ramp_target=(int)target;
    *out=v; return 1;
}
#endif

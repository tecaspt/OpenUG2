/* Controls used once the four player nodes are running. The gain
 * input drives a shared pitch shift before each side's oscillation. */
#ifndef OPENUG2_RAIN_VOICE_H
#define OPENUG2_RAIN_VOICE_H
#include "rain_bank.h"

typedef struct {
    RainBank bank;
    int period[2],width[2],pitch,offset,rise,pan,cabin,tail_ms;
    float scale;
} RainVoice;

/* Fill only the live parameters and preserve the parsed bank. */
static inline int rain_voice_template(const unsigned char *t,size_t n,RainVoice *out) {
    if(!t || !out || n<0x288) return 0;
    unsigned p0=ops_u32(t+0x280),p1=ops_u32(t+0x21c);
    unsigned w0=ops_u32(t+0x284),w1=ops_u32(t+0x220),pitch=ops_u32(t+0x238);
    uint32_t raw=ops_u32(t+0xdc);
    int64_t offset=raw<=INT32_MAX ? (int64_t)raw : (int64_t)raw-4294967296LL;
    unsigned rise=ops_u32(t+0x22c),pan=ops_u32(t+0x64),neg=ops_u32(t+0x6c);
    unsigned cabin=ops_u32(t+0x184),tail=ops_u32(t+0x268);
    float scale=sfx_curve_float(t+0x224);
    if(!p0 || p0>60000 || !p1 || p1>60000 || w0>32767 || w1>32767 ||
       !pitch || pitch>16384 || rise>32767 || pan>32767 || neg!=((65536u-pan)&65535u) ||
       !cabin || cabin>32767 || !tail || tail>60000 || !isfinite(scale) || scale!=1.f/cabin) return 0;
    /* Each oscillator applies to just one voice. Check both endpoints
     * even if a particular mix profile never reaches full level. */
    int64_t high=(int64_t)ceil(32767.*scale*rise);
    if(pitch<=w0 || (int64_t)pitch+w0+high>16384 ||
       (int64_t)pitch+offset<=w1 || (int64_t)pitch+offset+w1+high>16384) return 0;
    out->period[0]=(int)p0; out->period[1]=(int)p1;
    out->width[0]=(int)w0; out->width[1]=(int)w1;
    out->pitch=(int)pitch; out->offset=(int)offset; out->rise=(int)rise;
    out->pan=(int)pan; out->cabin=(int)cabin; out->tail_ms=(int)tail; out->scale=scale;
    return 1;
}

static inline int rain_voice_parse(const SfxBank *bank,RainVoice *out) {
    if(!out) return 0;
    RainVoice v={0};
    if(!rain_bank_parse(bank,&v.bank)) return 0;
    for(int i=0;i<2;i++) {
        const SfxCurve *c=&v.bank.envelope[i];
        if(c->initial>32767) return 0;
        for(int j=0;j<c->count;j++) if(c->segment[j].target>32767) return 0;
    }
    const unsigned char *d=bank->file;
    size_t m=ops_u32(d+0x1c),t=ops_u32(d+m+0x2c),len=ops_u32(d+m+0x30);
    if(!rain_voice_template(d+t,len,&v)) return 0;
    *out=v; return 1;
}
#endif

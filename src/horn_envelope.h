/* Checked metadata for the four traffic horn envelope generators. */
#ifndef OPENUG2_HORN_ENVELOPE_H
#define OPENUG2_HORN_ENVELOPE_H
#include "sfx_bank.h"
#include "traffic_sound.h"
#include "mix_math.h"
#include "sfx_envelope.h"
#include <math.h>
#include <stdint.h>
#include <string.h>

#define HORN_SEGMENTS_MAX SFX_SEGMENTS_MAX
typedef SfxSegment HornSegment;
typedef SfxCurve HornCurve;
typedef struct { HornCurve curve[4]; int gate; } HornEnvelopes;

/* The records are relative to the module template. Resolve only the
 * four constant-trigger gain generators used by the horn selector. */
static inline int horn_envelopes_parse(const SfxBank *bank,HornEnvelopes *out) {
    if (!bank || !out || !bank->file) return 0;
    const unsigned char *d=bank->file; size_t n=bank->file_len;
    if (n<0x40 || memcmp(d,"ABKC",4)) return 0;
    size_t module=ops_u32(d+0x1c), end=ops_u32(d+0x18);
    if (module>n || n-module<0x40 || ops_u32(d+module)!=7 || d[module+0x24]!=1 ||
        end>n || n-end<4 || memcmp(d+end,"BNKl",4)) return 0;
    size_t base=ops_u32(d+module+0x2c);
    if (base<module+0x40 || base>end || end-base<0x4b0 || ops_u32(d+module+0x3c)!=0x4b0) return 0;
    static const unsigned offset[4]={0xa0,0x154,0x210,0x388};
    static const unsigned limit[4]={0x154,0x1c8,0x2b4,0x3ec};
    HornEnvelopes result={0};
    size_t refs=ops_u32(d+0x34);
    TrsCurve gate;
    if (refs>n || n-refs<12 || ops_u32(d+refs)!=2 ||
        ops_u32(d+base+0x2d0)!=3 || ops_u32(d+base+0x3ec)!=4 ||
        !trs_bank_curve(d,n,refs,0,base+0x430,0,1,&gate)) return 0;
    /* Relocation records live at the file end. The curve itself must
     * fit between the player section and the start of the sample bank. */
    size_t pos=ops_u32(d+base+0x430);
    if (pos<base+0x4b0 || pos>end || end-pos<16+(size_t)gate.count*d[pos]) return 0;
    result.gate=trs_bank_gate(&gate);
    if (!result.gate) return 0;
    for (int i=0;i<4;i++) {
        size_t stop=limit[i];
        size_t at=offset[i];
        if (at>stop || stop>end-base || stop-at<0x1c) return 0;
        int release;
        if (!sfx_curve_parse(d+base+at,stop-at,&result.curve[i],&release) || release!=-1) return 0;
    }
    *out=result; return 1;
}

enum { HORN_GRAPH_MS=SFX_GRAPH_MS };
typedef SfxEnvelope HornEnvelopeState;

/* Keep the horn's final hold even for a finite synthetic curve. */
static inline int horn_curve_tick(HornEnvelopeState *s,const HornCurve *c) {
    if (!s || !c || c->count<1 || c->count>HORN_SEGMENTS_MAX) return 0;
    sfx_curve_tick(s,c);
    return (int)lroundf(s->value);
}

/* The bank draws once per horn. One of the three outcomes squares
 * the host level. The other two use the selected four-way envelope. */
static inline int horn_node_gain(int level,int pick,int envelope) {
    if (level<=0 || level>32767 || pick<1 || pick>3) return 0;
    if (pick==1) return mix_scale(level,level);
    return envelope>0 && envelope<=65535 ? mix_scale(level,envelope) : 0;
}
#endif

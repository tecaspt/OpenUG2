/* Checked weather-wind bank data, without playback state. */
#ifndef OPENUG2_WIND_WEATHER_H
#define OPENUG2_WIND_WEATHER_H
#include "wind_bank.h"

typedef struct {
    int sample[4]; float sample_gain[4];
    int gate, pan_base, pan_limit, pan_turn, pitch_add;
    int sine_ms, sine_width, triangle_ms, triangle_width;
    int pulse_ms[2], pitch_ramp_ms[2], pitch_start[2], pitch_steps[2], pitch_step[2];
    WindRange volume, duration;
    TrsCurve pitch, wander[2], primary, secondary;
} WindWeather;

static inline int wind_weather_parse(const SfxBank *bank, WindWeather *out) {
    size_t first,refs;
    if (!out || !wind_bank_header(bank,&first,&refs)) return 0;
    const unsigned char *d=bank->file; size_t n=bank->file_len;
    size_t module=first+0x54;
    if (module>n || n-module<0x4c || ops_u32(d+module)!=25 || d[module+0x24]!=4) return 0;
    size_t t=ops_u32(d+module+0x2c);
    if (t>n || n-t<0x368) return 0;
    WindWeather w={0};
    for (unsigned i=0;i<4;i++) {
        size_t off=ops_u32(d+module+0x3c+4*i);
        if (off>n-t || n-t-off<0x1c) return 0;
        size_t node=t+off, slot=ops_u32(d+refs+4+4*(26+2*i));
        if (slot!=node+4 || slot>n || n-slot<4) return 0;
        if (off<0x10 || !wind_bank_sample(bank,node,&w.sample[i],&w.sample_gain[i])) return 0;
        size_t gate_slot=ops_u32(d+refs+4+4*(25+2*i));
        if (gate_slot>n || n-gate_slot<4 || gate_slot!=node-0x10) return 0;
        TrsCurve gate;
        if (!trs_bank_curve(d,n,refs,25+2*i,gate_slot,0,1,&gate)) return 0;
        int threshold=trs_bank_gate(&gate);
        if (!threshold || (i && threshold!=w.gate)) return 0;
        w.gate=threshold;
    }
    if (w.sample[0]!=w.sample[1] || w.sample[2]!=w.sample[3] || w.sample[0]==w.sample[2]) return 0;
    if (!trs_bank_curve(d,n,refs,18,t+0x70,1,16384,&w.pitch) ||
        !trs_bank_curve(d,n,refs,22,t+0x1e4,-16384,16384,&w.wander[0]) ||
        !trs_bank_curve(d,n,refs,19,t+0x120,-16384,16384,&w.wander[1]) ||
        !trs_bank_curve(d,n,refs,23,t+0x240,0,32767,&w.primary) ||
        !trs_bank_curve(d,n,refs,24,t+0x290,0,32767,&w.secondary)) return 0;
    w.pan_base=(int32_t)ops_u32(d+t+0x5c); w.pan_limit=(int32_t)ops_u32(d+t+0x54);
    w.pan_turn=(int32_t)ops_u32(d+t+0x94); w.pitch_add=(int32_t)ops_u32(d+t+0x220);
    if (w.pan_base<0 || w.pan_base>65535 || w.pan_limit<0 || w.pan_limit>65535 ||
        w.pan_turn<w.pan_limit || w.pan_turn>65535 || w.pitch_add< -16384 || w.pitch_add>16384) return 0;
    w.sine_ms=(int32_t)ops_u32(d+t+0x68); w.sine_width=(int32_t)ops_u32(d+t+0x6c);
    w.triangle_ms=(int32_t)ops_u32(d+t+0x360); w.triangle_width=(int32_t)ops_u32(d+t+0x364);
    w.pulse_ms[0]=(int32_t)ops_u32(d+t+0xa0);
    int extra=(int32_t)ops_u32(d+t+0xbc);
    if (w.sine_ms<1 || w.sine_ms>60000 || w.triangle_ms<1 || w.triangle_ms>60000 ||
        w.sine_width<0 || w.sine_width>65535 || w.triangle_width<0 || w.triangle_width>32767 ||
        w.pulse_ms[0]<1 || w.pulse_ms[0]>60000 || extra<0 || extra>60000-w.pulse_ms[0]) return 0;
    w.pulse_ms[1]=w.pulse_ms[0]+extra;
    const unsigned ramp[2]={0x204,0x140}, start[2]={0x1d4,0xf0}, max[2]={0x1d0,0xec}, step[2]={0x1d8,0xf4};
    for (int i=0;i<2;i++) {
        w.pitch_ramp_ms[i]=(int32_t)ops_u32(d+t+ramp[i]);
        w.pitch_start[i]=(int32_t)ops_u32(d+t+start[i]);
        int last=(int32_t)ops_u32(d+t+max[i]);
        w.pitch_step[i]=(int8_t)d[t+step[i]];
        if (w.pitch_ramp_ms[i]<1 || w.pitch_ramp_ms[i]>60000 || last<0 || last>=w.wander[i].count ||
            w.wander[i].lo!=0 || w.wander[i].hi!=w.wander[i].count-1 ||
            w.pitch_start[i]<0 || w.pitch_start[i]>last || (w.pitch_step[i]!=1 && w.pitch_step[i]!=-1)) return 0;
        w.pitch_steps[i]=last+1;
    }
    if (!wind_bank_range(d+t+0x230,0,32767,&w.volume) ||
        !wind_bank_range(d+t+0x258,1,60000,&w.duration)) return 0;
    *out=w; return 1;
}
#endif

/* City ambience mix routes from the supplied map. Levels are in hundredths of a dB. */
#ifndef OPENUG2_CITY_AMBIENCE_MIX_H
#define OPENUG2_CITY_AMBIENCE_MIX_H
#include "wind_mix.h"

/* Timed modifiers for the global streams have seven words. Look up
 * the referenced record before inspecting its gate or envelope. */
static inline const unsigned char *scene_mix_record(const unsigned char *d,size_t n,uint32_t ref) {
    unsigned map=(ref>>16)&255,row=ref&255;
    if (map>1 || ((ref>>8)&255)!=0x30) return NULL;
    uint32_t rows; size_t words;
    const unsigned char *p=ops_section(d,n,map,6,&rows,&words);
    if (!p || rows>words/7 || row>=rows) return NULL;
    return p+28*row;
}
static inline int scene_mix_envelope(const unsigned char *q,uint32_t ref,uint32_t secondary,WindZone *zone) {
    uint32_t attack=ops_u32(q+16), release=ops_u32(q+24);
    int amount=(int16_t)(ops_u32(q+4)&65535);
    if (ops_u32(q)!=(0xa0003000u | (ref&0x02ff0000u)) ||
        (ops_u32(q+4)>>16) || ops_u32(q+8)!=secondary || ops_u32(q+20) ||
        amount< -10000 || amount>10000 || !(attack&4095) || !(release&4095) ||
        (attack>>12)>9 || (release>>12)>9) return 0;
    *zone=(WindZone){amount,(int)(attack&4095),(int)(release&4095),(int)(attack>>12),(int)(release>>12)};
    return 1;
}

typedef struct CityAmbienceMix {
    int output, destination[2], master, speed;
    float engine_gain;
    WindZone fade,speech,menu_speech,movie,lift[2];
} CityAmbienceMix;
/* Global output 4 takes two volume controls and six timed modifiers.
 * Their ordinals in the file need not match their trigger lane numbers. */
static inline int city_ambience_mix_parse(const unsigned char *d,size_t n,CityAmbienceMix *out) {
    if (!d || !out || n<0x34) return 0;
    CityAmbienceMix result={0}; float engine,city;
    if (!mix_output_db(d,n,1,0,&engine) || !mix_output_db(d,n,0,4,&city)) return 0;
    result.output=(int)lroundf(city*100.f);
    result.engine_gain=powf(10.f,engine/20.f);
    if (!isfinite(result.engine_gain) || !(result.engine_gain>0)) return 0;
    unsigned voices=0, voice_seen=0;
    const unsigned char *v=mix_voice_list(d,n,0,4,&voices);
    if (!v || voices!=2) return 0;
    for (unsigned i=0;i<voices;i++) {
        uint32_t w=ops_u32(v+4*i); unsigned dest=(w>>16)&15;
        if (dest>1 || (w>>16)!=(0xe000u|dest*0x101u) || (voice_seen & (1u<<dest))) return 0;
        int amount=(int16_t)(w&65535);
        if (amount < -10000 || amount>0) return 0;
        result.destination[dest]=amount; voice_seen|=1u<<dest;
    }
    if (voice_seen!=3) return 0;
    uint32_t count; size_t left;
    const unsigned char *p=ops_section(d,n,0,4,&count,&left); unsigned found=0,mask=0,bus=0;
    for (uint32_t i=0;p && i<count;i++) {
        if (left<3) return 0;
        uint32_t id=ops_u32(p), refs=(id>>16)&255; size_t words=3+refs;
        if (id>>28!=12 || ((id>>8)&255)!=0 || words>left) return 0;
        if ((id&255)==4) {
            if (++found>1 || refs!=9) return 0;
            for (unsigned j=0;j<refs;j++) {
                uint32_t ref=ops_u32(p+12+4*j);
                if (ref==0x30000000) { if (++bus>1) return 0; continue; }
                if ((ref&0xffffff00u)==0x08006000) {
                    if (mask&1 || !wind_mix_modifier(d,n,ref,0x68000003,0,&result.master)) return 0;
                    mask|=1; continue;
                }
                if ((ref&0xffffff00u)==0x08016000) {
                    if (mask&2 || !wind_mix_modifier(d,n,ref,0x68010001,0x60010034,&result.speed)) return 0;
                    mask|=2; continue;
                }
                if ((ref>>24)==0xb2 || (ref>>24)==0xb0) {
                    const unsigned char *q=scene_mix_record(d,n,ref);
                    if (!q) return 0;
                    unsigned map=(ref>>16)&255,bit=0;
                    uint32_t gate=ops_u32(q+12);
                    WindZone *zone=NULL;
                    if(gate==0x40000022) {bit=4;zone=&result.fade;}
                    else if(gate==0x40000011) {bit=8;zone=&result.speech;}
                    else if(gate==0x40000010) {bit=16;zone=&result.menu_speech;}
                    else if(gate==0x6000000f) {bit=32;zone=&result.movie;}
                    else if(gate==0x60010007) {bit=64;zone=&result.lift[0];}
                    else if(gate==0x60010008) {bit=128;zone=&result.lift[1];}
                    else return 0;
                    uint32_t scale=(bit==8 || bit==16)?0x6000000au:0;
                    if ((mask&bit) || map!=(bit>=64) || (ref>>24)!=(bit==32?0xb0u:0xb2u) ||
                        !scene_mix_envelope(q,ref,scale,zone)) return 0;
                    mask|=bit;
                } else return 0;
            }
        }
        p+=4*words;left-=words;
    }
    if (found!=1 || bus!=1 || mask!=255) return 0;
    *out=result; return 1;
}
#endif

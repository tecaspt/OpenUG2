/* Traffic horn mix metadata from the installed map. */
#ifndef OPENUG2_HORN_MIX_H
#define OPENUG2_HORN_MIX_H
#include "traffic_mix.h"

typedef struct HornMix { OpsMix distance; float engine_db, base_db, voice_db; int master; WindZone wind; } HornMix;

/* Map 3 output 2 routes all three patches to a single spatial destination.
 * Keep its wind control separate from the position-dependent horn level. */
static inline int horn_mix_parse(const unsigned char *d,size_t n,HornMix *out) {
    if (!d || !out || n<0x34) return 0;
    HornMix result={0};
    if (!mix_output_db(d,n,1,0,&result.engine_db) || !mix_output_db(d,n,3,2,&result.base_db) ||
        !ops_output_distance_parse(d,n,3,2,&result.distance) || result.distance.from_player) return 0;
    if (!traffic_mix_master(d,n,&result.master)) return 0;
    for (int i=0;i<4;i++) {
        int kind=result.distance.curve[i];
        if (kind!=2 && kind!=4) return 0;
    }
    unsigned num; const unsigned char *voice=mix_voice_list(d,n,3,2,&num);
    if (!voice || num!=1) return 0;
    uint32_t v=ops_u32(voice);
    if ((v>>16)!=0xe101) return 0;
    result.voice_db=(int16_t)(v&65535)/100.f;
    if (result.voice_db< -100 || result.voice_db>0) return 0;

    uint32_t count; size_t left;
    const unsigned char *p=ops_section(d,n,3,4,&count,&left); unsigned found=0;
    for (uint32_t i=0;p && i<count;i++) {
        if (left<3) return 0;
        uint32_t id=ops_u32(p),refs=(id>>16)&255; size_t words=3+refs;
        if (id>>28!=12 || ((id>>8)&255)!=3 || words>left) return 0;
        if ((id&255)==2) {
            if (++found>1 || refs!=2) return 0;
            uint32_t a=ops_u32(p+12),b=ops_u32(p+16);
            if (!((a==0x90030001 && b==0x30030000) || (b==0x90030001 && a==0x30030000))) return 0;
        }
        p+=4*words; left-=words;
    }
    if (found!=1) return 0;

    /* The dry bus refers across maps to a per-car switch and effects gain. */
    p=ops_section(d,n,1,3,&count,&left); found=0;
    for (uint32_t i=0;p && i<count;i++) {
        if (left<2) return 0;
        uint32_t id=ops_u32(p),refs=(id>>16)&255; size_t words=2+refs;
        if (id>>28!=13 || ((id>>8)&255)!=1 || words>left) return 0;
        if ((id&255)==8) {
            if (++found>1) return 0;
            unsigned matches=0;
            for (unsigned j=0;j<refs;j++) matches+=ops_u32(p+8+4*j)==0xb2033001;
            if (matches!=1) return 0;
        }
        p+=4*words; left-=words;
    }
    if (found!=1) return 0;
    p=ops_section(d,n,3,6,&count,&left);
    if (!p || count<2 || count>left/7) return 0;
    p+=28;
    uint32_t value=ops_u32(p+4),attack=ops_u32(p+16),release=ops_u32(p+24);
    if (ops_u32(p)!=0xa2033000 || (value>>16) || ops_u32(p+8)!=0x40030003 ||
       ops_u32(p+12)!=0x40030021 || ops_u32(p+20) || !(attack&4095) || !(release&4095) ||
       (attack>>12)!=8 || (release>>12)!=8) return 0;
    int amount=(int16_t)value; if (amount< -10000 || amount>0) return 0;
    result.wind=(WindZone){amount,(int)(attack&4095),(int)(release&4095),(int)(attack>>12),(int)(release>>12)};
    *out=result; return 1;
}
#endif

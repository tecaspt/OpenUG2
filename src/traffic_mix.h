/* Shared player and traffic routing checks and volume control. */
#ifndef OPENUG2_TRAFFIC_MIX_H
#define OPENUG2_TRAFFIC_MIX_H
#include "wind_mix.h"

static inline int traffic_mix_master(const unsigned char *d,size_t n,int *out) {
    if (!d || !out) return 0;
    uint32_t count; size_t left;
    const unsigned char *p=ops_section(d,n,3,3,&count,&left);
    int matched=0,amount=0;
    for (uint32_t i=0;p && i<count;i++) {
        if (left<2) return 0;
        uint32_t id=ops_u32(p),refs=(id>>16)&255; size_t words=2+refs;
        if (id>>28!=13 || ((id>>8)&255)!=3 || words>left) return 0;
        if (!(id&255)) {
            if (++matched>1 || refs!=3) return 0;
            unsigned mask=0;
            for (unsigned j=0;j<refs;j++) {
                uint32_t ref=ops_u32(p+8+4*j);
                if (ref==0xb2003000) mask|=1;
                else if (ref==0xb2003002) mask|=2;
                else if (ref==0x08006003) {
                    if (!wind_mix_modifier(d,n,ref,0x68000003,0,&amount)) return 0;
                    mask|=4;
                }
            }
            if (mask!=7 || amount>0) return 0;
        }
        p+=4*words; left-=words;
    }
    if (matched!=1) return 0;
    *out=amount;
    return 1;
}

/* Both rain and hydraulics have two signed trims on player output
 * destinations 0 and 1. Their list order is independent of the tag. */
static inline int player_mix_pair(const unsigned char *d,size_t n,unsigned output,int trim_db[2]) {
    int pair[2]={0};
    if (!d || !trim_db) return 0;
    unsigned num,seen=0; const unsigned char *voice=mix_voice_list(d,n,1,output,&num);
    if (!voice || num!=2) return 0;
    for (unsigned i=0;i<2;i++) {
        uint32_t v=ops_u32(voice+4*i), tag=v>>16;
        int dest=tag==0xe000?0:tag==0xe101?1:-1;
        if (dest<0 || (seen & (1u<<dest))) return 0;
        int trim=(int16_t)(v&65535);
        if (trim < -10000 || trim>0) return 0;
        pair[dest]=trim; seen|=1u<<dest;
    }
    if (seen!=3) return 0;
    trim_db[0]=pair[0]; trim_db[1]=pair[1]; return 1;
}

/* Player buses 3 and 4 both inherit the pause and scene controls
 * from bus zero, then attenuate for effects and master volume. */
static inline int player_mix_master(const unsigned char *d,size_t n,unsigned bus,int *out) {
    if (!d || !out || (bus!=3 && bus!=4)) return 0;
    uint32_t count; size_t left; int value=0;
    const unsigned char *p=ops_section(d,n,1,3,&count,&left);unsigned buses=0;
    for (uint32_t i=0;p && i<count;i++) {
        if (left<2) return 0;
        uint32_t id=ops_u32(p),refs=(id>>16)&255;size_t words=2+refs;
        if (id>>28!=13 || ((id>>8)&255)!=1 || words>left) return 0;
        unsigned which=id&255;
        if (which==0 || which==bus) {
            unsigned bit=which==0?1u:2u;
            if ((buses&bit) || refs!=2) return 0;
            buses|=bit; unsigned mask=0;
            for (unsigned j=0;j<refs;j++) {
                uint32_t ref=ops_u32(p+8+4*j); unsigned r=0;
                if (which==0 && ref==0xb2003000) r=1;
                else if (which==0 && ref==0xb2003002) r=2;
                else if (which==bus && ref==0x30010000) r=1;
                else if (which==bus && ref==0x08006003) {
                    if (!wind_mix_modifier(d,n,ref,0x68000003,0,&value)) return 0;
                    r=2;
                } else return 0;
                if (mask&r) return 0;
                mask|=r;
            }
            if (mask!=3) return 0;
        }
        p+=4*words;left-=words;
    }
    if (buses!=3 || value>0) return 0;
    *out=value; return 1;
}

static inline int traffic_volume_db(int amount,float master,float effects) {
    if (mix_unit(master)==0 || mix_unit(effects)==0) return -10000;
    return mix_modifier(amount,32767-mix_master_input(master,effects),32767);
}
#endif

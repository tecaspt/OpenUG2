/* Traffic pass-by mix metadata from the installed map. */
#ifndef OPENUG2_PASS_MIX_H
#define OPENUG2_PASS_MIX_H
#include "traffic_mix.h"
#include "traffic_position.h"
typedef struct PassMix { OpsMix distance; float engine_db,base_db,voice_db; int master,speed; } PassMix;
static inline int pass_mix_parse(const unsigned char *d,size_t n,PassMix *out) {
    if (!d || !out || n<0x34) return 0;
    PassMix result={0};
    if (!mix_output_db(d,n,1,0,&result.engine_db) || !mix_output_db(d,n,3,1,&result.base_db) ||
        !ops_output_distance_parse(d,n,3,1,&result.distance) || result.distance.from_player ||
        !traffic_mix_master(d,n,&result.master)) return 0;
    for (int i=0;i<4;i++) if (result.distance.curve[i]!=4 && result.distance.curve[i]!=6) return 0;
    unsigned num; const unsigned char *voice=mix_voice_list(d,n,3,1,&num);
    if (!voice || num!=1) return 0;
    uint32_t v=ops_u32(voice);
    if ((v>>16)!=0xe202) return 0;
    result.voice_db=(int16_t)(v&65535)/100.f;
    if (result.voice_db < -100 || result.voice_db>0) return 0;
    uint32_t count; size_t left;
    const unsigned char *p=ops_section(d,n,3,4,&count,&left); unsigned found=0;
    for (uint32_t i=0;p && i<count;i++) {
        if(left<3) return 0;
        uint32_t id=ops_u32(p),refs=(id>>16)&255;size_t words=3+refs;
        if(id>>28!=12 || ((id>>8)&255)!=3 || words>left) return 0;
        if((id&255)==1) {
            if(++found>1 || refs!=3) return 0;
            unsigned mask=0;
            for(unsigned j=0;j<refs;j++) {
                uint32_t ref=ops_u32(p+12+4*j); unsigned bit=0;
                if(ref==0x90030000) bit=1;
                else if(ref==0x30030000) bit=2;
                else if(ref==0x07016006) {
                    if(!wind_mix_modifier(d,n,ref,0x67010003,0,&result.speed)) return 0;
                    bit=4;
                } else return 0;
                if(mask&bit) return 0;
                mask|=bit;
            }
            if(mask!=7) return 0;
        }
        p+=4*words;left-=words;
    }
    if(found!=1 || result.speed<=0) return 0;
    *out=result;return 1;
}

static inline int pass_speed_modifier(const PassMix *m,float mps) {
    int primary=mix_curve_sample(6,32767-mix_speed_input(mps));
    return mix_modifier(m->speed,primary,32767);
}

/* Preserve the headroom on the Drag output until distance attenuation
 * has been applied. The bank trims the final Q15 gain by two dB. */
static inline int pass_output_db(const PassMix *m,int volume_db,float mps) {
    if (!m || volume_db<=-10000) return -10000;
    return volume_db+(int)lroundf(100.f*(m->base_db+m->voice_db))
           +pass_speed_modifier(m,mps);
}

static inline int pass_level(const PassMix *m,TrafficPosition p,int output_db) {
    if (!m || output_db<=-10000) return 0;
    int gain=mix_q15(output_db+traffic_spatial_db(&m->distance,p));
    int trim=(int)(32768.*pow(10.,-2./20));
    return (gain*trim)>>15;
}
#endif

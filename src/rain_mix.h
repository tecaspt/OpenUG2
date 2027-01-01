/* Player output 12 in the installed event mix. */
#ifndef OPENUG2_RAIN_MIX_H
#define OPENUG2_RAIN_MIX_H
#include "traffic_mix.h"
#include "city_ambience_control.h"

typedef struct RainMix {
    int loaded,base,trim[2],master,speed,mode;
    float engine_db;
    WindZone zone[WIND_ZONES],duck;
} RainMix;

static inline int rain_mix_parse(const unsigned char *d,size_t n,RainMix *out) {
    if (!d || !out || n<0x34) return 0;
    RainMix v={0};
    float level;
    if (!mix_output_db(d,n,1,0,&v.engine_db) || !mix_output_db(d,n,1,12,&level) ||
        !player_mix_master(d,n,4,&v.master)) return 0;
    v.base=(int)lroundf(level*100.f);
    if (!player_mix_pair(d,n,12,v.trim)) return 0;
    uint32_t count;
    size_t left;
    const unsigned char *p=ops_section(d,n,1,4,&count,&left);
    unsigned found=0;
    for (uint32_t i=0;p && i<count;i++) {
        if (left<3) return 0;
        uint32_t id=ops_u32(p),refs=(id>>16)&255;
        size_t words=3+refs;
        if (id>>28!=12 || ((id>>8)&255)!=1 || words>left) return 0;
        if ((id&255)==12) {
            if (++found!=1 || refs!=7 || !wind_zone_refs(d,n,p+12,refs,v.zone)) return 0;
            unsigned mask=0,zones=0;
            for (unsigned j=0;j<refs;j++) {
                uint32_t ref=ops_u32(p+12+4*j);
                if (ref==0x30010004) {
                    if (mask&1) return 0;
                    mask|=1;
                } else if ((ref&0xffffff00u)==0xb2013000u) {
                    zones++;
                } else if ((ref&0xffffff00u)==0x08016000u) {
                    if ((mask&2) || !wind_mix_modifier(d,n,ref,0x68010001,0x60010034,&v.speed) || v.speed>0) return 0;
                    mask|=2;
                } else if ((ref&0xffffff00u)==0x09006000u) {
                    if ((mask&4) || !wind_mix_modifier(d,n,ref,0x6900000e,0,&v.mode) || v.mode<0) return 0;
                    mask|=4;
                } else if ((ref&0xffffff00u)==0xb2003000u) {
                    uint32_t rows;
                    size_t available;
                    const unsigned char *records=ops_section(d,n,0,6,&rows,&available);
                    unsigned row=ref&255;
                    if ((mask&8) || !records || rows>available/7 || row>=rows) return 0;
                    const unsigned char *q=records+28*row;
                    uint32_t attack=ops_u32(q+16),release=ops_u32(q+24);
                    int amount=(int16_t)(ops_u32(q+4)&65535);
                    if (ops_u32(q)!=0xa2003000 || (ops_u32(q+4)>>16) ||
                        ops_u32(q+8)!=0x6000000b || ops_u32(q+12)!=0x40000055 || ops_u32(q+20) ||
                        amount< -10000 || amount>0 || !(attack&4095) || !(release&4095) ||
                        (attack>>12)>9 || (release>>12)>9) return 0;
                    v.duck=(WindZone){amount,(int)(attack&4095),(int)(release&4095),(int)(attack>>12),(int)(release>>12)};
                    mask|=8;
                } else return 0;
            }
            if (mask!=15 || zones!=3) return 0;
        }
        p+=4*words;
        left-=words;
    }
    if (found!=1) return 0;
    v.loaded=1;
    *out=v;
    return 1;
}

typedef struct {
    float speed_mps,master,effects,engine;
    int boosted,zone;
    /* Optional map gate 0x55 and its secondary Q15 control. */
    int duck,duck_level;
} RainMixInput;
typedef struct { WindZoneState zone; CityEnvelope duck; } RainMixState;
typedef struct { int chase,mounted; } RainLevels;

static inline int rain_speed_db(const RainMix *m,float speed_mps,float master,float engine) {
    int scale=(int)(32767.*mix_unit(master)*mix_unit(engine));
    return mix_modifier(m->speed,32767-city_speed_input(speed_mps),scale);
}

static inline RainLevels rain_destinations(const RainMix *m,int changes) {
    if(!m || !m->loaded || changes<=-10000) return (RainLevels){0};
    int base=m->base+(changes>10000 ? 10000 : changes);
    return (RainLevels){mix_q15(base+m->trim[0]),mix_q15(base+m->trim[1])};
}

static inline RainLevels rain_mix_tick(const RainMix *m,RainMixState *s,RainMixInput in,float dt) {
    if(!m || !m->loaded || !s) return (RainLevels){0};
    if(!isfinite(dt) || dt<0) dt=0;
    int secondary=in.duck_level<0 ? 0 : in.duck_level>32767 ? 32767 : in.duck_level;
    int zone=wind_zone_levels(m->zone,NULL,&s->zone,in.zone,dt).dry;
    int duck=city_envelope(&s->duck,&m->duck,in.duck,dt*60,secondary);
    int bus=traffic_volume_db(m->master,in.master,in.effects);
    if(bus<=-10000) return (RainLevels){0};
    int speed=rain_speed_db(m,in.speed_mps,in.master,in.engine);
    int mode=mix_modifier(m->mode,in.boosted?32767:0,32767);
    return rain_destinations(m,bus+speed+mode+zone+duck);
}
#endif

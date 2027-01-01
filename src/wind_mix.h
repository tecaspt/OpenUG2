/* Dry and weather wind routes from the installed mix map. */
#ifndef OPENUG2_WIND_MIX_H
#define OPENUG2_WIND_MIX_H
#include "mix_levels.h"
#include "mix_math.h"

/* Map 1, section 6. Driving and weather wind have independent
 * envelopes for each of the three tunnel controller inputs. */
enum { WIND_OPEN=-1, WIND_TUNNEL, WIND_OVERPASS, WIND_GARAGE, WIND_ZONES };
typedef struct {
    int amount, attack, release, attack_kind, release_kind;
} WindZone;
typedef struct {
    int active;
    float elapsed[WIND_ZONES];
    unsigned seen;
} WindZoneState;
typedef struct { int dry, weather; } WindZoneLevel;

typedef struct WindMix {
    float dry_db, weather_db, engine_db, dry_voice_db[2], weather_voice_db;
    int global_modifier, camera_modifier, speed_modifier; /* hundredths of a dB */
    OpsMix dry_distance[2];
    WindZone zone[2][WIND_ZONES];
} WindMix;

static inline int wind_zone_refs(const unsigned char *d, size_t n,
                                  const unsigned char *refs, unsigned count,
                                  WindZone zone[WIND_ZONES]) {
    uint32_t rows; size_t words;
    const unsigned char *records=ops_section(d,n,1,6,&rows,&words);
    if (!records || rows>words/7) return 0;
    unsigned seen=0;
    for (unsigned i=0;i<count;i++) {
        uint32_t ref=ops_u32(refs+4*i);
        if ((ref>>16)!=0xb201) continue;
        unsigned row=ref&255;
        if (row>=rows) return 0;
        const unsigned char *p=records+28*row;
        uint32_t lane=ops_u32(p+12)-0x60010070u;
        if (lane>=WIND_ZONES) continue;
        if (ops_u32(p)!=0xa2013000 || (seen & (1u<<lane)) || (ops_u32(p+4)>>16)) return 0;
        seen|=1u<<lane;
        uint32_t a=ops_u32(p+16), b=ops_u32(p+24);
        int amount=(int16_t)ops_u32(p+4);
        if (amount < -10000 || amount>10000 || !(a&4095) || !(b&4095) ||
            (a>>12)>9 || (b>>12)>9 || ops_u32(p+8) || ops_u32(p+20)) return 0;
        zone[lane]=(WindZone){amount,(int)(a&4095),(int)(b&4095),(int)(a>>12),(int)(b>>12)};
    }
    return seen==(1u<<WIND_ZONES)-1;
}

/* Rain has one set of zone envelopes. The two wind routes share a
 * clock but use different curves and release intervals. */
static inline WindZoneLevel wind_zone_levels(const WindZone *first,const WindZone *second,
                                              WindZoneState *state,int zone,float dt) {
    if (zone<WIND_OPEN || zone>=WIND_ZONES) zone=WIND_OPEN;
    if (!isfinite(dt) || dt<0) dt=0;
    WindZoneLevel result={0};
    for (int i=0;i<WIND_ZONES;i++) {
        int in=zone==i;
        if (in) state->seen|=1u<<i;
        if (!(state->seen & (1u<<i))) continue;
        if (in!=(state->active==i)) state->elapsed[i]=0;
        state->elapsed[i]=fminf(4096,state->elapsed[i]+dt*60);
        int running=in;
        for (int wet=0;wet<(second?2:1);wet++) {
            const WindZone *z=(wet?second:first)+i;
            int ticks=in?z->attack:z->release;
            if (!ticks || (!in && state->elapsed[i]>=ticks)) continue;
            running=1;
            float x=fminf(1,state->elapsed[i]/ticks);
            float gain=ops_curve(in?z->attack_kind:z->release_kind,in?x:1-x);
            if (z->amount<0) gain=1-gain;
            int value=(int)(z->amount*gain*(32767.f/32768.f));
            if (wet) result.weather+=value;
            else result.dry+=value;
        }
        if (!running) state->seen&=~(1u<<i);
    }
    state->active=zone;
    return result;
}

static inline WindZoneLevel wind_zone_tick(const WindMix *map,WindZoneState *state,int zone,float dt) {
    return wind_zone_levels(map->zone[0],map->zone[1],state,zone,dt);
}

static inline int wind_mix_voice_db(const unsigned char *d,size_t n,unsigned output,unsigned dest,float *out) {
    unsigned count, seen=0, found=0; float result=0;
    const unsigned char *p=mix_voice_list(d,n,1,output,&count);
    if (!p || dest>=16 || (output==10 && count!=2)) return 0;
    for (unsigned i=0;i<count;i++) {
        uint32_t v=ops_u32(p+4*i); unsigned tag=(v>>16)&15;
        if (v>>28!=14 || (seen & (1u<<tag))) return 0;
        seen|=1u<<tag;
        if (tag==dest) {
            if (((v>>24)&15)!=tag || ((v>>20)&15)!=tag) return 0;
            result=(int16_t)(v&0xffff)/100.f; found=1;
        }
    }
    if (!found || result < -100 || result > 0) return 0;
    *out=result; return 1;
}

static inline int wind_mix_distance(const unsigned char *d,size_t n,unsigned target,OpsMix *out) {
    uint32_t count; size_t left;
    const unsigned char *p=ops_section(d,n,1,2,&count,&left); unsigned found=0;
    OpsMix result={.loaded=1};
    for (uint32_t i=0;p && i<count;i++) {
        if (!left) return 0;
        uint32_t id=ops_u32(p), variants=(id>>24)&15; size_t words=1+6*variants;
        if (id>>28!=8 || ((id>>16)&255)!=1 || !variants || words>left) return 0;
        for (unsigned v=0;v<variants;v++) {
            const unsigned char *q=p+4+24*v; uint32_t source=ops_u32(q);
            if ((source>>24)!=0x90 || (source&255)!=target) continue;
            if (source!=(0x90011100u|target) || (id&255)!=(target==3?0xc0u:0xb0u) ||
                ++found>1 || !ops_distance_variant(q,&result)) return 0;
        }
        p+=4*words;left-=words;
    }
    if (found!=1 || !result.from_player) return 0;
    *out=result; return 1;
}

static inline int wind_mix_modifier(const unsigned char *d,size_t n,uint32_t ref,uint32_t expected_id,uint32_t expected_gate,int *value) {
    unsigned map=(ref>>16)&255, index=ref&255; uint32_t count; size_t left;
    if (map>=9) return 0;
    const unsigned char *p=ops_section(d,n,map,1,&count,&left);
    if (!p || index>=count || count>left/3) return 0;
    p+=12*index;
    if (ops_u32(p)!=expected_id || ops_u32(p+8)!=expected_gate || (ops_u32(p+4)&0xffff0000u)) return 0;
    int amount=(int16_t)(ops_u32(p+4)&0xffff);
    if (amount < -10000 || amount > 10000) return 0;
    *value=amount; return 1;
}
/* The first two references drive the two spatial destinations. Their
 * order is significant even though the bus references are unordered. */
static inline int wind_mix_refs(const unsigned char *d,size_t n,WindMix *out) {
    uint32_t count; size_t left;
    const unsigned char *p=ops_section(d,n,1,4,&count,&left);
    unsigned found=0;
    for (uint32_t i=0;p && i<count;i++) {
        if (left<3) return 0;
        uint32_t id=ops_u32(p), refs=(id>>16)&255; size_t words=3+refs;
        if (id>>28!=12 || ((id>>8)&255)!=1 || words>left) return 0;
        unsigned output=id&255;
        if (output==0 || output==10 || output==13) {
            if (found & (1u<<output)) return 0;
            found|=1u<<output;
        }
        if (output==10) {
            if (refs!=4 || ops_u32(p+12)!=0x90010003 || ops_u32(p+16)!=0x90010002) return 0;
            uint32_t a=ops_u32(p+20), b=ops_u32(p+24);
            if (!((a==0x30010003 && b==0x30010008) || (a==0x30010008 && b==0x30010003))) return 0;
        }
        if (output==13) {
            if (!wind_zone_refs(d,n,p+12,refs,out->zone[1])) return 0;
            int volume=0,bus=0;
            for (unsigned j=0;j<refs;j++) {
                uint32_t ref=ops_u32(p+12+4*j);
                volume+=ref==0x09006006;
                bus+=ref==0x30010004;
            }
            if (volume!=1 || bus!=1) return 0;
        }
        p+=4*words;left-=words;
    }
    return found==(1u|(1u<<10)|(1u<<13));
}

static inline int wind_mix_parse(const unsigned char *d,size_t n,WindMix *out) {
    if (!d || !out || n<0x34) return 0;
    WindMix result={0};
    if (!wind_mix_refs(d,n,&result) || !mix_output_db(d,n,1,0,&result.engine_db) || !mix_output_db(d,n,1,10,&result.dry_db) ||
        !mix_output_db(d,n,1,13,&result.weather_db) ||
        !wind_mix_voice_db(d,n,10,0,&result.dry_voice_db[0]) ||
        !wind_mix_voice_db(d,n,10,1,&result.dry_voice_db[1]) ||
        !wind_mix_voice_db(d,n,13,0,&result.weather_voice_db) ||
        !wind_mix_distance(d,n,3,&result.dry_distance[0]) || !wind_mix_distance(d,n,2,&result.dry_distance[1])) return 0;
    uint32_t count; size_t left; unsigned found=0,mask=0;
    const unsigned char *p=ops_section(d,n,1,3,&count,&left);
    for (uint32_t i=0;p && i<count;i++) {
        if (left<2) return 0;
        uint32_t id=ops_u32(p), refs=(id>>16)&255; size_t words=2+refs;
        if (id>>28!=13 || ((id>>8)&255)!=1 || words>left) return 0;
        if ((id&255)==8) {
            if (++found>1 || !wind_zone_refs(d,n,p+8,refs,result.zone[0])) return 0;
            for (unsigned j=0;j<refs;j++) {
                uint32_t ref=ops_u32(p+8+4*j);
                if (ref>>28) continue;
                if (ref==0x09006006) {
                    if (mask&1 || !wind_mix_modifier(d,n,ref,0x6900000e,0,&result.global_modifier)) return 0;
                    mask|=1;
                } else if (ref==0x08016004) {
                    if (mask&2 || !wind_mix_modifier(d,n,ref,0x68010006,0,&result.camera_modifier)) return 0;
                    mask|=2;
                } else if (ref==0x09016008) {
                    if (mask&4 || !wind_mix_modifier(d,n,ref,0x69010003,0x60010032,&result.speed_modifier)) return 0;
                    mask|=4;
                } else return 0;
            }
        }
        p+=4*words;left-=words;
    }
    if (found!=1 || mask!=7) return 0;
    if (result.global_modifier<0 || result.camera_modifier>0 || result.speed_modifier<0) return 0;
    *out=result;return 1;
}

/* Physics controller lane 6. The close and distant chase views share
 * the same attenuation, including the dedicated Drift view. */
static inline int wind_camera_target(int view) {
    switch (view) {
    case 0: case 1: case 5: return 32000;
    case 4: return 4000;
    default: return 0;
    }
}

static inline int wind_camera_update(int level,int view) {
    int target=wind_camera_target(view);
    if (level<0 || level>32767) return target;
    if (level+16383<target) return level+16383;
    if (level-16383>target) return level-16383;
    return target;
}

typedef struct {
    int dry[2], weather;
} WindOutputs;
static inline WindOutputs wind_outputs(const WindMix *map, float speed_mps, int boosted,
                                      int camera, int dry_zone, int weather_zone) {
    if (camera<0 || camera>32767) camera=0;
    int gate=boosted?32767:0;
    int speed=mix_speed_input(speed_mps);
    int global=mix_modifier(map->global_modifier,gate,32767);
    int bus=global+mix_modifier(map->camera_modifier,32767-camera,32767)
                  +mix_modifier(map->speed_modifier,speed,gate)+dry_zone;
    if (bus>10000) bus=10000;
    if (bus< -10000) bus=-10000;
    /* Buses 3 and 4 each carry the full-scale master (-0.01 dB).
     * Player-relative wheel positions are 1.5 m forward and 0.8 m to
     * either side. The two normal records use whole planar metres. */
    WindOutputs out;
    for (int side=0;side<2;side++) {
        float bearing=atan2f(side ? .8f : -.8f,1.5f);
        float distance_gain=ops_distance_gain(&map->dry_distance[side],1,bearing);
        int spatial=mix_db((int)(32767*distance_gain));
        int base=(int)lroundf((map->dry_db+map->dry_voice_db[side])*100);
        out.dry[side]=mix_q15(base-1+bus+spatial);
    }
    int weather=(int)lroundf((map->weather_db+map->weather_voice_db)*100);
    out.weather=mix_q15(weather-1+global+weather_zone);
    return out;
}
#endif

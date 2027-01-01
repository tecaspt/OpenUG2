/* Checked player hydraulic output and its linked mix controls. */
#ifndef OPENUG2_HYDRAULIC_MIX_H
#define OPENUG2_HYDRAULIC_MIX_H
#include "traffic_mix.h"
#include "traffic_position.h"

typedef struct { OpsMix distance; float engine_db; int base, trim[2], master; } HydraulicMix;
static inline int hydraulic_mix_parse(const unsigned char *d,size_t n,HydraulicMix *out) {
    if (!d || !out || n<0x34) return 0;
    HydraulicMix result={0}; float level;
    if (!mix_output_db(d,n,1,0,&result.engine_db) || !mix_output_db(d,n,1,11,&level) ||
        !ops_output_distance_parse(d,n,1,11,&result.distance) || result.distance.from_player) return 0;
    result.base=(int)lroundf(level*100);
    for (int i=0;i<4;i++)
        if (result.distance.curve[i]!=2 || result.distance.near_m[i]!=result.distance.near_m[0] ||
            result.distance.far_m[i]!=result.distance.far_m[0]) return 0;
    if (!player_mix_pair(d,n,11,result.trim) || !player_mix_master(d,n,3,&result.master)) return 0;
    uint32_t count;size_t left;const unsigned char *p=ops_section(d,n,1,4,&count,&left);unsigned found=0;
    for (uint32_t i=0;p && i<count;i++) {
        if (left<3) return 0;
        uint32_t id=ops_u32(p),refs=(id>>16)&255;size_t words=3+refs;
        if (id>>28!=12 || ((id>>8)&255)!=1 || words>left) return 0;
        if ((id&255)==11) {
            if (++found>1 || refs!=2) return 0;
            uint32_t a=ops_u32(p+12),b=ops_u32(p+16);
            if (!((a==0x90010000 && b==0x30010003) || (b==0x90010000 && a==0x30010003))) return 0;
        }
        p+=4*words;left-=words;
    }
    if (found!=1) return 0;
    *out=result;return 1;
}

/* The car component reads only destination zero for the moving wheel
 * and bounce alike. The second destination is useful for map checks.
 * The bus includes the effects control, pause and scene attenuation. */
static inline int hydraulic_destination(const HydraulicMix *m,int dest,int bus,int spatial) {
    if (!m || !m->distance.loaded || (unsigned)dest>=2 || spatial>0 || spatial<=-10000) return 0;
    if (bus<=-10000) return 0;
    if (bus>10000) bus=10000;
    return mix_q15(m->base+bus+spatial+m->trim[dest]);
}

/* The driving view uses the normal camera record. */
static inline int hydraulic_level(const HydraulicMix *m,TrafficPosition position,float master,float effects) {
    if (!m || !m->distance.loaded) return 0;
    int bus=traffic_volume_db(m->master,master,effects);
    return hydraulic_destination(m,0,bus,traffic_spatial_db(&m->distance,position));
}
#endif

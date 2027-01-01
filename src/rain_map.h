/* Rain intensity and the local weather threshold, both normalized. */
#ifndef OPENUG2_RAIN_MAP_H
#define OPENUG2_RAIN_MAP_H
#include "track_property_map.h"

typedef struct { TrackPropertyTree tree; int ready; } RainMap;

static inline float rain_map_value(const unsigned char *p) {
    uint32_t bits=asset_chunk_u32(p);
    float v; memcpy(&v,&bits,4); return v;
}

static inline int rain_map_load(RainMap *map,const unsigned char *bundle,long size) {
    if(!map) return 0;
    *map=(RainMap){0};
    const uint32_t hash=0x001c8929u;
    TrackPropertyTree tree={0};
    if(!track_property_load(&tree,&hash,1,2,0,bundle,size)) return 0;
    for(uint32_t i=0;i<tree.rows;i++) for(int j=0;j<2;j++) {
        float v=rain_map_value(tree.values+(size_t)i*8+4*j);
        if(!isfinite(v) || v<0 || v>1) return 0;
    }
    map->tree=tree; map->ready=1; return 1;
}

static inline int rain_map_at(const RainMap *map,float x,float y,float *amount,float *limit) {
    uint32_t row;
    if(!map || !map->ready || !amount || !limit || !track_property_row(&map->tree,x,y,&row)) return 0;
    const unsigned char *p=map->tree.values+(size_t)row*8;
    *amount=rain_map_value(p); *limit=rain_map_value(p+4); return 1;
}
#endif

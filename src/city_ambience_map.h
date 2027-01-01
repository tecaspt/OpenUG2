/* One signed integer per cell in the track's Ambience and Volumes maps.
 * Both trees borrow the track bundle. No nodes means row zero everywhere. */
#ifndef OPENUG2_CITY_AMBIENCE_MAP_H
#define OPENUG2_CITY_AMBIENCE_MAP_H
#include "track_property_map.h"

typedef TrackPropertyTree CityAmbienceTree;
typedef struct { CityAmbienceTree zone, level; int ready; } CityAmbienceMap;

static inline int city_ambience_map_load(CityAmbienceMap *map,const unsigned char *bundle,long size) {
    if(!map) return 0;
    *map=(CityAmbienceMap){0};
    const uint32_t hash[2]={0x3b055833u,0xfa9f8daau};
    TrackPropertyTree tree[2]={0};
    if(!track_property_load(tree,hash,2,1,1,bundle,size)) return 0;
    map->zone=tree[0]; map->level=tree[1]; map->ready=1; return 1;
}

static inline int city_ambience_sample(const CityAmbienceTree *t,float x,float y,int *value) {
    uint32_t row;
    if(!value || !track_property_row(t,x,y,&row)) return 0;
    *value=(int32_t)asset_chunk_u32(t->values+(size_t)row*4); return 1;
}

static inline int city_ambience_at(const CityAmbienceMap *map,float x,float y,int *zone,int *level) {
    if(!map || !map->ready || !zone || !level) return 0;
    int z,l;
    if(!city_ambience_sample(&map->zone,x,y,&z) || !city_ambience_sample(&map->level,x,y,&l)) return 0;
    *zone=z; *level=l; return 1;
}
#endif

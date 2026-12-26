/* Asset-independent selection checks, shared by the loader and protocol tests. */
#ifndef OPENUG2_LAN_VISUAL_H
#define OPENUG2_LAN_VISUAL_H
#include "lan.h"
#include "garage.h"
#include "career_data.h"
static inline int lan_visual_option(const N2PartMenu *m,uint32_t value) {
    for(int k=0;k<m->count;k++)if((uint32_t)m->options[k].value==value)return 1;
    return 0;
}
static inline const GarageRimOption *lan_visual_rim(const GarageRims *rims,uint32_t key,uint32_t style,
                                                    uint32_t (*hash)(const char *)) {
    for(int k=0;k<rims->count;k++)if(hash(rims->options[k].brand)==key && (uint32_t)rims->options[k].style==style)return &rims->options[k];
    return NULL;
}
static inline const CdPaint *lan_visual_paint(const CdPaint *parts,int count,uint32_t key,int slot) {
    static const int groups[5]={CD_PAINT_GLOSS,CD_PAINT_RIM,CD_PAINT_CALIPER,CD_PAINT_MUFFLER,CD_PAINT_VINYL};
    if(slot<0 || slot>4)return NULL;
    for(int k=0;k<count;k++)if(parts[k].key==key &&
        (slot?parts[k].group==groups[slot]:parts[k].group<=CD_PAINT_PEARL))return &parts[k];
    return NULL;
}
static inline int lan_visual_vinyl_part(const CdVinylPart *parts,int count,uint32_t key) {
    for(int k=0;k<count;k++)if(parts[k].key==key)return k;
    return -1;
}
static inline int lan_visual_parts_valid(const LanVisual *v,const GarageCatalog *catalog) {
    if(!lan_visual_valid(v) || !catalog || !lan_visual_option(&catalog->menu[GARAGE_KIT],v->kit))return 0;
    for(int k=0;k<N2_PART_COUNT;k++)if(!lan_visual_option(&catalog->menu[k],v->parts[k]))return 0;
    if(v->hood && !lan_visual_option(&catalog->menu[N2_PART_HOOD],101+v->hood))return 0;
    /* Legacy selectors have no effect on a car-local assembly. */
    return !v->spoiler;
}
#endif

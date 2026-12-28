#ifndef OPENUG2_DECAL_SHOP_H
#define OPENUG2_DECAL_SHOP_H

#include "decal_layout.h"

typedef struct DecalSelection {
    uint32_t model[CR_DECAL_ZONES], texture[CR_DECAL_SLOTS], colour[CR_DECAL_SLOTS];
} DecalSelection;

static int decal_group_zone(int group) {
    static const unsigned zones[] = {1,2,3,4,5,6,0};
    return group >= CR_VIS_WINDSHIELD && group <= CR_VIS_HOOD_DECALS
        ? (int)zones[group - CR_VIS_WINDSHIELD] : -1;
}

static const DecalLayout *decal_layout_selected(const DecalCatalog *catalog,
        const char *car, unsigned zone, int widebody, uint32_t key) {
    uint32_t legacy = key ? 0 : cr_visual_decal_model(car,zone,widebody);
    for(int i=0;catalog && i<catalog->count;i++) {
        const DecalLayout *layout=&catalog->entries[i];
        int kit=zone<3?0:widebody>1?widebody:0;
        if(layout->zone==zone && layout->widebody==kit &&
           (key?layout->key==key:layout->model==legacy))return layout;
    }
    /* A kit temporarily replaces side surfaces; retaining the part key lets
       the original stock layout return when that kit is removed. */
    const DecalLayout *source=NULL;
    for(int i=0;catalog && key && i<catalog->count;i++)
        if(catalog->entries[i].key==key && catalog->entries[i].zone==zone)
            source=&catalog->entries[i];
    if(source && zone>=3)for(int i=0;i<catalog->count;i++) {
        const DecalLayout *layout=&catalog->entries[i];
        int kit=widebody>1?widebody:0;
        if(layout->zone==zone && layout->widebody==kit &&
           (kit || layout->number==0))return layout;
    }
    return NULL;
}

static void decal_selection(const CareerData *cd,const DecalCatalog *catalog,
        const char *car,int widebody,const uint32_t layouts[CR_DECAL_ZONES],
        const uint32_t parts[CR_DECAL_SLOTS],const uint32_t colours[CR_DECAL_SLOTS],
        DecalSelection *out) {
    *out=(DecalSelection){0};
    for(unsigned zone=0;zone<CR_DECAL_ZONES;zone++) {
        const DecalLayout *layout=decal_layout_selected(catalog,car,zone,widebody,layouts[zone]);
        if(!layout)continue;
        for(unsigned j=0;j<8;j++) {
            unsigned i=zone*8+j;
            if(!(layout->slot_mask&(1u<<j)))continue;
            const CdVisualPart *part=cd_extra_visual_part(cd,CR_DECAL_FIRST+i,parts[i]);
            out->texture[i]=cr_visual_decal_texture(part,CR_DECAL_FIRST+i);
            if(out->texture[i])out->model[zone]=layout->model;
            int colour=cd_find_paint(cd,colours[i]);
            if(colour>=0 && cd->paint[colour].group==CD_PAINT_VINYL) {
                out->colour[i]=0x1000000u;
                for(int c=0;c<3;c++)out->colour[i]|=(uint32_t)cd->paint[colour].rgb[c]<<(8*c);
            }
        }
    }
}

/* Resource validation happens before the host's ordinary atomic save. */
static int decal_shop_buy(CareerState *s,const CareerData *cd,const char *root,
        int shop,int group,unsigned slot,uint32_t key) {
    int zone=decal_group_zone(group);
    if(!s || !cd || zone<0 || s->active>=s->nowned || s->active>=CR_MAX_OWNED ||
       !cr_shop_open(s,cd,shop) || cd->shop[shop].type!=CD_SHOP_PAINT)return CR_PERF_E_ARG;
    DecalCatalog catalog;
    if(!decal_catalog_load(root,s->owned[s->active],cd,&catalog))return CR_PERF_E_ARG;
    N2CarConfig config=cr_car_config(s)->car;
    cr_visual_preview_config(s,cd,CD_VISUAL_SLOTS,0,&config);
    if(slot==CR_DECAL_LAYOUT_FIRST+(unsigned)zone) {
        unsigned kit=zone<3?0:config.widebody>1?(unsigned)config.widebody:0;
        const DecalLayout *layout=decal_catalog_find(&catalog,key,(unsigned)zone,kit);
        if(!key || !layout)return CR_PERF_E_ARG;
        if(s->decal_layout[s->active][zone]==key)return CR_PERF_E_OWNED;
        if(cr_decal_layout_set(s,(unsigned)zone,key)!=ST_OK)return CR_PERF_E_ARG;
        return CR_PERF_OK;
    }
    unsigned placement=slot>=CR_DECAL_COLOUR_FIRST?slot-CR_DECAL_COLOUR_FIRST:slot-CR_DECAL_FIRST;
    if(placement>=CR_DECAL_SLOTS || placement/8!=(unsigned)zone)return CR_PERF_E_ARG;
    const DecalLayout *layout=decal_layout_selected(&catalog,s->owned[s->active],
        (unsigned)zone,config.widebody,s->decal_layout[s->active][zone]);
    if(!layout || !(layout->slot_mask&(1u<<(placement%8))))return CR_PERF_E_ARG;
    if(slot>=CR_DECAL_COLOUR_FIRST) {
        int colour=cd_find_paint(cd,key);
        if(!s->extra_visual[s->active][CR_DECAL_FIRST+placement] ||
           (key && (colour<0 || cd->paint[colour].group!=CD_PAINT_VINYL)))return CR_PERF_E_ARG;
        if(key && !cr_paint_open(s,cd,colour))return CR_PERF_E_LOCKED;
        if(s->decal_colour[s->active][placement]==key)return CR_PERF_E_OWNED;
        return cr_decal_colour_set(s,placement,key)==ST_OK?CR_PERF_OK:CR_PERF_E_ARG;
    }
    if(key) {
        const CdVisualPart *part=cd_extra_visual_part(cd,slot,key);
        uint32_t texture=cr_visual_decal_texture(part,slot);
        char path[1024];long len=0;N2Tex tex={0};
        snprintf(path,sizeof path,"%s/CARS/TEXTURES.BIN",root);
        unsigned char *data=n2_read_file(path,&len);
        int present=data && texture && n2_load_car_tex_by_key(data,len,texture,&tex);
        free(tex.rgb);free(tex.alpha);free(tex.dxt);
        free(data);
        if(!present)return CR_PERF_E_ARG;
    }
    int rc=cr_visual_buy(s,cd,shop,group,slot,key);
    if(rc==CR_PERF_OK && !key)s->decal_colour[s->active][placement]=0;
    return rc;
}
#endif

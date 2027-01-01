/* Fixed-width track property maps. Fields within one row share a type.
 * Trees borrow their payloads from the bundle. A missing tree or a point
 * outside the map uses the first row. */
#ifndef OPENUG2_TRACK_PROPERTY_MAP_H
#define OPENUG2_TRACK_PROPERTY_MAP_H
#include "asset_chunks.h"
#include <math.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef struct {
    float bounds[4];
    const unsigned char *values, *tree;
    uint32_t nodes, rows;
    int width;
} TrackPropertyTree;
typedef struct {
    const unsigned char *header,*type,*offset,*values,*tree;
    long header_len,type_len,offset_len,values_len,tree_len;
    int width,bad;
} TrackPropertyParts;
static inline int track_property_part(const unsigned char *d,uint32_t tag,long begin,long end,void *context) {
    TrackPropertyParts *p=context; const unsigned char **dst=NULL; long *len=NULL;
    if(tag==0x3b602) { dst=&p->header; len=&p->header_len; }
    else if(tag==0x3b603) { dst=&p->type; len=&p->type_len; }
    else if(tag==0x3b604) { dst=&p->offset; len=&p->offset_len; }
    else if(tag==0x3b605) { dst=&p->values; len=&p->values_len; }
    else if(tag==0x3b607 || tag==0x3b608) { dst=&p->tree; len=&p->tree_len; p->width=tag==0x3b607?1:2; }
    if(dst) { if(*dst) p->bad=1; else { *dst=d+begin; *len=end-begin; } }
    return 0;
}

static inline unsigned track_property_index(const TrackPropertyTree *t,uint32_t node,int q) {
    const unsigned char *p=t->tree+((size_t)node*4+(unsigned)q)*(unsigned)t->width;
    return t->width==1 ? p[0] : p[0]|(unsigned)p[1]<<8;
}

static inline int track_property_tree(const TrackPropertyParts *p,TrackPropertyTree *out,unsigned columns,unsigned type) {
    if(!columns || columns>UINT32_MAX/4 || p->bad || !p->header || p->header_len!=36 || !p->type || p->type_len!=(long)(4*columns) ||
       !p->offset || p->offset_len!=(long)(4*columns) || !p->values ||
       asset_chunk_u32(p->header+28)!=4*columns || asset_chunk_u32(p->header+32)!=columns) return 0;
    for(unsigned i=0;i<columns;i++) if(asset_chunk_u32(p->type+4*i)!=type || asset_chunk_u32(p->offset+4*i)!=4*i) return 0;
    TrackPropertyTree t={0};
    for(int i=0;i<4;i++) {
        uint32_t bits=asset_chunk_u32(p->header+4+4*i); memcpy(&t.bounds[i],&bits,4);
        if(!isfinite(t.bounds[i])) return 0;
    }
    t.nodes=asset_chunk_u32(p->header+20); t.rows=asset_chunk_u32(p->header+24);
    t.values=p->values; t.tree=p->tree; t.width=p->width;
    if(!t.rows || (uint64_t)t.rows*(4*columns)!=(uint64_t)p->values_len) return 0;
    if(!t.nodes) {
        if(p->tree || t.bounds[0]!=0 || t.bounds[1]!=0 || t.bounds[2]!=0 || t.bounds[3]!=0) return 0;
    } else {
        if(!p->tree || t.nodes>(t.width==1?256u:65536u) || (uint64_t)t.nodes*4*t.width!=(uint64_t)p->tree_len ||
           !(t.bounds[0]<t.bounds[2]) || !(t.bounds[1]<t.bounds[3])) return 0;
        for(uint32_t i=0;i<t.nodes;i++) {
            if(!track_property_index(&t,i,0)) {
                if(track_property_index(&t,i,1)>=t.rows) return 0;
            } else for(int q=0;q<4;q++) if(track_property_index(&t,i,q)>=t.nodes) return 0;
        }
    }
    *out=t; return 1;
}
typedef struct {
    const uint32_t *hash;
    TrackPropertyTree *tree;
    unsigned count,columns,type,found;
    int bad;
} TrackPropertyScan;
static inline int track_property_container(const unsigned char *d,uint32_t tag,long begin,long end,void *context) {
    TrackPropertyScan *scan=context;
    if(tag!=0x8003b601u) return (tag&0x80000000u)!=0;
    TrackPropertyParts p={0};
    if(!asset_chunks_walk(d,begin,end,track_property_part,&p)) { scan->bad=1; return 0; }
    if(!p.header || p.header_len!=36) return 0;
    uint32_t hash=asset_chunk_u32(p.header);
    for(unsigned i=0;i<scan->count;i++) if(hash==scan->hash[i]) {
        unsigned bit=1u<<i;
        if((scan->found&bit) || !track_property_tree(&p,&scan->tree[i],scan->columns,scan->type)) scan->bad=1;
        scan->found|=bit;
        break;
    }
    return 0;
}

/* The caller supplies one output slot for each requested property name.
 * Consume the slots only on success. Each name must occur exactly once. */
static inline int track_property_load(TrackPropertyTree *tree,const uint32_t *hash,unsigned count,
                                      unsigned columns,unsigned type,const unsigned char *data,long size) {
    if(!tree || !hash || !data || size<0 || !count || count>31) return 0;
    TrackPropertyScan s={hash,tree,count,columns,type,0,0};
    return asset_chunks_walk(data,0,size,track_property_container,&s) && !s.bad && s.found==((1u<<count)-1);
}

static inline int track_property_row(const TrackPropertyTree *t,float x,float y,uint32_t *value) {
    if(!t || !value || !isfinite(x) || !isfinite(y)) return 0;
    uint32_t row=0;
    float x0=t->bounds[0],y0=t->bounds[1],x1=t->bounds[2],y1=t->bounds[3];
    if(t->nodes && x>=x0 && x<x1 && y>=y0 && y<y1) {
        uint32_t index=0,steps=0;
        while(track_property_index(t,index,0)) {
            if(++steps>t->nodes) return 0;
            float mx=x0*.5f+x1*.5f,my=y0*.5f+y1*.5f;
            unsigned q=(x>=mx?2u:0u)+(y>=my?1u:0u);
            index=track_property_index(t,index,(int)q);
            if(index>=t->nodes) return 0;
            if(x<mx) x1=mx; else x0=mx;
            if(y<my) y1=my; else y0=my;
        }
        row=track_property_index(t,index,1);
    }
    if(row>=t->rows) return 0;
    *value=row; return 1;
}

#endif

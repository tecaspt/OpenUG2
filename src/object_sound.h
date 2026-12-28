/* Join installed physical objects to scenery placement IDs. No authored data is
 * embedded here. Failure leaves an empty map, so malformed optional sound
 * metadata cannot corrupt or prevent the scene build. */
#ifndef OPENUG2_OBJECT_SOUND_H
#define OPENUG2_OBJECT_SOUND_H
#include "asset_chunks.h"
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

typedef struct { uint32_t key, value; } ObjectSoundPair;
typedef struct { ObjectSoundPair *items; size_t count; } ObjectSoundMap;
typedef struct {
    ObjectSoundPair *props, *items;
    size_t nprops, cprops, nitems, citems;
    const unsigned char *slots;
    size_t nslots;
    int valid, seen_props, seen_slots;
} ObjectSoundRead;

static unsigned os_u16(const unsigned char *p) { return p[0] | (unsigned)p[1]<<8; }
static int os_append(ObjectSoundPair **v, size_t *n, size_t *cap, uint32_t key, uint32_t value) {
    if (*n==*cap) {
        size_t next=*cap ? *cap*2 : 128;
        if (next<*cap || next>SIZE_MAX/sizeof **v) return 0;
        ObjectSoundPair *q=realloc(*v,next*sizeof *q);
        if (!q) return 0;
        *v=q;*cap=next;
    }
    (*v)[(*n)++]=(ObjectSoundPair){key,value};
    return 1;
}
static int os_cmp(const void *a,const void *b) {
    const ObjectSoundPair *x=a,*y=b;
    return (x->key>y->key)-(x->key<y->key);
}
static int os_unique(ObjectSoundPair *v,size_t n) {
    if (n>1) qsort(v,n,sizeof *v,os_cmp);
    for (size_t i=1;i<n;i++) if (v[i].key==v[i-1].key && v[i].value!=v[i-1].value) return 0;
    return 1;
}
static const ObjectSoundPair *os_find(const ObjectSoundPair *v,size_t n,uint32_t key) {
    size_t a=0,b=n;
    while (a<b) { size_t m=a+(b-a)/2; if (v[m].key<key) a=m+1; else b=m; }
    return a<n && v[a].key==key ? v+a : NULL;
}
static int os_companion(const unsigned char *d,uint32_t tag,long payload,long end,void *arg) {
    ObjectSoundRead *r=arg;
    if (!r->valid) return 0;
    if (tag==0x34026u) {
        if (r->seen_props++) { r->valid=0; return 0; }
        long p=(payload+15)&~15L;
        if (p>end || (end-p)%256) { r->valid=0; return 0; }
        for (;p<end;p+=256)
            if (!os_append(&r->props,&r->nprops,&r->cprops,asset_chunk_u32(d+p+0x80),asset_chunk_u32(d+p+0xdc))) { r->valid=0;break; }
    } else if (tag==0x34107u) {
        if (r->seen_slots++ || (end-payload)%8) { r->valid=0;return 0; }
        r->slots=d+payload;r->nslots=(size_t)(end-payload)/8;
    }
    return (tag>>28)==8;
}
static int os_stream(const unsigned char *d,uint32_t tag,long payload,long end,void *arg) {
    ObjectSoundRead *r=arg;
    if (!r->valid) return 0;
    if (tag==0x34027u) {
        long p=(payload+15)&~15L;
        if (p>end || end-p<16) { r->valid=0;return 0; }
        int count=(int)(int16_t)os_u16(d+p+12);
        if (count<0 || (uint64_t)count*112u>(uint64_t)(end-p-16)) { r->valid=0;return 0; }
        for (int i=0;i<count;i++) {
            const unsigned char *row=d+p+16+(size_t)i*112;
            unsigned slot=os_u16(row+4);
            if (slot>=r->nslots) { r->valid=0;break; }
            const ObjectSoundPair *prop=os_find(r->props,r->nprops,asset_chunk_u32(row));
            if (!prop) continue;
            const unsigned char *place=r->slots+slot*8;
            uint32_t id=(uint32_t)os_u16(place)<<16 | os_u16(place+2);
            if (!os_append(&r->items,&r->nitems,&r->citems,id,prop->value)) { r->valid=0;break; }
        }
    }
    return (tag>>28)==8;
}
static void object_sound_free(ObjectSoundMap *map) { free(map->items);memset(map,0,sizeof *map); }
static int object_sound_parse(const unsigned char *companion,long clen,const unsigned char *stream,long slen,ObjectSoundMap *out) {
    if (!companion || clen<0 || !stream || slen<0 || !out) return 0;
    ObjectSoundRead r={.valid=1};
    int ok=asset_chunks_walk(companion,0,clen,os_companion,&r) && r.valid && r.seen_props==1 && r.seen_slots==1;
    if (ok) ok=os_unique(r.props,r.nprops);
    if (ok) ok=asset_chunks_walk(stream,0,slen,os_stream,&r) && r.valid && os_unique(r.items,r.nitems);
    free(r.props);
    if (!ok) { free(r.items);return 0; }
    *out=(ObjectSoundMap){r.items,r.nitems};return 1;
}
static int object_sound_lookup(const ObjectSoundMap *map,uint32_t placement,uint32_t *hash) {
    if (!map || !hash) return 0;
    const ObjectSoundPair *p=os_find(map->items,map->count,placement);
    if (!p) return 0;
    *hash=p->value;return 1;
}
#endif

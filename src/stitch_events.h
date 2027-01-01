/* Installed collision and passing definitions share one chunk format. */
#ifndef OPENUG2_STITCH_EVENTS_H
#define OPENUG2_STITCH_EVENTS_H
#include "sfx_game.h"
#include "sfx_random.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum {
    STITCH_COLLISIONS=1, STITCH_PASSES=2,
    STITCH_COLLISION_COUNT=289, STITCH_PASS_FIRST=9, STITCH_PASS_COUNT=18,
    STITCH_PASS_LAYERS=4
};

static inline uint16_t stitch_u16(const unsigned char *p) {
    return (uint16_t)(p[0] | (unsigned)p[1]<<8);
}
static inline uint32_t stitch_u32(const unsigned char *p) {
    return stitch_u16(p) | (uint32_t)stitch_u16(p+2)<<16;
}

/* Each layer draws its gain before its pitch. A fixed parameter does
 * not advance the stream. Collisions and passes keep separate seeds. */
static inline void stitch_variation(uint32_t *seed,const SfgLayer *l,int *gain,int *pitch) {
    int variance=l->pitch_variance;
    if (variance<0) variance=-variance;
    *gain=l->gain-(int)sfx_game_random(seed,l->gain_variance);
    *pitch=l->pitch-(int)sfx_game_random(seed,(unsigned)variance);
}

static inline int stitch_pass_ok(const SfgEvent *e) {
    if (e->count<3 || e->count>STITCH_PASS_LAYERS || e->volume>32767) return 0;
    for (unsigned i=0;i<e->count;i++) {
        const SfgLayer *l=&e->layer[i];
        int variance=l->pitch_variance;
        if (variance<0) variance=-variance;
        if (l->bank!=1 || l->sample>=16 || l->gain>32767 || l->gain_variance>l->gain ||
            l->pitch<=variance || l->delay>4000 || l->flags[0]!=5 || l->flags[1]!=1) return 0;
    }
    return 1;
}

static inline int stitch_layers(FILE *f,SfgEvent *e) {
    for (unsigned i=0;i<e->count;i++) {
        unsigned char d[16];
        if (fread(d,1,sizeof d,f)!=sizeof d) return 0;
        SfgLayer *l=&e->layer[i];
        l->sample=d[0]; l->bank=d[1]; l->gain=stitch_u16(d+2);
        l->pitch=stitch_u16(d+4); l->delay=stitch_u16(d+6); l->angle=stitch_u16(d+8);
        l->gain_variance=stitch_u16(d+10); l->pitch_variance=(int16_t)stitch_u16(d+12);
        l->flags[0]=d[14]; l->flags[1]=d[15];
    }
    return 1;
}

/* Return only complete groups. An unsupported passing layer must not
 * silence valid impacts. A broken chunk boundary invalidates the file. */
static inline unsigned stitch_collect(FILE *f,SfgEvent *collisions,SfgEvent *passes) {
    if (!f || fseek(f,0,SEEK_END)) return 0;
    long size=ftell(f);
    if (size<0 || fseek(f,0,SEEK_SET)) return 0;
    unsigned cc=0,pc=0;
    int cok=collisions!=NULL,pok=passes!=NULL;
    unsigned char head[8],event[20];
    for (long pos=0;pos<size;) {
        if (size-pos<8 || fread(head,1,8,f)!=8) return 0;
        pos+=8;
        uint32_t len=stitch_u32(head+4);
        if (len>64u*1024u*1024u || len>(unsigned long)(size-pos)) return 0;
        pos+=(long)len;
        if (stitch_u32(head)!=0x8003b500u) {
            if (fseek(f,(long)len,SEEK_CUR)) return 0;
            continue;
        }
        while (len) {
            if (len<36 || fread(head,1,8,f)!=8 || stitch_u32(head)!=0x3b502u ||
                stitch_u32(head+4)!=20 || fread(event,1,20,f)!=20 || fread(head,1,8,f)!=8) return 0;
            len-=36;
            unsigned id=stitch_u16(event+6),kind=event[8],n=event[9];
            uint32_t bytes=stitch_u32(head+4);
            if (stitch_u32(head)!=0x3b503u || bytes!=n*16u || bytes>len) return 0;
            len-=bytes;
            SfgEvent *target=NULL;
            if (cok && kind==0) {
                if (id>=STITCH_COLLISION_COUNT || n>SFG_EVENT_LAYERS || collisions[id].valid) cok=0;
                else { target=&collisions[id]; cc++; }
            } else if (pok && kind==1 && id>=STITCH_PASS_FIRST && id<STITCH_PASS_FIRST+STITCH_PASS_COUNT) {
                id-=STITCH_PASS_FIRST;
                if (n>STITCH_PASS_LAYERS || passes[id].valid) pok=0;
                else { target=&passes[id]; pc++; }
            }
            if (!target) {
                if (fseek(f,(long)bytes,SEEK_CUR)) return 0;
                continue;
            }
            target->name_hash=stitch_u32(event);
            target->volume=stitch_u16(event+4);
            target->count=(uint8_t)n;
            if (!stitch_layers(f,target)) return 0;
            if (kind==1 && !stitch_pass_ok(target)) pok=0;
            target->valid=1;
        }
    }
    if (ferror(f)) return 0;
    return (cok && cc==STITCH_COLLISION_COUNT ? STITCH_COLLISIONS : 0u) |
           (pok && pc==STITCH_PASS_COUNT ? STITCH_PASSES : 0u);
}

static inline unsigned stitch_read(FILE *f,SfgEvent *collisions,SfgEvent *passes) {
    size_t cn=sizeof(SfgEvent)*STITCH_COLLISION_COUNT,pn=sizeof(SfgEvent)*STITCH_PASS_COUNT;
    if (collisions && passes) {
        uintptr_t a=(uintptr_t)collisions,b=(uintptr_t)passes;
        if ((a<=b && b-a<cn) || (b<a && a-b<pn)) return 0;
    }
    if (collisions) memset(collisions,0,cn);
    if (passes) memset(passes,0,pn);
    unsigned flags=stitch_collect(f,collisions,passes);
    if (collisions && !(flags&STITCH_COLLISIONS)) memset(collisions,0,cn);
    if (passes && !(flags&STITCH_PASSES)) memset(passes,0,pn);
    return flags;
}
#endif

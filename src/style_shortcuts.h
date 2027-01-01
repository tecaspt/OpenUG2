/* The route manager owns each shortcut once, shared by the local drivers. */
#ifndef OPENUG2_STYLE_SHORTCUTS_H
#define OPENUG2_STYLE_SHORTCUTS_H
#include "drift_route.h"
#include <stdlib.h>

typedef struct {
    unsigned char *records;
    size_t bytes;
} StyleShortcuts;

static inline void style_shortcuts_free(StyleShortcuts *s) {
    if(!s)return;
    free(s->records);
    *s=(StyleShortcuts){0};
}

static inline void style_shortcuts_reset(StyleShortcuts *s) {
    if(!s)return;
    for(size_t at=0;at<s->bytes;at+=rr_drift_route_u16(s->records+at+0x42))
        s->records[at+0x1a]=s->records[at+0x1b]=0;
}

/* Validate a whole region chunk before appending any of its type-11 polygons.
   Only private copies of those records carry claim state. */
static inline int style_shortcuts_add(StyleShortcuts *s,const unsigned char *data,size_t bytes) {
    if(!s || (bytes && !data))return 0;
    size_t extra=0;
    for(size_t at=0;at<bytes;) {
        if(bytes-at<0x44)return 0;
        const unsigned char *row=data+at;
        int n=(int16_t)rr_drift_route_u16(row+0x40);
        int size=(int16_t)rr_drift_route_u16(row+0x42);
        if(size<0x44 || (size_t)size>bytes-at || n<0 || n>(size-0x44)/8)return 0;
        if(rr_drift_route_u32(row)==11) {
            if(n<3)return 0;
            for(int k=0;k<2;k++) {
                float lo=rr_drift_route_f32(row+0x20+4*k),hi=rr_drift_route_f32(row+0x28+4*k);
                if(!isfinite(lo) || !isfinite(hi) || lo>hi)return 0;
            }
            for(int k=0;k<2*n;k++)
                if(!isfinite(rr_drift_route_f32(row+0x44+4*k)))return 0;
            extra+=(size_t)size;
        }
        at+=(size_t)size;
    }
    if(!extra)return 1;
    if(extra>SIZE_MAX-s->bytes)return 0;
    unsigned char *records=realloc(s->records,s->bytes+extra);
    if(!records)return 0;
    s->records=records;
    for(size_t at=0;at<bytes;) {
        size_t size=rr_drift_route_u16(data+at+0x42);
        if(rr_drift_route_u32(data+at)==11) {
            unsigned char *dst=records+s->bytes;
            memcpy(dst,data+at,size);
            dst[0x1a]=dst[0x1b]=0;
            s->bytes+=size;
        }
        at+=size;
    }
    return 1;
}

/* Match the first containing polygon even if it has already been claimed.
   The original marks it before testing whether this mode enables row 20. */
static inline int style_shortcuts_claim(StyleShortcuts *s,const float point[2]) {
    size_t at;
    if(!s || !s->bytes || !rr_route_region(s->records,s->bytes,11,12,point,&at) ||
       at==SIZE_MAX || rr_drift_route_u16(s->records+at+0x1a))return 0;
    s->records[at+0x1a]=1;
    return 1;
}
#endif

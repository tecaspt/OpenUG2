#include "road_sectors.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static uint16_t u16(const unsigned char *p) { return (uint16_t)(p[0] | (unsigned)p[1]<<8); }
static uint32_t u32(const unsigned char *p) { return (uint32_t)u16(p) | (uint32_t)u16(p+2)<<16; }
static float f32(const unsigned char *p) { uint32_t u=u32(p); float f; memcpy(&f,&u,4); return f; }
void road_sectors_free(RoadSectors *r) {
    if (!r) return;
    free(r->sectors); free(r->segments); memset(r,0,sizeof *r);
}
int road_sectors_parse(RoadSectors *out, const void *chunk, size_t size) {
    const unsigned char *p=chunk;
    RoadSectors r={0};
    if (!out || !p || out->sectors || out->segments || out->sector_count || out->segment_count ||
        size<8 || u32(p)!=0x34121 || u32(p+4)!=size-8) return 0;
    size_t pos=8;
    while (pos<size) {
        if (size-pos<0x8c) return 0;
        int count=(int16_t)u16(p+pos+0x34);
        if (count<0 || (size_t)count>(size-pos-0x8c)/0x38) return 0;
        r.sector_count++; r.segment_count+=(size_t)count;
        pos+=0x8c+(size_t)count*0x38;
    }
    if (r.sector_count>SIZE_MAX/sizeof *r.sectors || r.segment_count>SIZE_MAX/sizeof *r.segments) return 0;
    if (r.sector_count && !(r.sectors=calloc(r.sector_count,sizeof *r.sectors))) return 0;
    if (r.segment_count && !(r.segments=calloc(r.segment_count,sizeof *r.segments))) { road_sectors_free(&r); return 0; }
    pos=8; size_t segment=0;
    for (size_t i=0;i<r.sector_count;i++) {
        RoadSector *s=&r.sectors[i]; const unsigned char *q=p+pos;
        s->id=u16(q+0xa); s->segment_count=u16(q+0x34); s->first_segment=segment;
        s->type=u32(q+0x0c); s->flags=u32(q+0x70);
        for (int k=0;k<8;k++) if (q[0x84+k]) s->has_lanes=1;
        s->min_x=f32(q+0x60); s->min_y=f32(q+0x64); s->max_x=f32(q+0x68); s->max_y=f32(q+0x6c);
        if (!isfinite(s->min_x)||!isfinite(s->min_y)||!isfinite(s->max_x)||!isfinite(s->max_y)) goto fail;
        for (size_t j=0;j<s->segment_count;j++) {
            const unsigned char *v=q+0x8c+j*0x38; RoadSegment *t=&r.segments[segment++];
            t->flags=u32(v+0x0c); t->connection[0]=u16(v+0x1c); t->connection[1]=u16(v+0x1e);
            t->x=f32(v); t->y=f32(v+4); t->z=(int16_t)u16(v+0x12)/8.0f;
            t->race_distance=f32(v+8);
            t->length=u16(v+0x10)/256.0f; t->left_width=u16(v+0x14)/256.0f; t->right_width=u16(v+0x16)/256.0f;
            t->dir_x=(int16_t)u16(v+0x18)/32767.0f; t->dir_y=(int16_t)u16(v+0x1a)/32767.0f;
            memcpy(&t->slope_lateral,v+0x20,1); memcpy(&t->slope_longitudinal,v+0x21,1);
            memcpy(t->line,v+0x22,sizeof t->line);
            t->speed[0]=v[0x2c]; t->speed[1]=v[0x2d];
            if (!isfinite(t->x)||!isfinite(t->y)) goto fail;
        }
        pos+=0x8c+s->segment_count*0x38;
    }
    *out=r; return 1;
fail:
    road_sectors_free(&r); return 0;
}

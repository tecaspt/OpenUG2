/* Resolve nonmusical city event streams from supplied metadata. */
#ifndef OPENUG2_CITY_AMBIENCE_CATALOG_H
#define OPENUG2_CITY_AMBIENCE_CATALOG_H
#include "music_index.h"
#include <limits.h>
#include <stdlib.h>
#include "pe_image.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define CITY_AMBIENCE_ZONES 31
typedef struct { int ready, stream[CITY_AMBIENCE_ZONES]; } CityAmbienceCatalog;
static inline int city_ambience_span(size_t n,size_t at,size_t len) { return at<=n && len<=n-at; }
static inline int city_ambience_catalog(CityAmbienceCatalog *out,const MusicFile *music,
                                       const unsigned char *mpf,size_t n,const unsigned char *exe,size_t length) {
    if (!out) return 0;
    *out=(CityAmbienceCatalog){0};
    if (!music || !mpf || !exe || music->nsongs<=0 || music->nsongs>=music->nstreams ||
        music->nstreams<1 || music->nstreams>MUSIC_MAX_STREAMS) return 0;
    /* Read only the installed zone references. No embedded fallback. */
    const unsigned char *pairs=pe_at(exe,length,0x7ecc10u,CITY_AMBIENCE_ZONES*8);
    if (!pairs) return 0;
    for (int i=0;i<music->nsongs;i++) if (music->song_stream[i]<0 || music->song_stream[i]>=music->nstreams) return 0;
    MusicIndex index;
    if (!music_index_open(&index,mpf,n,music->nstreams)) return 0;
    unsigned events=mpf[15];
    if (events<=(unsigned)music->nsongs || (events-music->nsongs)%2) return 0;
    size_t commands_begin=index.events_at+(size_t)events*2;
    CityAmbienceCatalog result={0};
    for (int z=0;z<CITY_AMBIENCE_ZONES;z++) {
        result.stream[z]=-1;
        uint32_t first=pe_u32(pairs+8*z), second=pe_u32(pairs+8*z+4);
        if (first==UINT32_MAX && second==UINT32_MAX) continue;
        if (first<(uint32_t)music->nsongs || first>=events || second!=first+1 || second>=events ||
            (first-(unsigned)music->nsongs)%2) return 0;
        unsigned base=0;
        for (int kind=0;kind<2;kind++) {
            unsigned id=kind?second:first;
            size_t event=(size_t)music_index_u16(mpf+index.events_at+2*id)*4;
            if (event<commands_begin || !city_ambience_span(index.sections_at,event,16)) return 0;
            unsigned commands=mpf[event+14]&63;
            if (music_index_u16(mpf+event+12)!=id || commands!=(unsigned)(kind?2:1) ||
                !city_ambience_span(index.sections_at,event,16+(size_t)commands*16)) return 0;
            if (!kind && pe_u32(mpf+event+24)!=0x400) return 0;
            unsigned current=music_index_u16(mpf+event+28);
            if (!kind) base=current; else if (current!=base) return 0;
        }
        if (base>=index.nodes || index.nodes-base<3) return 0;
        /* Start, control and data nodes in the ambience family. */
        unsigned section=0;
        for (unsigned j=0;j<3;j++) {
            const uint8_t *node=music_index_node(&index,base+j);
            if (!node || music_index_u16(node+2)!=0x40) return 0;
            unsigned value=music_index_u16(node);
            if ((j==0 && value!=0) || (j==1 && value!=0xffff) || (j==2 && !value)) return 0;
            if (j==2) section=value-1;
        }
        if (section>=(unsigned)music->nstreams) return 0;
        for (int i=0;i<music->nsongs;i++) if ((unsigned)music->song_stream[i]==section) return 0;
        result.stream[z]=(int)section;
        result.ready=1;
    }
    if (!result.ready) return 0;
    *out=result; return 1;
}
/* Startup only. The decoder seeks independently for every block. */
static inline int city_ambience_catalog_read(CityAmbienceCatalog *out,MusicFile *music,
                                            const unsigned char *exe,size_t length) {
    if (!out) return 0;
    *out=(CityAmbienceCatalog){0};
    if (!music || !music->f || !exe || music->mpf_size<36 || music->mpf_size>65536) return 0;
#if LONG_MAX < UINT32_MAX
    if (music->mpf_off>(uint32_t)LONG_MAX) return 0;
#endif
    size_t bytes=music->mpf_size;
    unsigned char *mpf=malloc(bytes);
    if (!mpf) return 0;
    int ok=!fseek(music->f,(long)music->mpf_off,SEEK_SET) && fread(mpf,1,bytes,music->f)==bytes &&
           city_ambience_catalog(out,music,mpf,bytes,exe,length);
    free(mpf);
    return ok;
}

static inline int city_ambience_stream(const CityAmbienceCatalog *catalog,int zone) {
    return catalog && catalog->ready && zone>=0 && zone<CITY_AMBIENCE_ZONES ? catalog->stream[zone] : -1;
}
#endif

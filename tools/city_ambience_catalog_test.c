/* Synthetic event catalogue checks; optional installed metadata takes ROOT EXE. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "city_ambience_catalog.h"
#include "city_ambience_map.h"
#include "music_player.h"
#define PE_SIZE 0x1200
#define MPF_SIZE 0xe8
#define PAIRS 0xe10
#define INDEX 0x70
static unsigned char pe[PE_SIZE], mpf[MPF_SIZE];
static MusicFile music;
static void u16(unsigned char *p,unsigned v) { p[0]=(unsigned char)v; p[1]=(unsigned char)(v>>8); }
static void u32(unsigned char *p,uint32_t v) { for(int i=0;i<4;i++) p[i]=(unsigned char)(v>>(8*i)); }
static void fixture(void) {
    memset(pe,0,sizeof pe); memset(mpf,0,sizeof mpf); memset(&music,0,sizeof music);
    memcpy(pe,"MZ",2); u32(pe+60,0x80); memcpy(pe+0x80,"PE\0\0",4);
    u16(pe+0x86,1); u16(pe+0x94,0xe0); u32(pe+0x80+24+28,0x400000);
    u32(pe+0x178+12,0x3ec000); u32(pe+0x178+16,0x1000); u32(pe+0x178+20,0x200);
    for(int z=0;z<CITY_AMBIENCE_ZONES;z++) { u32(pe+PAIRS+8*z,UINT32_MAX); u32(pe+PAIRS+8*z+4,UINT32_MAX); }
    u32(pe+PAIRS,1); u32(pe+PAIRS+4,2);
    music.nsongs=1; music.nstreams=3; music.song_stream[0]=0;
    memcpy(mpf,"xDFP",4); mpf[4]=4; mpf[15]=3; u16(mpf+18,3);
    u16(mpf+32,0x40/4); u16(mpf+34,0x50/4); u16(mpf+36,0x60/4);
    for(int j=0;j<3;j++) u16(mpf+0x40+j*16+2,0x40);
    u16(mpf+0x50,0xffff); u16(mpf+0x60,2);
    u16(mpf+INDEX+2,0x80/4); u16(mpf+INDEX+4,0xa0/4);
    u16(mpf+0x80+12,1); mpf[0x80+14]=1; u32(mpf+0x80+24,0x400); u16(mpf+0x80+28,0);
    u16(mpf+0xa0+12,2); mpf[0xa0+14]=2; u16(mpf+0xa0+28,0);
}
static void rejected(void) {
    CityAmbienceCatalog c; memset(&c,0x55,sizeof c);
    assert(!city_ambience_catalog(&c,&music,mpf,sizeof mpf,pe,sizeof pe));
    assert(!c.ready && city_ambience_stream(&c,0)==-1);
}
static void synthetic(void) {
    CityAmbienceCatalog c; fixture();
    assert(city_ambience_catalog(&c,&music,mpf,sizeof mpf,pe,sizeof pe));
    assert(city_ambience_stream(&c,0)==1 && city_ambience_stream(&c,1)==-1);
    assert(city_ambience_stream(&c,-1)==-1 && city_ambience_stream(&c,31)==-1 && city_ambience_stream(NULL,0)==-1);
    for(size_t n=0;n<MPF_SIZE;n++) {
        assert(!city_ambience_catalog(&c,&music,mpf,n,pe,sizeof pe) && !c.ready);
    }
    fixture(); assert(!city_ambience_catalog(&c,&music,mpf,sizeof mpf,pe,PAIRS+7));
    fixture(); pe[0]=0; rejected();
    fixture(); mpf[4]=3; rejected();
    fixture(); u32(pe+PAIRS+4,1); rejected();
    fixture(); u32(pe+PAIRS,UINT32_MAX); rejected();
    fixture(); u32(pe+PAIRS+4,UINT32_MAX); u32(pe+PAIRS,UINT32_MAX); rejected();
    fixture(); u32(mpf+0x80+24,0); rejected();
    fixture(); mpf[0xa0+14]=1; rejected();
    fixture(); u16(mpf+0xa0+28,1); rejected();
    fixture(); u16(mpf+0x80+12,0); rejected();
    fixture(); u16(mpf+0x40+2,0x41); rejected();
    fixture(); u16(mpf+0x50,0); rejected();
    fixture(); u16(mpf+0x60,0); rejected();
    fixture(); u16(mpf+0x60,1); rejected(); /* song stream */
    fixture(); u16(mpf+0x60,4); rejected(); /* past stream count */
    fixture(); u16(mpf+32+4,0xffff); rejected();
    fixture(); u16(mpf+INDEX+2,0x40/4); rejected(); /* overlaps node table */
    fixture(); music.song_stream[0]=music.nstreams; rejected();
    fixture(); assert(!city_ambience_catalog_read(&c,&music,pe,sizeof pe) && !c.ready);
    fixture(); assert(!city_ambience_catalog(&c,NULL,mpf,sizeof mpf,pe,sizeof pe));
    fixture(); assert(!city_ambience_catalog(&c,&music,mpf,sizeof mpf,NULL,0));
}
static unsigned char *read_file(const char *path,size_t *size) {
    FILE *f=fopen(path,"rb"); if(!f) return NULL;
    if(fseek(f,0,SEEK_END)) { fclose(f); return NULL; }
    long n=ftell(f); if(n<=0) { fclose(f); return NULL; }
    rewind(f); unsigned char *data=malloc((size_t)n); assert(data);
    if(fread(data,1,(size_t)n,f)!=(size_t)n) { free(data); fclose(f); return NULL; }
    fclose(f); *size=(size_t)n; return data;
}
static void check_tracks(const char *root,const CityAmbienceCatalog *c) {
    const char *tracks="ABCDFGHR";
    unsigned char seen[CITY_AMBIENCE_ZONES]={0};
    int total=0;
    for(;*tracks;tracks++) {
        char path[1024];
        int n=snprintf(path,sizeof path,"%s/TRACKS/L4R%c.BUN",root,*tracks);
        assert(n>0 && (size_t)n<sizeof path);
        size_t size=0;
        unsigned char *data=read_file(path,&size);
        CityAmbienceMap m;
        assert(data && city_ambience_map_load(&m,data,(long)size));
        for(unsigned i=0;i<m.zone.rows;i++) {
            int zone=(int32_t)asset_chunk_u32(m.zone.values+4*i);
            assert(city_ambience_stream(c,zone)>=0);
            if(!seen[zone]++) total++;
        }
        free(data);
    }
    assert(total==17);
}
static void check_playback(const char *root,const unsigned char *exe,size_t length,const CityAmbienceCatalog *c) {
    MusicPlayer *p=music_player_create(root,44100);
    assert(p && music_player_city_bind(p,exe,length));
    music_player_scene(p,MUSIC_WORLD,0,1,1);
    assert(music_player_city_active(p));
    unsigned char seen[MUSIC_MAX_STREAMS]={0};
    int total=0;
    for (int z=0;z<CITY_AMBIENCE_ZONES;z++) {
        int section=city_ambience_stream(c,z);
        if (section<0 || seen[section]++) continue;
        int16_t out[2*1024]={0};
        music_player_city_frame(p,z,1,.25f);
        assert(!music_player_render_stereo(p,out,1024,0)); /* old frames discarded */
        int audible=0;
        for (int b=0;b<44;b++) {
            music_player_pump(p);
            memset(out,0,sizeof out);
            assert(music_player_render_stereo(p,out,1024,0));
            for (int i=0;i<2048;i++) if (out[i]) audible=1;
        }
        unsigned serial;
        assert(audible && music_player_song(p,&serial)==-1 && !serial);
        total++;
    }
    assert(total==16);
    printf("installed city playback: %d sections with game music muted\n",total);
    music_player_destroy(p);
}
static void installed(const char *root,const char *exe_path) {
    MusicFile m; assert(music_open(&m,root));
    size_t exe_size=0; unsigned char *exe=read_file(exe_path,&exe_size); assert(exe);
    CityAmbienceCatalog c; assert(city_ambience_catalog_read(&c,&m,exe,exe_size));
    int count=0; for(int z=0;z<CITY_AMBIENCE_ZONES;z++) if(city_ambience_stream(&c,z)>=0) count++;
    unsigned char seen[MUSIC_MAX_STREAMS]={0}; int unique=0;
    for(int z=0;z<CITY_AMBIENCE_ZONES;z++) {
        int stream=city_ambience_stream(&c,z);
        if(stream<0) continue;
        assert(stream<m.nstreams);
        for(int i=0;i<m.nsongs;i++) assert(stream!=music_song_stream(&m,i));
        if(!seen[stream]++) unique++;
    }
    assert(count==27 && unique==16);
    check_tracks(root,&c);
    check_playback(root,exe,exe_size,&c);
    printf("installed ambience zones %d of %d, %d distinct sections\n",count,CITY_AMBIENCE_ZONES,unique);
    free(exe); music_close(&m);
}
int main(int argc,char **argv) {
    synthetic();
    if(argc==3) installed(argv[1],argv[2]);
    else if(argc!=1) { fprintf(stderr,"usage: %s [DATAROOT EXE]\n",argv[0]); return 2; }
    puts("city ambience catalogue checks passed"); return 0;
}

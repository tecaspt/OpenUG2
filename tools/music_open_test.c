/* File-index regressions use an isolated archive with no audio payload. */
#define _POSIX_C_SOURCE 200809L
#undef NDEBUG
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "music.h"

enum { MUS_OFF=128, MPF_OFF=160, MPF_SIZE=0x44, VIV_SIZE=512 };
enum { MPF_OK, MPF_BAD_TABLE, MPF_BAD_COUNT, MPF_BAD_OFFSET, MPF_EARLY_NODE, MPF_LATE_NODE,
       MPF_SHORT_TABLE, MPF_BAD_SONG, MPF_BAD_LENGTH, MPF_BAD_VERSION };
static unsigned char viv[VIV_SIZE];
static void be32(unsigned char *p,uint32_t v) { p[0]=v>>24;p[1]=v>>16;p[2]=v>>8;p[3]=v; }
static void le32(unsigned char *p,uint32_t v) { p[0]=v;p[1]=v>>8;p[2]=v>>16;p[3]=v>>24; }
static void le16(unsigned char *p,uint16_t v) { p[0]=v;p[1]=v>>8; }
static size_t viv_entry(size_t p,uint32_t off,uint32_t size,const char *name) {
    be32(viv+p,off);be32(viv+p+4,size);size_t n=strlen(name)+1;memcpy(viv+p+8,name,n);return p+8+n;
}
static void archive(const char *root,int variant,uint32_t schl_size) {
    memset(viv,0,sizeof viv);memcpy(viv,"BIG4",4);be32(viv+8,2);
    size_t p=viv_entry(16,MUS_OFF,16,"pfdata/MusicSFx.mus");
    (void)viv_entry(p,MPF_OFF,MPF_SIZE,"pfdata/MusicSFx.mpf");
    memcpy(viv+MUS_OFF,"SCHl",4);le32(viv+MUS_OFF+4,schl_size);
    memcpy(viv+MUS_OFF+8,"SCEl",4);le32(viv+MUS_OFF+12,8);
    unsigned char *d=viv+MPF_OFF;memcpy(d,"xDFP",4);d[4]=4;le16(d+0x12,1);
    le16(d+0x20,10);unsigned char *node=d+40;le16(node,1);
    memcpy(node+2,"\x20\x00\x00\x10\x10\x04",6);
    size_t table=MPF_SIZE-8;le32(d+table,0);le32(d+table+4,1);
    if(variant==MPF_BAD_TABLE)le32(d+table,1);
    if(variant==MPF_BAD_COUNT) { le16(d+0x12,2);le16(d+0x22,0xffff); }
    if(variant==MPF_BAD_OFFSET)le16(d+0x20,0xffff);
    if(variant==MPF_EARLY_NODE)le16(d+0x20,6);
    if(variant==MPF_LATE_NODE)le16(d+0x20,12); /* only twelve bytes precede the directory */
    if(variant==MPF_SHORT_TABLE)be32(viv+p+4,MPF_SIZE-4);
    if(variant==MPF_BAD_SONG)le16(node,2);
    if(variant==MPF_BAD_LENGTH)le32(d+table+4,UINT32_MAX);
    if(variant==MPF_BAD_VERSION)d[4]=3;
    char path[512];assert(snprintf(path,sizeof path,"%s/SDATA/sdat.viv",root)<(int)sizeof path);
    FILE *f=fopen(path,"wb");assert(f);assert(fwrite(viv,1,sizeof viv,f)==sizeof viv);assert(!fclose(f));
}
static void metadata_cases(const char *root) {
    MusicFile m;
    archive(root,MPF_OK,8);assert(music_open(&m,root));
    assert(m.nstreams==1 && m.stream_off[0]==0 && m.nsongs==1 && music_song_stream(&m,0)==0 && m.stream_len[0]==32);
    music_close(&m);
    for(int variant=MPF_BAD_TABLE;variant<=MPF_BAD_VERSION;variant++) {
        archive(root,variant,8);assert(music_open(&m,root));
        assert(m.nstreams==1 && m.nsongs==0 && m.stream_len[0]==0);music_close(&m);
    }
    archive(root,MPF_OK,32);assert(!music_open(&m,root));assert(m.nstreams==0 && !m.f);music_close(&m);
}
int main(void) {
    char dir[]="build/scratch/music-open-XXXXXX";assert(mkdtemp(dir));
    char sdata[512];assert(snprintf(sdata,sizeof sdata,"%s/SDATA",dir)<(int)sizeof sdata);assert(!mkdir(sdata,0700));
    metadata_cases(dir);
    char path[512];assert(snprintf(path,sizeof path,"%s/sdat.viv",sdata)<(int)sizeof path);
    assert(!unlink(path));assert(!rmdir(sdata));assert(!rmdir(dir));
    puts("stream index checks passed");
    return 0;
}

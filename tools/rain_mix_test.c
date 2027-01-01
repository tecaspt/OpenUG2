#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rain_mix.h"

static void put32(unsigned char *p,uint32_t v) {
    for(int i=0;i<4;i++) p[i]=(unsigned char)(v>>(8*i));
}
static size_t refs_at(const unsigned char *d,size_t n,unsigned section,unsigned key,unsigned refs) {
    uint32_t count; size_t left;
    const unsigned char *p=ops_section(d,n,1,section,&count,&left);
    unsigned header=section==4?3:2;
    for(uint32_t i=0;p && i<count;i++) {
        assert(left>=header);
        uint32_t id=ops_u32(p),words=header+((id>>16)&255);
        assert(words<=left);
        if((id&255)==key) {
            assert(words==header+refs);
            return (size_t)(p+4*header-d);
        }
        p+=4*words; left-=words;
    }
    assert(0);
    return 0;
}
static void failure(const unsigned char *d,size_t n) {
    RainMix out,before; memset(&before,0x53,sizeof before); out=before;
    assert(!rain_mix_parse(d,n,&out));
    assert(!memcmp(&out,&before,sizeof out));
}
static void bad_word(unsigned char *copy,const unsigned char *d,size_t n,size_t at,uint32_t value) {
    assert(at<=n && n-at>=4);
    memcpy(copy,d,n);
    put32(copy+at,value);
    failure(copy,n);
}
static void malformed(const unsigned char *d,size_t n,const RainMix *m) {
    unsigned char *copy=malloc(n); assert(copy);
    size_t off=refs_at(d,n,4,12,7);
    memcpy(copy,d,n);
    put32(copy+off,ops_u32(d+off+4)); put32(copy+off+4,ops_u32(d+off));
    RainMix swapped;
    assert(rain_mix_parse(copy,n,&swapped) && swapped.base==m->base && swapped.speed==m->speed);
    failure(d,off+24);
    for(int i=0;i<7;i++) {
        uint32_t ref=ops_u32(d+off+4*i);
        bad_word(copy,d,n,off+4*i,0);
        bad_word(copy,d,n,off+4*i,ops_u32(d+off+4*((i+1)%7)));
        if((ref>>24)==0xb2) {
            uint32_t rows; size_t words;
            const unsigned char *z=ops_section(d,n,(ref>>16)&255,6,&rows,&words);
            assert(z && rows<=words/7 && (ref&255)<rows);
            size_t row=(size_t)(z-d)+28*(ref&255);
            bad_word(copy,d,n,row+12,0);
            bad_word(copy,d,n,row+16,0);
            bad_word(copy,d,n,row+24,0xafff);
        }
    }
    for(unsigned bus=0;bus<=4;bus+=4) {
        size_t at=refs_at(d,n,3,bus,2);
        bad_word(copy,d,n,at,ops_u32(d+at+4));
        bad_word(copy,d,n,at+4,0);
    }
    unsigned count;
    const unsigned char *list=mix_voice_list(d,n,1,12,&count);
    assert(list && count==2);
    size_t trim=(size_t)(list-d);
    bad_word(copy,d,n,trim,ops_u32(list+4));
    bad_word(copy,d,n,trim,(ops_u32(list)&0xffff0000u)|10);
    bad_word(copy,d,n,trim,0xe012fffe);
    free(copy);
}

static void controls(const RainMix *m,int boosted,int normal) {
    RainMixState s={0};
    RainMixInput in={.master=1,.effects=1,.engine=1,.boosted=boosted,.zone=WIND_OPEN};
    RainLevels idle=rain_mix_tick(m,&s,in,1.f/60);
    assert(idle.chase>0 && idle.mounted>idle.chase);
    if(normal) assert(idle.chase==1831 && idle.mounted==2177);
    in.speed_mps=30;
    RainLevels fast=rain_mix_tick(m,&s,in,1.f/60);
    assert(fast.chase>0 && fast.chase<idle.chase);
    in.speed_mps=-100;
    assert(rain_mix_tick(m,&s,in,1.f/60).chase==fast.chase);
    in.speed_mps=NAN;
    assert(rain_mix_tick(m,&s,in,NAN).mounted==idle.mounted);
    in.speed_mps=0; in.effects=.5f;
    assert(rain_mix_tick(m,&s,in,.02f).chase<idle.chase);
    in.effects=0;
    assert(!rain_mix_tick(m,&s,in,.02f).mounted);
    in.effects=1; in.master=0;
    assert(!rain_mix_tick(m,&s,in,.02f).chase);
    in.master=1; in.zone=WIND_TUNNEL;
    assert(!rain_mix_tick(m,&s,in,1).mounted);
    in.zone=WIND_OPEN;
    assert(rain_mix_tick(m,&s,in,1).chase==idle.chase);
    in.zone=WIND_OVERPASS;
    RainLevels covered=rain_mix_tick(m,&s,in,1);
    assert(covered.chase>0 && covered.mounted<idle.mounted);
    in.zone=WIND_OPEN;
    assert(rain_mix_tick(m,&s,in,1).mounted==idle.mounted);
    in.duck=1; in.duck_level=32767;
    assert(rain_mix_tick(m,&s,in,1).chase<idle.chase);
    in.duck=0;
    rain_mix_tick(m,&s,in,1);
    assert(rain_mix_tick(m,&s,in,1).chase==idle.chase);
    printf("rain destinations at rest %d/%d and at speed %d/%d\n",
           idle.chase,idle.mounted,fast.chase,fast.mounted);
}
static void verify_map(const char *root,const char *suffix,int base,int boosted) {
    char path[1024];
    int k=snprintf(path,sizeof path,"%s/SOUND/MIXMAPS/MAPOUTPUT%s.mxb",root,suffix);
    assert(k>0 && (size_t)k<sizeof path);
    FILE *f=fopen(path,"rb"); assert(f && !fseek(f,0,SEEK_END));
    long end=ftell(f); assert(end>0 && !fseek(f,0,SEEK_SET));
    size_t n=(size_t)end; unsigned char *d=malloc(n);
    assert(d && fread(d,1,n,f)==n); fclose(f);
    RainMix m; assert(rain_mix_parse(d,n,&m));
    assert(m.loaded && m.base==base && m.trim[0]<m.trim[1] && m.trim[1]<0);
    assert(m.master<0 && m.speed<0 && m.mode>0 && m.duck.amount<0);
    for(int i=0;i<WIND_ZONES;i++) assert(m.zone[i].attack && m.zone[i].release);
    for(size_t z=0;z<0x34;z++) failure(d,z);
    malformed(d,n,&m);
    controls(&m,boosted,!*suffix);
    free(d);
}
int main(void) {
    RainMix m={0}; RainMixState s={0}; RainMixInput in={0};
    assert(!rain_mix_tick(&m,&s,in,.02f).chase);
    failure(NULL,0);
    assert(!rain_mix_parse((const unsigned char *)"",1,NULL));
    const char *root=getenv("OPENUG2_DATA");
    if(root && *root) {
        verify_map(root,"",-1800,0);
        verify_map(root,"DFT",-1800,1);
        verify_map(root,"DRG",-2100,1);
        verify_map(root,"URL",-2100,0);
    }
    puts("rain mix passed"); return 0;
}

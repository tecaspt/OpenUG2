#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stitch_events.h"
static void u16(unsigned char *p,unsigned v) {p[0]=(unsigned char)v;p[1]=(unsigned char)(v>>8);}
static void u32(unsigned char *p,uint32_t v) {for(int i=0;i<4;i++)p[i]=(unsigned char)(v>>(8*i));}
static void word(FILE *f,uint32_t tag,uint32_t size) {unsigned char h[8];u32(h,tag);u32(h+4,size);assert(fwrite(h,1,8,f)==8);}
static void record(FILE *f,int id,int kind,int layers,int bad) {
    unsigned char e[20]={0},l[16]={0};u32(e,123);u16(e+4,30000);u16(e+6,(unsigned)id);e[8]=(unsigned char)kind;e[9]=(unsigned char)layers;
    word(f,0x3b502,20);assert(fwrite(e,1,20,f)==20);word(f,0x3b503,(uint32_t)layers*16);
    for(int i=0;i<layers;i++) {
        memset(l,0,sizeof l);l[0]=(unsigned char)(bad?16:i);l[1]=1;u16(l+2,30000);u16(l+4,4096);u16(l+6,200);
        u16(l+10,100);u16(l+12,50);l[14]=5;l[15]=1;assert(fwrite(l,1,16,f)==16);
    }
}
static FILE *fixture(int collisions,int passes,int duplicate,int bad,int trailing) {
    FILE *f=tmpfile();assert(f);
    int pass_layers=passes*3;
    word(f,0x8003b500u,(uint32_t)(collisions*36+passes*36+pass_layers*16));
    for(int i=0;i<collisions;i++)record(f,(duplicate==1 && i==collisions-1)?0:i,0,0,0);
    for(int i=0;i<passes;i++)record(f,STITCH_PASS_FIRST+((duplicate==2 && i==passes-1)?0:i),1,3,bad && i==0);
    if(trailing) assert(fputc(0,f)!=EOF);
    return f;
}
static void tests(void) {
    SfgEvent collisions[STITCH_COLLISION_COUNT],passes[STITCH_PASS_COUNT];FILE *f;
    f=fixture(289,18,0,0,0);assert(stitch_read(f,collisions,passes)==3);
    assert(collisions[288].valid && passes[17].count==3 && passes[0].layer[0].pitch==4096);fclose(f);
    f=fixture(288,18,0,0,0);assert(stitch_read(f,collisions,passes)==STITCH_PASSES && !collisions[0].valid && passes[0].valid);fclose(f);
    f=fixture(289,17,0,0,0);assert(stitch_read(f,collisions,passes)==STITCH_COLLISIONS && !passes[0].valid);fclose(f);
    f=fixture(289,18,1,0,0);assert(stitch_read(f,collisions,passes)==STITCH_PASSES && !collisions[0].valid);fclose(f);
    f=fixture(289,18,2,0,0);assert(stitch_read(f,collisions,passes)==STITCH_COLLISIONS && !passes[0].valid);fclose(f);
    f=fixture(289,18,0,1,0);assert(stitch_read(f,collisions,passes)==STITCH_COLLISIONS && !passes[0].valid);fclose(f);
    f=fixture(289,18,0,0,1);assert(!stitch_read(f,collisions,passes) && !passes[0].valid && !collisions[0].valid);fclose(f);
    f=fixture(289,18,0,0,0);assert(stitch_read(f,NULL,passes)==STITCH_PASSES);fclose(f);
    f=fixture(289,18,0,0,0);assert(!stitch_read(f,collisions,collisions));fclose(f);
    assert(!stitch_read(NULL,collisions,passes));
}
/* Every truncation of the final layer must reject the entire container.
 * Extending an unrelated chunk beyond EOF must also be detected. */
static void framing(void) {
    static SfgEvent c[STITCH_COLLISION_COUNT],p[STITCH_PASS_COUNT];
    FILE *f=fixture(289,18,0,0,0);
    long size=ftell(f);
    assert(size>84);
    unsigned char *ptr=malloc((size_t)size);assert(ptr);
    rewind(f);
    assert(fread(ptr,1,(size_t)size,f)==(size_t)size);
    fclose(f);
    for (long cut=1;cut<=84;cut++) {
        f=tmpfile();assert(f);
        assert(fwrite(ptr,1,(size_t)(size-cut),f)==(size_t)(size-cut));
        assert(!stitch_read(f,c,p) && !c[0].valid && !p[17].valid);
        fclose(f);
    }
    const size_t last=(size_t)size-84;
    const size_t bad[]={last,last+4,last+28,last+32};
    for (unsigned i=0;i<sizeof bad/sizeof *bad;i++) {
        ptr[bad[i]]^=1;
        f=tmpfile();assert(f);
        assert(fwrite(ptr,1,(size_t)size,f)==(size_t)size);
        assert(!stitch_read(f,c,p) && !c[288].valid && !p[0].valid);
        fclose(f);ptr[bad[i]]^=1;
    }
    f=tmpfile();assert(f);
    word(f,0x100u,4);assert(fwrite("tail",1,4,f)==4);
    assert(fwrite(ptr,1,(size_t)size,f)==(size_t)size);
    assert(stitch_read(f,c,NULL)==STITCH_COLLISIONS && c[288].valid);
    assert(stitch_read(f,c,p)==3);
    assert(!fseek(f,0,SEEK_END));
    word(f,0x200u,4);
    assert(!stitch_read(f,c,p) && !c[0].valid && !p[0].valid);
    fclose(f);free(ptr);
}
static void layers(void) {
    SfgEvent e={.volume=32767,.count=4};
    SfgLayer v={.sample=15,.bank=1,.pitch=2200,.gain=30000,.delay=4000,
                .gain_variance=200,.pitch_variance=-500,.flags={5,1}};
    for (int i=0;i<4;i++) e.layer[i]=v;
    assert(stitch_pass_ok(&e));
    e.count=2;assert(!stitch_pass_ok(&e));
    e.count=5;assert(!stitch_pass_ok(&e));
    e.count=4;e.volume=32768;assert(!stitch_pass_ok(&e));
    e.volume=32767;
    SfgLayer *l=&e.layer[3];
    l->pitch_variance=-2200;assert(!stitch_pass_ok(&e));*l=v;
    l->pitch_variance=INT16_MIN;assert(!stitch_pass_ok(&e));*l=v;
    l->gain_variance=30001;assert(!stitch_pass_ok(&e));*l=v;
    l->gain=32768;assert(!stitch_pass_ok(&e));*l=v;
    l->delay=4001;assert(!stitch_pass_ok(&e));*l=v;
    l->bank=0;assert(!stitch_pass_ok(&e));*l=v;
    l->flags[1]=0;assert(!stitch_pass_ok(&e));*l=v;
    l->flags[0]=0;assert(!stitch_pass_ok(&e));
}
static void installed(const char *root) {
    char path[1024];int k=snprintf(path,sizeof path,"%s/GLOBAL/InGameCommon.bun",root);assert(k>0 && (size_t)k<sizeof path);
    FILE *f=fopen(path,"rb");assert(f);SfgEvent collisions[STITCH_COLLISION_COUNT],passes[STITCH_PASS_COUNT];
    assert(stitch_read(f,collisions,passes)==(STITCH_COLLISIONS|STITCH_PASSES));
    int total=0,immediate=0,max_delay=0;
    unsigned samples=0;
    for(int i=0;i<STITCH_COLLISION_COUNT;i++) assert(collisions[i].valid);
    for(int i=0;i<STITCH_PASS_COUNT;i++) {
        const SfgEvent *e=&passes[i]; assert(e->valid && e->volume==32767);
        total+=e->count;
        for(int j=0;j<e->count;j++) {
            const SfgLayer *l=&e->layer[j];
            assert(l->bank==1 && l->sample<10 && !l->angle && l->pitch_variance<0);
            samples|=1u<<l->sample;
            if(l->delay>max_delay)max_delay=l->delay;
            immediate+=l->delay==0;
        }
    }
    assert(samples==1023 && total==62 && max_delay==477 && immediate==20);
    fclose(f);
    puts("289 collisions, 18 passing events and 62 layers verified");
}
int main(void) {
    tests();framing();layers();
    const char *root=getenv("OPENUG2_DATA");
    if(root && *root)installed(root);else puts("installed stitch events: SKIP (OPENUG2_DATA unset)");
    puts("stitch event tests passed");return 0;
}

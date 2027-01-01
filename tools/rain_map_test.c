#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rain_map.h"

enum { CAP=2048 };
static const uint32_t RHASH=0x001c8929u;
static unsigned char data[CAP];
static size_t used;
static void u32(unsigned char *p,uint32_t v) { p[0]=(unsigned char)v;p[1]=(unsigned char)(v>>8);p[2]=(unsigned char)(v>>16);p[3]=(unsigned char)(v>>24); }
static uint32_t fbits(float v) { uint32_t x;memcpy(&x,&v,4);return x; }
static size_t chunk(unsigned char *dst,uint32_t tag,const unsigned char *payload,size_t n) {
    u32(dst,tag);u32(dst+4,(uint32_t)n);if(n)memcpy(dst+8,payload,n);return n+8;
}
static size_t rain_group(unsigned char *dst,int width,int empty,int badrow,int badchild,int cycle,int badvalue) {
    unsigned char body[512],header[36]={0},type[8]={0},offset[8]={0},values[24]={0},tree[80]={0};size_t pos=0,tn=0;
    u32(header,RHASH);if(!empty){u32(header+4,fbits(-10));u32(header+8,fbits(-20));u32(header+12,fbits(10));u32(header+16,fbits(20));}
    u32(header+20,empty?0:5);u32(header+24,empty?1:3);u32(header+28,8);u32(header+32,2);
    u32(type,0);u32(type+4,0);u32(offset,0);u32(offset+4,4);
    const float vals[6]={.1f,.2f,.3f,.4f,.7f,.1f};
    for(int i=0;i<6;i++)u32(values+4*i,fbits(badvalue&&i==0?1.1f:vals[i]));
    if(!empty){
        unsigned child[4]={1,2,3,4};if(badchild)child[0]=99;
        for(int i=0;i<5;i++)for(int q=0;q<4;q++){
            unsigned v=i==0?child[q]:(q==1?(unsigned)((i-1)%3):0);
            if(i==1&&badrow&&q==1)v=99;
            if(i==1&&cycle)v=1;
            size_t at=(size_t)i*4*(size_t)width+(size_t)q*(size_t)width;
            tree[at]=(unsigned char)v;if(width==2)tree[at+1]=(unsigned char)(v>>8);
        }
        tn=5*4*(size_t)width;
    }
    pos+=chunk(body+pos,0x3b602,header,sizeof header);pos+=chunk(body+pos,0x3b603,type,sizeof type);
    pos+=chunk(body+pos,0x3b604,offset,sizeof offset);pos+=chunk(body+pos,0x3b605,values,empty?8:24);
    if(tn)pos+=chunk(body+pos,width==1?0x3b607:0x3b608,tree,tn);
    return chunk(dst,0x8003b601u,body,pos);
}
static void fixture(int width,int empty,int badrow,int badchild,int cycle,int badvalue) {
    memset(data,0,sizeof data);used=rain_group(data,width,empty,badrow,badchild,cycle,badvalue);
}
static void valid(void) {
    RainMap m;fixture(1,0,0,0,0,0);assert(rain_map_load(&m,data,(long)used));
    assert(m.ready&&m.tree.nodes==5&&m.tree.rows==3&&m.tree.width==1);
    float a=9,l=8;
    assert(rain_map_at(&m,-5,-10,&a,&l) && a==.1f && l==.2f);
    assert(rain_map_at(&m,-5,0,&a,&l) && a==.3f && l==.4f);
    assert(rain_map_at(&m,0,-10,&a,&l) && a==.7f && l==.1f);
    assert(rain_map_at(&m,5,10,&a,&l) && a==.1f && l==.2f);
    assert(rain_map_at(&m,10,-10,&a,&l) && a==.1f && l==.2f);
    assert(rain_map_at(&m,-5,20,&a,&l) && a==.1f && l==.2f);
    fixture(2,0,0,0,0,0);assert(rain_map_load(&m,data,(long)used));assert(m.tree.width==2);
    assert(rain_map_at(&m,0,-10,&a,&l) && a==.7f && l==.1f);
    fixture(1,1,0,0,0,0);assert(rain_map_load(&m,data,(long)used));assert(!m.tree.nodes);
    assert(rain_map_at(&m,4,5,&a,&l)&&a==.1f&&l==.2f);
    assert(rain_map_at(&m,10,0,&a,&l)&&a==.1f&&l==.2f);
}
static void rejected(void) {
    RainMap m;fixture(1,0,0,1,0,0);assert(!rain_map_load(&m,data,(long)used));
    fixture(1,0,1,0,0,0);assert(!rain_map_load(&m,data,(long)used));
    fixture(1,0,0,0,1,0);assert(rain_map_load(&m,data,(long)used));
    float a=7,l=8;assert(!rain_map_at(&m,-5,-10,&a,&l));assert(a==7&&l==8);
    fixture(1,0,0,0,0,1);assert(!rain_map_load(&m,data,(long)used));
    fixture(1,0,0,0,0,0);assert(!rain_map_load(&m,data,(long)used-1));
    u32(data+4,UINT32_MAX);assert(!rain_map_load(&m,data,(long)used));
    assert(!rain_map_load(NULL,data,(long)used));
    fixture(1,0,0,0,0,0);assert(rain_map_load(&m,data,(long)used));
    a=7;l=8;assert(!rain_map_at(&m,NAN,0,&a,&l)&&a==7&&l==8);
    assert(!rain_map_at(&m,INFINITY,0,&a,&l)&&a==7&&l==8);
    assert(!rain_map_at(&m,0,0,NULL,&l));assert(!rain_map_at(&m,0,0,&a,NULL));
}
static void malformed(void) {
    RainMap m;
    fixture(1,0,0,0,0,0);
    for(size_t n=0;n<used;n++) {
        m.ready=1;
        assert(!rain_map_load(&m,data,(long)n) && !m.ready);
    }
    assert(!rain_map_load(&m,NULL,(long)used));
    assert(!rain_map_load(&m,data,-1));
    used+=rain_group(data+used,1,0,0,0,0,0);
    assert(!rain_map_load(&m,data,(long)used));
    enum { HEADER=16, TYPE=60, OFFSET=76, VALUE=92 };
    const struct { unsigned off; uint32_t bad; } invalid[]={
        {HEADER,1},{HEADER+4,fbits(NAN)},{HEADER+28,4},{HEADER+32,1},
        {TYPE,1},{TYPE+4,1},{OFFSET,4},{OFFSET+4,0},{VALUE,fbits(-.1f)},
        {VALUE+4,fbits(INFINITY)},{VALUE+20,fbits(NAN)},{VALUE+20,fbits(1.1f)}
    };
    for(size_t k=0;k<sizeof invalid/sizeof *invalid;k++) {
        fixture(1,0,0,0,0,0);
        u32(data+invalid[k].off,invalid[k].bad);
        assert(!rain_map_load(&m,data,(long)used) && !m.ready);
    }
}

static void installed(const char *root,const char *name,int has_tree) {
    char path[1024];int n=snprintf(path,sizeof path,"%s/TRACKS/%s",root,name);assert(n>0&&(size_t)n<sizeof path);
    FILE *fp=fopen(path,"rb");assert(fp&&!fseek(fp,0,SEEK_END));long len=ftell(fp);assert(len>0&&!fseek(fp,0,SEEK_SET));
    unsigned char *bundle=malloc((size_t)len);assert(bundle&&fread(bundle,1,(size_t)len,fp)==(size_t)len);fclose(fp);
    RainMap m;assert(rain_map_load(&m,bundle,len));assert(!!m.tree.nodes==has_tree);
    float amount,limit;assert(rain_map_at(&m,-218.38f,87.08f,&amount,&limit));
    if(!strcmp(name,"L4RA.BUN")){assert(fabsf(amount-.7f)<1e-5f&&fabsf(limit-.1f)<1e-5f);}
    free(bundle);
}
int main(void) {
    valid(); rejected(); malformed();
    const char *root=getenv("OPENUG2_DATA");
    if(root && *root) {
        for(const char *p="ABCDFGHR";*p;p++) {
            char name[]="L4RA.BUN"; name[3]=*p;
            installed(root,name,*p!='H' && *p!='R');
        }
        puts("sampled rain in eight installed track bundles");
    }
    puts("rain maps passed");
    return 0;
}

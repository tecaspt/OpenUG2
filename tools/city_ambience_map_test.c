#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "city_ambience_map.h"

enum { CAP=4096 };
static const uint32_t ZHASH=0x3b055833u, LHASH=0xfa9f8daau;
static unsigned char data[CAP];
static size_t used;
static void u32(unsigned char *p,uint32_t v) { p[0]=v;p[1]=v>>8;p[2]=v>>16;p[3]=v>>24; }
static uint32_t fbits(float v) { uint32_t x;memcpy(&x,&v,4);return x; }
static size_t chunk(unsigned char *dst,uint32_t tag,const unsigned char *payload,size_t n) {
    u32(dst,tag);u32(dst+4,(uint32_t)n);if(n)memcpy(dst+8,payload,n);return n+8;
}
static size_t tree_group(unsigned char *dst,uint32_t hash,int width,int empty,int badrow,int badchild,int cycle) {
    unsigned char body[1024],header[36],type[4],offset[4],rows[12],nodes[80];size_t pos=0,nodes_n=0;
    memset(header,0,sizeof header);u32(header,hash);
    if(!empty) { u32(header+4,fbits(-10));u32(header+8,fbits(-20));u32(header+12,fbits(10));u32(header+16,fbits(20)); }
    u32(header+20,empty?0:5);u32(header+24,empty?1:3);u32(header+28,4);u32(header+32,1);
    u32(type,1);u32(offset,0);
    if(hash==ZHASH) { u32(rows,-1);u32(rows+4,2);u32(rows+8,3); }
    else { u32(rows,100);u32(rows+4,200);u32(rows+8,300); }
    if(!empty) {
        uint16_t child[4]={1,2,3,4};if(badchild)child[0]=99;
        for(int i=0;i<5;i++) {
            unsigned vals[4];if(i==0)for(int q=0;q<4;q++)vals[q]=child[q];
            else { vals[0]=0;vals[1]=(unsigned)((i-1)%3);vals[2]=0;vals[3]=0; }
            if (i==1 && badrow) vals[1]=99;
            if (i==1 && cycle) for (int q=0;q<4;q++) vals[q]=1;
            for(int q=0;q<4;q++) {
                size_t at=(size_t)i*4*width+(size_t)q*width;
                if(width==1)nodes[at]=(unsigned char)vals[q];
                else { nodes[at]=(unsigned char)vals[q];nodes[at+1]=(unsigned char)(vals[q]>>8); }
            }
        }
        nodes_n=5*4*(size_t)width;
    }
    pos+=chunk(body+pos,0x3b602,header,sizeof header);pos+=chunk(body+pos,0x3b603,type,sizeof type);
    pos+=chunk(body+pos,0x3b604,offset,sizeof offset);pos+=chunk(body+pos,0x3b605,rows,empty?4:12);
    if(nodes_n)pos+=chunk(body+pos,width==1?0x3b607:0x3b608,nodes,nodes_n);
    return chunk(dst,0x8003b601u,body,pos);
}
static void fixture(int width,int empty,int badrow,int badchild,int cycle,int omit_level,int duplicate_zone) {
    memset(data,0,sizeof data);used=tree_group(data,ZHASH,width,empty,badrow,badchild,cycle);
    if(duplicate_zone)used+=tree_group(data+used,ZHASH,width,empty,0,0,0);
    if(!omit_level)used+=tree_group(data+used,LHASH,width,empty,0,0,0);
}
static void valid(void) {
    CityAmbienceMap m;fixture(1,0,0,0,0,0,0);assert(city_ambience_map_load(&m,data,(long)used));
    assert(m.ready && m.zone.nodes==5 && m.zone.width==1 && m.level.width==1);
    const float x[4]={-5,-5,5,5},y[4]={-10,10,-10,10};const int z[4]={-1,2,3,-1},l[4]={100,200,300,100};
    for(int i=0;i<4;i++){int zone=77,level=88;assert(city_ambience_at(&m,x[i],y[i],&zone,&level));assert(zone==z[i]&&level==l[i]);}
    int zone=77,level=88;assert(city_ambience_at(&m,10,0,&zone,&level)&&zone==-1&&level==100);
    assert(city_ambience_at(&m,0,20,&zone,&level)&&zone==-1&&level==100);
    fixture(2,0,0,0,0,0,0);assert(city_ambience_map_load(&m,data,(long)used));
    assert(m.zone.width==2 && city_ambience_at(&m,5,10,&zone,&level)&&zone==-1&&level==100);
    fixture(1,1,0,0,0,0,0);assert(city_ambience_map_load(&m,data,(long)used));
    assert(!m.zone.nodes && !m.level.nodes && city_ambience_at(&m,4,5,&zone,&level));
    assert(zone==-1 && level==100);
}
static void rejected(void) {
    CityAmbienceMap m;fixture(1,0,1,0,0,0,0);assert(!city_ambience_map_load(&m,data,(long)used));
    fixture(2,0,0,1,0,0,0);assert(!city_ambience_map_load(&m,data,(long)used));
    fixture(1,0,0,0,1,0,0);assert(city_ambience_map_load(&m,data,(long)used));
    int zone=17,level=19;assert(!city_ambience_at(&m,-5,-10,&zone,&level));assert(zone==17&&level==19);
    fixture(1,0,0,0,0,1,0);assert(!city_ambience_map_load(&m,data,(long)used));
    fixture(1,0,0,0,0,0,1);assert(!city_ambience_map_load(&m,data,(long)used));
    fixture(1,0,0,0,0,0,0);assert(!city_ambience_map_load(&m,data,(long)used-1));
    u32(data+4,UINT32_MAX);assert(!city_ambience_map_load(&m,data,(long)used));
    assert(!city_ambience_map_load(NULL,data,(long)used));
    fixture(1,0,0,0,0,0,0);assert(city_ambience_map_load(&m,data,(long)used));
    zone=17;level=19;assert(!city_ambience_at(&m,NAN,0,&zone,&level));assert(zone==17&&level==19);
    assert(!city_ambience_at(&m,INFINITY,0,&zone,&level));assert(zone==17&&level==19);
    assert(!city_ambience_at(&m,0,0,NULL,&level));assert(!city_ambience_at(&m,0,0,&zone,NULL));
}
static void installed(const char *root,const char *name,uint32_t zone_nodes,uint32_t level_nodes) {
    char path[1024];int n=snprintf(path,sizeof path,"%s/TRACKS/%s",root,name);assert(n>0&&(size_t)n<sizeof path);
    FILE *fp=fopen(path,"rb");assert(fp&&!fseek(fp,0,SEEK_END));long len=ftell(fp);
    assert(len>0&&!fseek(fp,0,SEEK_SET));unsigned char *bundle=malloc((size_t)len);assert(bundle&&fread(bundle,1,(size_t)len,fp)==(size_t)len);fclose(fp);
    CityAmbienceMap m;assert(city_ambience_map_load(&m,bundle,len));assert(m.zone.nodes==zone_nodes&&m.level.nodes==level_nodes);
    int zone,level;assert(city_ambience_at(&m,0,0,&zone,&level));free(bundle);
}
int main(void) {
    valid();rejected();const char *root=getenv("OPENUG2_DATA");
    if(root&&*root) {
        installed(root,"L4RA.BUN",524,0);
        installed(root,"L4RB.BUN",300,31);
        installed(root,"L4RC.BUN",74,0);
        installed(root,"L4RD.BUN",453,0);
        installed(root,"L4RF.BUN",44,0);
        installed(root,"L4RG.BUN",75,0);
        installed(root,"L4RH.BUN",0,0);
        installed(root,"L4RR.BUN",0,0);
    }
    puts("city ambience map tests passed");return 0;
}

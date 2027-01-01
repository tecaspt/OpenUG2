#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hydraulic_mix.h"


static void put32(unsigned char *p,uint32_t v) {
    for(int i=0;i<4;i++)p[i]=(unsigned char)(v>>(8*i));
}
static int output_refs(const unsigned char *d,size_t n,size_t *first,size_t *second) {
    uint32_t count;size_t left;
    const unsigned char *p=ops_section(d,n,1,4,&count,&left);
    int found=0;
    for(uint32_t i=0;p && i<count;i++) {
        if(left<3)return 0;
        uint32_t id=ops_u32(p),refs=(id>>16)&255,words=3+refs;
        if(id>>28!=12 || ((id>>8)&255)!=1 || words>left)return 0;
        if((id&255)==11) {
            if(++found>1 || refs!=2)return 0;
            *first=(size_t)(p+12-d);*second=*first+4;
        }
        p+=4*words;left-=words;
    }
    return found==1;
}
static void check_failure(const unsigned char *d,size_t n) {
    HydraulicMix out,before;
    memset(&before,0x6a,sizeof before);out=before;
    assert(!hydraulic_mix_parse(d,n,&out));
    assert(!memcmp(&out,&before,sizeof out));
}
static void gains(void) {
    HydraulicMix m={.distance={.loaded=1},.base=-950,.trim={-600,-225},.master=-10000};
    for(int i=0;i<4;i++) {
        m.distance.near_m[i]=10;
        m.distance.far_m[i]=130;
        m.distance.curve[i]=2;
    }
    assert(hydraulic_destination(&m,0,-1,-1)==5481);
    assert(hydraulic_destination(&m,1,-1,-1)==8441);
    assert(hydraulic_destination(&m,0,-1,-90)==4947);
    assert(hydraulic_destination(&m,1,-1,-90)==7618);
    assert(!hydraulic_destination(&m,0,-8235,-633));
    assert(!hydraulic_destination(&m,0,-10000,-1));
    assert(!hydraulic_destination(&m,-1,-1,-1));
    assert(!hydraulic_destination(&m,2,-1,-1));
    assert(!hydraulic_destination(NULL,0,-1,-1));
    TrafficPosition close={6,0},distant={130,0};
    assert(hydraulic_level(&m,close,1,1)==5481);
    assert(!hydraulic_level(&m,close,0,1));
    assert(!hydraulic_level(&m,close,1,0));
    assert(!hydraulic_level(&m,distant,1,1));
    assert(!hydraulic_level(&m,close,NAN,1));
    int half=hydraulic_level(&m,close,1,.5f);
    assert(half>0 && half<5481);
    for(int bearing=0;bearing<65536;bearing+=107) {
        TrafficPosition near={7,(uint16_t)bearing};
        assert(hydraulic_level(&m,near,1,1)==5481);
    }
    m.distance.loaded=0;
    assert(!hydraulic_level(&m,close,1,1));
}

static size_t bus_refs(const unsigned char *d,size_t n,unsigned target) {
    uint32_t count;size_t left;
    const unsigned char *p=ops_section(d,n,1,3,&count,&left);
    for(uint32_t i=0;p && i<count;i++) {
        assert(left>=2);
        uint32_t id=ops_u32(p),words=2+((id>>16)&255);
        assert(words<=left);
        if((id&255)==target) {
            assert(words==4);
            return (size_t)(p+8-d);
        }
        p+=4*words;left-=words;
    }
    assert(0);
    return 0;
}

static void verify_map(const char *root,const char *suffix) {
    char path[1024];
    int k=snprintf(path,sizeof path,"%s/SOUND/MIXMAPS/MAPOUTPUT%s.mxb",root,suffix);
    assert(k>0 && (size_t)k<sizeof path);
    FILE *f=fopen(path,"rb");assert(f && !fseek(f,0,SEEK_END));
    long end=ftell(f);assert(end>0 && !fseek(f,0,SEEK_SET));
    size_t n=(size_t)end;unsigned char *d=malloc(n),*copy=malloc(n);assert(d && copy);
    assert(fread(d,1,n,f)==n);fclose(f);
    HydraulicMix m;assert(hydraulic_mix_parse(d,n,&m));
    assert(m.distance.loaded && !m.distance.from_player && m.master==-10000);
    assert(hydraulic_level(&m,(TrafficPosition){6,0},1,1)==5481);
    assert(m.base==-950 && m.trim[0]==-600 && m.trim[1]==-225);
    for(int i=0;i<4;i++)assert(m.distance.near_m[i]==10 && m.distance.far_m[i]==130 && m.distance.curve[i]==2);
    size_t a=0,b=0;assert(output_refs(d,n,&a,&b));
    assert(ops_u32(d+a)==0x90010000 && ops_u32(d+b)==0x30010003);
    memcpy(copy,d,n);
    put32(copy+a,0x30010003);put32(copy+b,0x90010000);
    HydraulicMix swapped;assert(hydraulic_mix_parse(copy,n,&swapped));
    assert(swapped.base==m.base && swapped.trim[0]==m.trim[0] && swapped.trim[1]==m.trim[1]);
    memcpy(copy,d,n);put32(copy+a,0x30010004);check_failure(copy,n);
    memcpy(copy,d,n);put32(copy+0x14,UINT32_MAX);check_failure(copy,n);
    for(unsigned bus=0;bus<=3;bus+=3) {
        size_t at=bus_refs(d,n,bus);
        memcpy(copy,d,n);put32(copy+at,ops_u32(d+at+4));
        check_failure(copy,n);
        put32(copy+at+4,ops_u32(d+at));
        assert(hydraulic_mix_parse(copy,n,&swapped) && swapped.master==m.master);
        put32(copy+at,0);check_failure(copy,n);
    }
    unsigned num;
    const unsigned char *v=mix_voice_list(d,n,1,11,&num);
    assert(v && num==2);
    memcpy(copy,d,n);put32(copy+(v-d),ops_u32(v+4));check_failure(copy,n);
    memcpy(copy,d,n);put32(copy+(v-d),0xe0000001);check_failure(copy,n);
    check_failure(d,(size_t)(v-d)+7);
    for(size_t short_n=0;short_n<0x34;short_n++)check_failure(d,short_n);
    free(copy);free(d);
}
static void null_inputs(void) {
    HydraulicMix out,before;memset(&before,0x53,sizeof before);out=before;
    assert(!hydraulic_mix_parse(NULL,0,&out));assert(!memcmp(&out,&before,sizeof out));
    assert(!hydraulic_mix_parse((const unsigned char *)"",1,NULL));
}
int main(void) {
    null_inputs();gains();
    const char *root=getenv("OPENUG2_DATA");
    if(!root || !*root){puts("installed hydraulic maps: SKIP (OPENUG2_DATA unset)");return 0;}
    static const char *const maps[]={"","URL","DFT","DRG"};
    for(size_t i=0;i<sizeof maps/sizeof maps[0];i++)verify_map(root,maps[i]);
    puts("four installed hydraulic map outputs verified");return 0;
}

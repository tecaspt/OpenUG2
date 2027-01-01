#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rain_voice.h"

static unsigned char t[0x288];
static void put(size_t p,unsigned x) {
    for(int i=0;i<4;i++) t[p+i]=(unsigned char)(x>>(8*i));
}
static void fixture(void) {
    memset(t,0,sizeof t);
    put(0x280,1000); put(0x21c,2000); put(0x284,20); put(0x220,30);
    put(0x238,4000); put(0xdc,(unsigned)-100); put(0x22c,400);
    put(0x64,1000); put(0x6c,64536); put(0x184,16384); put(0x268,800);
    float f=1.f/16384; uint32_t bits; memcpy(&bits,&f,4); put(0x224,bits);
}
static void malformed(void) {
    RainVoice v={0}; fixture();
    assert(rain_voice_template(t,sizeof t,&v));
    assert(v.offset==-100 && v.period[0]==1000 && v.pan==1000);
    assert(v.width[0]==20 && v.width[1]==30 && v.rise==400);
    assert(!rain_voice_template(t,0x287,&v) && !rain_voice_template(NULL,sizeof t,&v));
    assert(!rain_voice_template(t,sizeof t,NULL) && !rain_voice_parse(NULL,&v));
    const struct { unsigned off,bad; } cases[]={
        {0x280,0},{0x21c,60001},{0x6c,0},{0x64,65536},{0x184,0},
        {0x224,0x7fc00000},{0x224,0},{0x268,0},{0xdc,(unsigned)-5000},
        {0x22c,16000},{0xdc,INT32_MAX},{0x284,4000},{0x220,3900}
    };
    for(size_t i=0;i<sizeof cases/sizeof *cases;i++) {
        fixture(); put(cases[i].off,cases[i].bad);
        RainVoice before=v;
        assert(!rain_voice_template(t,sizeof t,&v));
        assert(!memcmp(&before,&v,sizeof v));
    }
}
int main(void) {
    malformed();
    const char *root=getenv("OPENUG2_DATA");
    if(root && *root) {
        char path[1024]; SfxBank bank={0}; RainVoice v;
        int n=snprintf(path,sizeof path,"%s/SOUND/IG_GLOBAL/FX_Rain_MB.abk",root);
        assert(n>0 && (size_t)n<sizeof path);
        assert(sfx_bank_open_file(&bank,path) && rain_voice_parse(&bank,&v));
        printf("rain pitch periods %d/%d ms, tail %d ms\n",v.period[0],v.period[1],v.tail_ms);
        assert(v.period[0]!=v.period[1] && v.width[0] && v.width[1]);
        sfx_bank_close(&bank);
    }
    puts("rain voice metadata passed");
    return 0;
}

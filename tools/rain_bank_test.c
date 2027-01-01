#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rain_bank.h"
#include "sfx_play.h"

static unsigned char d[0x600];
static SfxSample samples[2];
static SfxBank b;
static void u32(size_t p,unsigned v) {
    for (int i=0;i<4;i++) d[p+i]=(unsigned char)(v>>(8*i));
}
static void f32(size_t p,float v) {
    uint32_t x;memcpy(&x,&v,4);u32(p,x);
}
static void fixture(void) {
    memset(d,0,sizeof d);
    memcpy(d,"ABKC",4);
    u32(0x18,0x500);u32(0x1c,0x40);u32(0x34,0x580);memcpy(d+0x500,"BNKl",4);
    u32(0x40,36);d[0x64]=4;u32(0x6c,0x100);u32(0x70,0x33c);u32(0x74,0x32c);
    const unsigned offs[4]={0x188,0x1d4,0x2a0,0x2ec};
    u32(0x580,4);u32(0x43c,2);
    for(int i=0;i<2;i++) {
        u32(0x440+12*i,0xff00);u32(0x444+12*i,i+1);
        samples[i]=(SfxSample){.decodable=1,.channels=1,.rate=22050,.frames=32,
            .sample_volume=127,.loop_tags=3,.loop_end=31};
        size_t p=0x100+(i?0x100:0x7c);
        d[p]=0x20;d[p+0x10]=1;f32(p+0x18,20);u32(p+0x20,1);
    }
    for(int i=0;i<4;i++) {
        size_t p=0x100+offs[i];
        u32(0x7c+4*i,offs[i]);u32(0x584+4*i,p+4);
        u32(p+4,0x43c);u32(p+0x14,i<2?1:0);u32(p+0x18,1);
        for(int j=0;j<3;j++) {
            u32(p+0x1c+12*j,j?j+1:0);
            unsigned value=j==2 && (i&1)?65526:10;
            u32(p+0x20+12*j,value-1);u32(p+0x24+12*j,value);
        }
    }
    b=(SfxBank){.file=d,.file_len=sizeof d,.samples=samples,.count=2};
}
static void reject(void) {
    RainBank v,before;
    memset(&before,0x5a,sizeof before);v=before;
    assert(!rain_bank_parse(&b,&v));
    assert(!memcmp(&v,&before,sizeof v));
}
static void malformed(void) {
    RainBank v;fixture();
    assert(rain_bank_parse(&b,&v));
    assert(v.sample[0]==1 && v.sample[2]==0 && v.pitch[0]==10 && v.gain[3]==10);
    assert(v.pan[0]==10 && v.pan[1]==-10 && v.envelope[1].count==1);
    assert(!rain_bank_parse(NULL,&v) && !rain_bank_parse(&b,NULL));
    for(size_t n=0;n<0x594;n++) { b.file_len=n;reject(); }
    const struct {size_t at;unsigned value;} bad[]={
        {0x18,UINT32_MAX},{0x1c,0x500},{0x34,0x5ff},{0x6c,UINT32_MAX},
        {0x70,0x320},{0x74,0x3f0},{0x580,3},{0x584,0},{0x43c,1},
        {0x440,0},{0x444,3},{0x450,1},{0x17c+0x10,0xffff0001},
        {0x288+4,0x44c},{0x288+0x14,0},{0x288+0x18,0},{0x288+0x24,11},
        {0x288+0x1c,1},{0x288+0x20,UINT32_MAX},{0x288+0x30,32768},
        {0x288+0x3c,65536}
    };
    for(size_t i=0;i<sizeof bad/sizeof *bad;i++) {
        fixture();u32(bad[i].at,bad[i].value);reject();
    }
    fixture();samples[0].loop_tags=0;reject();
    fixture();u32(0x288+0x20,16384);u32(0x288+0x24,16385);reject();
    fixture();u32(0x288+0x2c,32767);u32(0x288+0x30,32768);reject();
    fixture();u32(0x288+0x38,65535);u32(0x288+0x3c,65536);reject();
    fixture();u32(0x7c,UINT32_MAX);reject();
    fixture();u32(0x200+0x20,0);reject();
    fixture();samples[1].loop_start=32;reject();
    fixture();samples[1].loop_end=32;reject();
    fixture();samples[1].channels=2;reject();
    fixture();samples[1].decodable=0;reject();
}
static void installed(const char *root) {
    char path[1024];RainBank v;
    int k=snprintf(path,sizeof path,"%s/SOUND/IG_GLOBAL/FX_Rain_MB.abk",root);
    assert(k>0 && (size_t)k<sizeof path);
    SfxBank real={0};
    assert(sfx_bank_open_file(&real,path));
    assert(rain_bank_parse(&real,&v));
    assert(v.sample[0]==v.sample[1] && v.sample[2]==v.sample[3] && v.sample[0]!=v.sample[2]);
    for (int i=0;i<2;i++) {
        SfxClip clip={0};
        assert(sfx_clip_from_bank(&clip,&real,v.sample[2*i]));
        int signal=0;
        for (uint32_t j=0;j<clip.frames;j++) if (clip.pcm[j]) {signal=1;break;}
        assert(signal && v.pitch[2*i]!=v.pitch[2*i+1]);
        assert(v.pan[2*i]>0 && v.pan[2*i+1]<0);
        printf("rain pair %d sample %d rate %u frames %u, %d envelope stages, release %d\n",
            i,v.sample[2*i],clip.rate,clip.frames,v.envelope[i].count,v.release[i]);
        sfx_clip_free(&clip);
    }
    sfx_bank_close(&real);
}
int main(void) {
    malformed();
    const char *root=getenv("OPENUG2_DATA");
    if (root && *root)installed(root);
    puts("rain bank metadata passed");
    return 0;
}

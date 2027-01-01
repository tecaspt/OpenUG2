#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "horn_bank.h"
#include "sfx_play.h"
static unsigned char data[1024]; static SfxSample samples[3]; static SfxBank bank;
static void u32(size_t at,uint32_t v) { for(int i=0;i<4;i++) data[at+i]=(unsigned char)(v>>(8*i)); }
static void fixture(void) {
    memset(data,0,sizeof data); memset(samples,0,sizeof samples); memset(&bank,0,sizeof bank);
    memcpy(data,"ABKC",4); u32(0x1c,0x40); u32(0x34,0x100); u32(0x40,7); data[0x64]=1;
    u32(0x40+0x2c,0x140); u32(0x40+0x3c,0x20); u32(0x164,0x200);
    u32(0x100,2); u32(0x108,0x164); u32(0x200,10);
    for(int i=0;i<10;i++) { u32(0x204+12*i,0xff00); u32(0x208+12*i,(unsigned)(i%3+1)); }
    for(int i=0;i<3;i++) { samples[i].channels=1; samples[i].decodable=1; samples[i].rate=22050;
        samples[i].frames=32; samples[i].loop_tags=3; samples[i].loop_start=0; samples[i].loop_end=31; samples[i].sample_volume=127; }
    bank.file=data; bank.file_len=sizeof data; bank.count=3; bank.samples=samples;
}
static void reject(void) {
    HornBank h={{42,42,42},{.5f,.5f,.5f}}, saved=h;
    assert(!horn_bank_parse(&bank,&h)); assert(!memcmp(&h,&saved,sizeof h));
}
static void synthetic(void) {
    fixture(); HornBank h; assert(horn_bank_parse(&bank,&h));
    assert(h.sample[0]==2 && h.sample[1]==0 && h.sample[2]==1);
    for(int i=0;i<3;i++) assert(h.sample_gain[i]==1);
    fixture(); u32(0x40,8); reject();
    fixture(); data[0x64]=2; reject();
    fixture(); u32(0x100,3); reject();
    fixture(); u32(0x108,0x160); reject();
    fixture(); u32(0x200,9); reject();
    fixture(); u32(0x208+5*12,0); reject();
    fixture(); u32(0x208+5*12,4); reject();
    fixture(); u32(0x204+5*12,0); reject();
    fixture(); samples[2].loop_tags=1; reject();
    fixture(); samples[2].loop_start=1; reject();
    fixture(); samples[2].loop_end=30; reject();
    fixture(); samples[2].channels=2; reject();
    fixture(); u32(0x40+0x3c,UINT32_MAX); reject();
    fixture(); u32(0x164,UINT32_MAX); reject();
    for(size_t n=0;n<0x27c;n++) { fixture(); bank.file_len=n; reject(); }
}
static void installed(const char *root) {
    char path[1024]; int n=snprintf(path,sizeof path,"%s/SOUND/IG_GLOBAL/ENV_COMMON_MB.abk",root);
    assert(n>0 && (size_t)n<sizeof path); SfxBank b; assert(sfx_bank_open_file(&b,path));
    HornBank h; assert(horn_bank_parse(&b,&h));
    for(int i=0;i<3;i++) {
        assert(h.sample[i]>=0 && h.sample[i]<b.count && h.sample_gain[i]==1);
        for(int j=0;j<i;j++) assert(h.sample[i]!=h.sample[j]);
        const SfxSample *sample=&b.samples[h.sample[i]];
        assert(sample->rate==28000 && sample->loop_tags==3 && !sample->loop_start);
        assert(sample->loop_end+1==sample->frames);
        SfxClip clip={0};
        assert(sfx_clip_from_bank(&clip,&b,h.sample[i]));
        int signal=0;
        for(uint32_t f=0;f<sample->frames;f++) if (clip.pcm[f]) signal=1;
        assert(signal);
        printf("horn patch %d, recording %d, %u Hz, %u frames\n",i+5,h.sample[i],sample->rate,sample->frames);
        sfx_clip_free(&clip);
    }
    sfx_bank_close(&b);
}
int main(void) {
    synthetic(); const char *root=getenv("OPENUG2_DATA");
    if(root && *root) installed(root); else puts("installed horn bank: SKIP (OPENUG2_DATA unset)");
    puts("horn bank tests passed"); return 0;
}

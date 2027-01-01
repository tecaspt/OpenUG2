#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pass_bank.h"
#include "sfx_play.h"
static unsigned char data[1024]; static SfxSample samples[16]; static SfxBank bank;
static void u32(size_t at,uint32_t v) { for(int i=0;i<4;i++) data[at+i]=(unsigned char)(v>>(8*i)); }
static void fixture(void) {
    memset(data,0,sizeof data);memset(samples,0,sizeof samples);memset(&bank,0,sizeof bank);
    memcpy(data,"ABKC",4);u32(0x1c,0x40);u32(0x34,0x100);u32(0x40,7);data[0x64]=1;
    u32(0x6c,0x140);u32(0x7c,0x20);u32(0x164,0x200);u32(0x100,1);u32(0x104,0x164);u32(0x200,16);
    for(int i=0;i<16;i++) {
        u32(0x204+12*i,0xff00);u32(0x208+12*i,(unsigned)(16-i));
        samples[i].channels=1;samples[i].decodable=1;samples[i].rate=22050;samples[i].frames=32;samples[i].sample_volume=127;
    }
    bank.file=data;bank.file_len=sizeof data;bank.count=16;bank.samples=samples;
}
static void reject(void) {
    PassBank p={{0},{0}},before;p.sample[0]=42;before=p;
    assert(!pass_bank_parse(&bank,&p));assert(!memcmp(&p,&before,sizeof p));
}
static void synthetic(void) {
    fixture();PassBank p;assert(pass_bank_parse(&bank,&p));
    for(int i=0;i<16;i++)assert(p.sample[i]==15-i && p.sample_gain[i]==1);
    assert(!pass_bank_parse(NULL,&p) && !pass_bank_parse(&bank,NULL));
    fixture();samples[12].sample_volume=92;assert(pass_bank_parse(&bank,&p));
    assert(p.sample_gain[3]==92.f/127);
    fixture();u32(0x40,8);reject();fixture();data[0x64]=2;reject();
    fixture();u32(0x100,2);reject();fixture();u32(0x104,0x160);reject();
    fixture();u32(0x200,15);reject();fixture();u32(0x208,0);reject();
    fixture();u32(0x208+15*12,17);reject();fixture();u32(0x204+11*12,0);reject();
    fixture();samples[15].channels=2;reject();fixture();samples[0].decodable=0;reject();
    fixture();samples[1].loop_tags=1;reject();fixture();samples[13].loop_tags=3;reject();
    fixture();samples[0].rate=0;reject();fixture();samples[6].frames=0;reject();
    fixture();samples[15].sample_volume=128;reject();fixture();u32(0x20c+15*12,1);reject();
    fixture();u32(0x34,UINT32_MAX);reject();fixture();u32(0x6c,UINT32_MAX);reject();
    fixture();u32(0x7c,UINT32_MAX);reject();fixture();u32(0x164,UINT32_MAX);reject();
    for(size_t n=0;n<0x2c4;n++) { fixture();bank.file_len=n;reject(); }
}
static void installed(const char *root) {
    char path[1024];int k=snprintf(path,sizeof path,"%s/SOUND/IG_GLOBAL/MB_Stitch_Whoosh.abk",root);
    assert(k>0 && (size_t)k<sizeof path);SfxBank b;assert(sfx_bank_open_file(&b,path));
    PassBank p;assert(pass_bank_parse(&b,&p));
    for(int i=0;i<PASS_SAMPLES;i++) {
        assert(p.sample[i]==i && i<b.count && p.sample_gain[i]==1);
        const SfxSample *s=&b.samples[i];
        assert(!s->loop_tags && s->channels==1);
        if (i>=10) continue;
        assert(s->rate==36000);
        SfxClip clip={0};
        assert(sfx_clip_from_bank(&clip,&b,i));
        int signal=0;
        for(uint32_t f=0;f<s->frames;f++) if (clip.pcm[f]) signal=1;
        assert(signal);
        sfx_clip_free(&clip);
    }
    puts("16 installed selectors and 10 traffic one-shots verified");
    sfx_bank_close(&b);
}
int main(void) {
    synthetic();const char *root=getenv("OPENUG2_DATA");
    if(root && *root) installed(root);else puts("installed pass bank: SKIP (OPENUG2_DATA unset)");
    puts("pass bank tests passed");return 0;
}

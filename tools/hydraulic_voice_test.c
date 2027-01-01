#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sfx_play.h"
#include "hydraulic_voice.h"

static void voice_u16(unsigned char *p,size_t at,uint16_t v) {
    p[at]=(unsigned char)v;p[at+1]=(unsigned char)(v>>8);
}
static void voice_u32(unsigned char *p,size_t at,uint32_t v) {
    for(int i=0;i<4;i++)p[at+i]=(unsigned char)(v>>(8*i));
}
static void require_unchanged(SfxBank *bank) {
    HydraulicVoice out,before;memset(&before,0x6d,sizeof before);out=before;
    assert(!hydraulic_voice_parse(bank,&out));
    assert(!memcmp(&out,&before,sizeof out));
}
static void verify_voice(const HydraulicVoice *v) {
    for(int i=0;i<3;i++) {
        assert(v->period[i]>0 && v->amplitude[i]>=0 && v->amplitude[i]<=32767);
    }
    assert(v->ramp_ms==50 && v->ramp_step==4096 && v->ramp_target==32767);
    assert(isfinite(v->ramp_scale) && v->ramp_scale>0);
    assert(v->period[2]>v->amplitude[1]);
    assert(v->start.scale==1.f/32767 && v->stop[0].scale==1.f/32767 && v->stop[1].scale==1.f/32767);
    assert(v->stop[0].trim!=v->stop[1].trim);
    assert(isfinite(v->start.scale) && isfinite(v->stop[0].scale) && isfinite(v->stop[1].scale));
    for(int i=0;i<2;i++) {
        assert(v->loop[i].trim>=0 && v->loop[i].trim<=32767);
        assert(isfinite(v->loop[i].scale) && v->loop[i].scale>0);
        assert(v->loop_pitch[i]>0);
    }
    assert(v->start_pitch.base==4096 && v->start_pitch.cap>=4096);
    assert(v->stop_pitch.base==4096 && v->stop_pitch.cap>=4096);
    assert(v->bounce_pitch.base>0 && v->bounce_pitch.cap>0);
    assert(isfinite(v->bounce.scale) && v->bounce.scale>0);
}
static void malformed(SfxBank *bank,unsigned char *copy,const unsigned char *original,size_t len,
                      size_t offset,unsigned width,uint32_t value) {
    memcpy(copy,original,len);bank->file=copy;
    if(width==1)copy[offset]=(unsigned char)value;
    else if(width==2)voice_u16(copy,offset,(uint16_t)value);
    else voice_u32(copy,offset,value);
    require_unchanged(bank);
}
static void null_cases(void) {
    SfxBank bank={0};HydraulicVoice out,before;
    memset(&before,0x39,sizeof before);out=before;
    assert(!hydraulic_voice_parse(NULL,&out));
    assert(!memcmp(&out,&before,sizeof out));
    assert(!hydraulic_voice_parse(&bank,&out));
    assert(!memcmp(&out,&before,sizeof out));
    assert(!hydraulic_voice_parse(&bank,NULL));
}
static void installed(const char *root) {
    char path[1024];int k=snprintf(path,sizeof path,"%s/SOUND/NOS/Hydraulics_00_MB.abk",root);
    SfxBank bank;assert(k>0 && (size_t)k<sizeof path && sfx_bank_open_file(&bank,path));
    HydraulicVoice voice;assert(hydraulic_voice_parse(&bank,&voice));verify_voice(&voice);
    size_t module=ops_u32(bank.file+0x1c),base=ops_u32(bank.file+module+0x2c);
    size_t second=module+0x48,base2=ops_u32(bank.file+second+0x2c);
    assert(module<bank.file_len && second<bank.file_len && base<bank.file_len && base2<bank.file_len);
    unsigned char *copy=malloc(bank.file_len);assert(copy);const unsigned char *original=bank.file;
#define BAD(off,width,val) malformed(&bank,copy,original,bank.file_len,base+(off),(width),(val))
    BAD(0x64,1,0);
    BAD(0x6c,4,0x7fc00000u);
    BAD(0x70,2,32768);
    BAD(0xb8,4,0);
    BAD(0xc0,4,0);
    BAD(0x11c,4,1);
    BAD(0x12c,4,0);
    BAD(0x154,1,1);
    BAD(0x158,4,1);
    BAD(0x174,4,0);
    BAD(0x30c,4,0);
    BAD(0x310,4,1);
    BAD(0x174,4,(uint32_t)voice.amplitude[1]);
    BAD(0x11c,4,0x7f800000u);
    BAD(0x138,4,0);
    BAD(0x130,4,0);
    BAD(0x118,4,0);
    BAD(0x23c,4,0);
    BAD(0x41c,4,0x7fc00000u);
    BAD(0x334,4,UINT32_MAX);
    BAD(0x17c,1,1);
    BAD(0x188,4,UINT32_MAX);
#undef BAD
#define BAD(off,width,val) malformed(&bank,copy,original,bank.file_len,base2+(off),(width),(val))
    BAD(0x78,4,0);
    BAD(0x80,4,0);
    BAD(0x88,4,0x7fc00000u);
    BAD(0x8c,2,32768);
    BAD(0xac,4,0);
#undef BAD
    bank.file=(unsigned char *)original;
    free(copy);sfx_bank_close(&bank);
}
int main(void) {
    null_cases();
    const char *root=getenv("OPENUG2_DATA");
    if(!root || !*root){puts("installed hydraulic voice: SKIP (OPENUG2_DATA unset)");return 0;}
    installed(root);puts("hydraulic voice checks passed");return 0;
}

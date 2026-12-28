#include "speech.h"
#include "outspeech_alloc.h"
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)
static void le32(unsigned char *p, uint32_t v)
{ p[0]=(unsigned char)v; p[1]=(unsigned char)(v>>8); p[2]=(unsigned char)(v>>16); p[3]=(unsigned char)(v>>24); }
static int wav(const char *path, Speech *clip)
{
    uint32_t samples=(uint32_t)(((uint64_t)speech_samples(clip)*44100u+speech_rate(clip)-1)/speech_rate(clip));
    unsigned char head[44]={0};
    memcpy(head,"RIFF",4); le32(head+4,36+samples*2); memcpy(head+8,"WAVEfmt ",8);
    le32(head+16,16); head[20]=1; head[22]=1; le32(head+24,44100);
    le32(head+28,88200); head[32]=2; head[34]=16; memcpy(head+36,"data",4); le32(head+40,samples*2);
    FILE *f=fopen(path,"wb"); if (!f) return 0;
    int ok=fwrite(head,1,sizeof head,f)==sizeof head && speech_play(clip,1.0f)>0, signal=0;
    while (ok && samples) {
        int16_t pcm[1024]={0}; unsigned n=samples<1024?samples:1024;
        speech_render(clip,pcm,(int)n);
        for (unsigned i=0;i<n;++i) {
            signal |= pcm[i]>128 || pcm[i]<-128;
            unsigned value=(uint16_t)pcm[i];
            if (fputc(value&255,f)==EOF || fputc(value>>8,f)==EOF) { ok=0; break; }
        }
        samples-=n;
    }
    speech_stop(clip);
    return fclose(f)==0 && ok && signal;
}
static double seconds(void)
{
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}
int main(void)
{
    outspeech_alloc_self_test();
    SpeechOutrunSession state={0}; unsigned m=0,v=0;
    CHECK(!speech_outrun_result(&state,1,0,&m,&v));
    CHECK(speech_outrun_start(&state,0,3,&m,&v) && m==0x20 && v==0x200);
    CHECK(!speech_outrun_start(&state,0,0,&m,&v));
    CHECK(speech_outrun_result(&state,1,0,&m,&v) && m==0x40 && v==0x200);
    CHECK(!speech_outrun_result(&state,1,0,&m,&v));
    CHECK(speech_outrun_start(&state,0,0,&m,&v));
    CHECK(speech_outrun_result(&state,0,0,&m,&v) && m==0x80 && v==0x200);
    static const unsigned voices[]={1,2,4,8,0x200};
    for (unsigned i=0;i<5;++i) for (unsigned won=0;won<2;++won) for (unsigned r=0;r<2;++r) {
        CHECK(speech_outrun_start(&state,1,i,&m,&v) && m==1 && v==voices[i]);
        CHECK(speech_outrun_result(&state,(int)won,r,&m,&v) && v==voices[i]);
        CHECK(m==(won ? (r?16u:8u) : (r?2u:4u)));
    }
    puts("first and repeated moments and retained voice: PASS");
    unsigned char idx[0xa0]={0}, bad[8]={0};
    le32(idx,1); le32(idx+4,1); le32(idx+0x5c,17); le32(idx+0x60,0x80);
    idx[0x80]=0x28; idx[0x82]=5; idx[0x84]=3; idx[0x85]=1;
    idx[0x8e]=3; idx[0x8f]=5; idx[0x90]=9;
    CHECK(!speech_outrun_load("/this/path/does/not/exist"));
    CHECK(!speech_outrun_from_index(idx,2,bad,sizeof bad));
    SpeechOutrun *synthetic=speech_outrun_from_index(idx,sizeof idx,bad,sizeof bad);
    CHECK(synthetic && speech_outrun_count(synthetic)==1);
    size_t missing;
    CHECK(speech_outrun_select_id(synthetic,32,512,0,&missing));
    CHECK(!speech_outrun_decode(synthetic,missing));
    CHECK(!speech_outrun_select_id(synthetic,1u<<12,512,0,&missing));
    CHECK(!speech_outrun_select_id(synthetic,1,3,0,&missing));
    speech_outrun_destroy(synthetic);
    puts("synthetic missing, damaged and unknown masks: PASS");
    OutspeechAllocSnapshot baseline=outspeech_alloc_snapshot();
    const char *root=getenv("OPENUG2_DATA"); CHECK(root && *root);
    double load_begin=seconds(); SpeechOutrun *bank=speech_outrun_load(root);
    CHECK(bank && speech_outrun_count(bank)==599);
    printf("index only: %zu bytes held, %.3f ms load (worker-only in game)\n",
           outspeech_alloc_snapshot().bytes, (seconds()-load_begin)*1000.0);
    size_t bytes=0, largest_pcm=0, largest_id=0, longest_id=0; double longest=0;
    clock_t begin=clock();
    for (size_t i=0;i<speech_outrun_count(bank);++i) {
        double take_begin=seconds(); Speech *s=speech_outrun_decode(bank,i);
        double elapsed=seconds()-take_begin;
        CHECK(s && speech_samples(s) && speech_rate(s)==22050); bytes+=speech_bytes(s);
        if(speech_bytes(s)>largest_pcm){largest_pcm=speech_bytes(s);largest_id=i;}
        if(elapsed>longest){longest=elapsed;longest_id=i;}
        CHECK(outspeech_alloc_snapshot().bytes<4u*1024u*1024u);
        speech_destroy(s);
    }
    printf("installed takes: 599 sequential decodes, %zu PCM bytes total, CPU %.2f s\n",bytes,(double)(clock()-begin)/CLOCKS_PER_SEC);
    printf("longest take: id=%zu %.3f ms wall; largest PCM %zu; peak held %zu bytes\n",
           longest_id,longest*1000.0,largest_pcm,outspeech_alloc_snapshot().peak);
    Speech *active=speech_outrun_decode(bank,largest_id);CHECK(active);
    Speech *ready=speech_outrun_decode(bank,largest_id);CHECK(ready);
    CHECK(outspeech_alloc_snapshot().peak<4u*1024u*1024u);
    printf("largest active plus replacement decode: peak %zu bytes: PASS\n",outspeech_alloc_snapshot().peak);
    speech_destroy(active);speech_destroy(ready);
    CHECK(!speech_outrun_select_id(bank,0x100u,0x200u,0,&missing));
    CHECK(!speech_outrun_select_id(bank,1u,0x10u,0,&missing));
    size_t recent[7];for(int j=0;j<7;++j)recent[j]=SIZE_MAX;
    for (int i=0;i<80;++i) {
        size_t id;CHECK(speech_outrun_select_id(bank,1u,1u,(unsigned)i,&id));
        for (int j=0;j<7;++j) CHECK(id!=recent[j]);
        for (int j=6;j>0;--j) recent[j]=recent[j-1];
        recent[0]=id;
    }
    puts("selection excludes the previous seven takes: PASS");
    size_t first[3];
    for (int i=0;i<3;++i) {
        CHECK(speech_outrun_select_id(bank,0x40u,0x200u,0,&first[i]));
        for (int j=0;j<i;++j) CHECK(first[i]!=first[j]);
        CHECK(speech_outrun_select_id(bank,1u,2u,(unsigned)i,&missing));
    }
    CHECK(speech_outrun_select_id(bank,0x40u,0x200u,0,&missing) && missing==first[0]);
    puts("oldest fallback and per-voice history isolation: PASS");
    begin=clock();double max_select=0;
    for (unsigned i=0;i<10000;++i) {
        double start=seconds();CHECK(speech_outrun_select_id(bank,1u,1u,i,&missing));
        double elapsed=seconds()-start;if(elapsed>max_select)max_select=elapsed;
    }
    printf("selection CPU: %.3f us/request; max wall %.3f ms (10000 calls)\n",
           (double)(clock()-begin)*1000000.0/CLOCKS_PER_SEC/10000.0,max_select*1000.0);
    CHECK(mkdir("build/scratch/voice",0777)==0 || errno==EEXIST);
    static const char *moments[]={"start","loss_b","loss_a","win_a","win_b","first_start","first_win","first_loss"};
    int exported=0;
    for (unsigned j=0;j<8;++j) for (unsigned i=0;i<5;++i) {
        if (j>=5 && i!=4) continue;
        size_t id;CHECK(speech_outrun_select_id(bank,1u<<j,voices[i],0,&id));
        Speech *s=speech_outrun_decode(bank,id); CHECK(s);
        char path[128]; snprintf(path,sizeof path,"build/scratch/voice/%s_voice_%03x.wav",moments[j],voices[i]);
        CHECK(wav(path,s)); speech_destroy(s); ++exported;
    }
    printf("exported %d audible moment/voice selections: PASS\n",exported);
    speech_outrun_destroy(bank);
    OutspeechAllocSnapshot held=outspeech_alloc_snapshot();
    CHECK(held.bytes==baseline.bytes && held.blocks==baseline.blocks && held.unknown_frees==baseline.unknown_frees);
    CHECK(held.peak+(256u<<10)<4u*1024u*1024u);
    printf("bounded memory and full release: peak %zu bytes: PASS\n",held.peak);
    return 0;
}

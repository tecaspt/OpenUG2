#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rival_mix.h"
static void clear(const RivalMix *m) {
    assert(!m->distance.loaded && m->gain[0]==0 && m->gain[1]==0 && m->gain[2]==0);
}
static void check(unsigned char *d, size_t n, unsigned output) {
    RivalMix m; float player, sound;
    assert(rival_mix_parse(d,n,output,&m) && m.distance.loaded);
    assert(mix_output_db(d,n,1,0,&player) && mix_output_db(d,n,2,output,&sound));
    const unsigned turbo[3]={0,1,2}, skid[3]={3,5,4};
    const unsigned *dest=output==1?turbo:skid;
    for (int i=0;i<3;i++) {
        float voice; assert(mix_destination_gain(d,n,2,output,dest[i],&voice));
        assert(fabsf(m.gain[i]-powf(10,(sound-player)/20)*voice)<1e-5f);
    }
    unsigned count; const unsigned char *list=mix_voice_list(d,n,2,output,&count);
    assert(list && count>=3);
    size_t off=(size_t)(list-d); unsigned char first[4],last[4];
    memcpy(first,d+off,4); memcpy(last,d+off+8,4);
    memcpy(d+off,last,4); memcpy(d+off+8,first,4);
    RivalMix reordered; assert(rival_mix_parse(d,n,output,&reordered));
    for (int i=0;i<3;i++) assert(fabsf(m.gain[i]-reordered.gain[i])<1e-6f);
    memcpy(d+off,first,4); memcpy(d+off+8,last,4);
    memcpy(d+off+8,first,4);
    memset(&reordered,0x55,sizeof reordered);
    assert(!rival_mix_parse(d,n,output,&reordered)); clear(&reordered);
    memcpy(d+off+8,last,4);
    memset(&reordered,0x55,sizeof reordered);
    assert(!rival_mix_parse(d,off+2,output,&reordered)); clear(&reordered);
}
int main(int argc,char **argv) {
    assert(argc==2); const char *names[]={"MAPOUTPUT.mxb","MAPOUTPUTDFT.mxb","MAPOUTPUTDRG.mxb","MAPOUTPUTURL.mxb"};
    RivalMix m; memset(&m,0x55,sizeof m); assert(!rival_mix_parse(NULL,0,1,&m)); clear(&m);
    for (unsigned j=0;j<4;j++) {
        char path[2048]; int len=snprintf(path,sizeof path,"%s/SOUND/MIXMAPS/%s",argv[1],names[j]);
        assert(len>0 && (size_t)len<sizeof path); FILE *f=fopen(path,"rb"); assert(f);
        assert(!fseek(f,0,SEEK_END)); long size=ftell(f); assert(size>0 && size<1024*1024);
        rewind(f); unsigned char *data=malloc((size_t)size); assert(data);
        assert(fread(data,1,(size_t)size,f)==(size_t)size); fclose(f);
        check(data,(size_t)size,1); check(data,(size_t)size,3);
        memset(&m,0x55,sizeof m); assert(!rival_mix_parse(data,(size_t)size,2,&m)); clear(&m);
        free(data);
    }
    puts("rival mix tests passed"); return 0;
}

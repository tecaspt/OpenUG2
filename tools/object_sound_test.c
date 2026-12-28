/* Sound material join: valid fixtures, corrupt bounds, and optional installed data. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "object_sound.h"

static void put16(unsigned char *p,unsigned v) { p[0]=(unsigned char)v;p[1]=(unsigned char)(v>>8); }
static void put32(unsigned char *p,uint32_t v) { put16(p,v);put16(p+2,v>>16); }
static void fixture(unsigned char c[296],unsigned char s[144]) {
    memset(c,0,296);memset(s,0,144);
    put32(c,0x34026);put32(c+4,264); /* aligned payload at 16, 1 record */
    put32(c+16+0x80,123);put32(c+16+0xdc,456);
    put32(c+272,0x34107);put32(c+276,16);put16(c+280,5);put16(c+282,7);
    put16(c+288,6);put16(c+290,8);
    put32(s,0x34027);put32(s+4,136);put16(s+16+12,1);
    put32(s+32,123);put16(s+36,0);
}
static unsigned char *read_file(const char *path,long *size) {
    FILE *f=fopen(path,"rb");assert(f);assert(!fseek(f,0,SEEK_END));*size=ftell(f);assert(*size>=0);rewind(f);
    unsigned char *data=malloc((size_t)*size);assert(data);assert(fread(data,1,(size_t)*size,f)==(size_t)*size);fclose(f);return data;
}
int main(int argc,char **argv) {
    unsigned char c[296],s[144];ObjectSoundMap m={0};uint32_t hash;
    fixture(c,s);assert(object_sound_parse(c,sizeof c,s,sizeof s,&m));
    assert(m.count==1 && object_sound_lookup(&m,5u<<16|7,&hash) && hash==456);
    assert(!object_sound_lookup(&m,6u<<16|8,&hash));object_sound_free(&m);
    assert(!object_sound_parse(c,sizeof c-1,s,sizeof s,&m));
    assert(!object_sound_parse(c,sizeof c,s,sizeof s-1,&m));
    put16(s+28,65535);assert(!object_sound_parse(c,sizeof c,s,sizeof s,&m));
    fixture(c,s);put16(s+36,2);assert(!object_sound_parse(c,sizeof c,s,sizeof s,&m));
    fixture(c,s);put32(s+32,124);assert(object_sound_parse(c,sizeof c,s,sizeof s,&m) && m.count==0);object_sound_free(&m);
    /* Two different physical properties cannot claim the same key or slot. */
    unsigned char c2[544]={0},s2[256]={0};
    put32(c2,0x34026);put32(c2+4,520);
    put32(c2+16+0x80,123);put32(c2+16+0xdc,456);
    put32(c2+272+0x80,123);put32(c2+272+0xdc,789);
    put32(c2+528,0x34107);put32(c2+532,8);put16(c2+536,5);put16(c2+538,7);
    put32(s2,0x34027);put32(s2+4,248);put16(s2+28,2);
    put32(s2+32,123);put32(s2+144,124);
    assert(!object_sound_parse(c2,sizeof c2,s2,sizeof s2,&m));
    put32(c2+272+0x80,124);
    assert(!object_sound_parse(c2,sizeof c2,s2,sizeof s2,&m));
    if(argc==3) {
        long nc,ns;unsigned char *bc=read_file(argv[1],&nc),*bs=read_file(argv[2],&ns);
        assert(object_sound_parse(bc,nc,bs,ns,&m));
        printf("installed object placement join: %zu records\n",m.count);
        assert(m.count==514);object_sound_free(&m);free(bc);free(bs);
    }
    puts("object sound join: PASS");return 0;
}

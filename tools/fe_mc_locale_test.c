#include "fe_mc_locale.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); } } while (0)
static void put16(uint8_t *p, unsigned v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static void put32(uint8_t *p, uint32_t v) { put16(p,v); put16(p+2,v>>16); }
int main(void) {
    uint8_t d[0x48] = {0}; char out[256];
    memcpy(d,"LOCH",4); put32(d+4,0x14); put32(d+8,1); put16(d+12,1); put32(d+16,0x28);
    memcpy(d+0x14,"LOCI",4); put32(d+0x18,0x14); put32(d+0x1c,1); put16(d+0x24,7);
    memcpy(d+0x28,"LOCL",4); put32(d+0x2c,0x20); put32(d+0x34,1); put32(d+0x38,0x14);
    put16(d+0x3c,'A'); put16(d+0x3e,0xd83d); put16(d+0x40,0xde00);
    CHECK(fe_mc_locale_get(d,sizeof d,7,out,sizeof out));
    CHECK(!strcmp(out,"A\xf0\x9f\x98\x80"));
    CHECK(!fe_mc_locale_get(d,sizeof d,8,out,sizeof out));
    CHECK(!fe_mc_locale_get(d,sizeof d,7,out,5));
    CHECK(!fe_mc_locale_get(d,0x43,7,out,sizeof out));
    put16(d+0x40,0x41); CHECK(!fe_mc_locale_get(d,sizeof d,7,out,sizeof out));
    put32(d+0x1c,0xffffffffu); CHECK(!fe_mc_locale_get(d,sizeof d,7,out,sizeof out));
    CHECK(fe_mc_format("Save %s: %1", "Driver", out, sizeof out) && !strcmp(out,"Save Driver: Driver"));
    CHECK(!fe_mc_format("%1", "Driver", out, 4));
    const char *root=getenv("OPENUG2_DATA");
    if (root && *root) {
        char path[1024]; uint8_t buf[4096];
        snprintf(path,sizeof path,"%s/memcard/LOCALE_ENGLISH.loc",root);
        FILE *f=fopen(path,"rb"); CHECK(f != NULL);
        if (f) {
            size_t n=fread(buf,1,sizeof buf,f); fclose(f);
            CHECK(fe_mc_locale_get(buf,n,5,out,sizeof out) && !strcmp(out,"Continue"));
            CHECK(fe_mc_locale_get(buf,n,8,out,sizeof out) && !strcmp(out,"Save complete."));
            CHECK(fe_mc_locale_get(buf,n,9,out,sizeof out) && !strcmp(out,"Unable to save %1."));
            CHECK(fe_mc_locale_file(root,"English",5,out,sizeof out) && !strcmp(out,"Continue"));
            CHECK(!fe_mc_locale_file(root,"../English",5,out,sizeof out));
        }
    }
    printf("fe_mc_locale_test: %d checks, %d failures\n",checks,failures);
    return failures != 0;
}

/* Whole-language loading and fallback; generated data only. */
#include "ugui/ugui_assets.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static void put32(unsigned char *p, unsigned v) {
    p[0]=(unsigned char)v; p[1]=(unsigned char)(v>>8);
    p[2]=(unsigned char)(v>>16); p[3]=(unsigned char)(v>>24);
}
static void make_table(const char *name, int count, int broken, unsigned char accent) {
    unsigned char b[1024]={0};
    const unsigned tab=16+4+512, area=tab+(unsigned)count*8;
    unsigned end=area;
    put32(b,0x39000); put32(b+8,16); put32(b+12,(unsigned)count);
    put32(b+16,tab); put32(b+20,area); put32(b+24,256);
    for(int i=0;i<count;i++) {
        put32(b+8+tab+i*8,100u+(unsigned)i);
        put32(b+8+tab+i*8+4,end-area);
        if (broken!=4) b[8+end++]=i==0 && accent ? accent : (unsigned char)('A'+i);
        b[8+end++]=0;
    }
    put32(b+4,end);
    if(broken==1) put32(b+8+tab+4,99999);
    char path[256]; snprintf(path,sizeof path,"build/scratch/lang-assets/LANGUAGES/%s.bin",name);
    FILE *f=fopen(path,"wb"); assert(f);
    assert(fwrite(b,1,8+end,f)==8+end);
    if(broken==2) assert(fwrite("x",1,1,f)==1);
    if(broken==3) assert(fwrite(b,1,8+end,f)==8+end);
    assert(fclose(f)==0);
}
static void extended_map_test(void) {
    unsigned char b[1024]={0};
    const unsigned mapsize=385, tab=16+4+mapsize*2, area=tab+8;
    unsigned char *p=b+8, *map=p+20;
    put32(b,0x39000); put32(b+4,area+3);
    put32(p,16); put32(p+4,1); put32(p+8,tab); put32(p+12,area);
    put32(p+16,mapsize);
    map[0x80*2]=2;                 /* lead: map slot 256 + trail offset */
    map[256*2]=0x00; map[256*2+1]=0xac;  /* U+AC00 */
    put32(p+tab,77); put32(p+tab+4,0);
    p[area]=0x80; p[area+1]=0x80; p[area+2]=0;
    UgStrTab t; ug_strtab_init(&t); char err[160];
    assert(ug_strtab_load(&t,b,8+area+3,err,sizeof err));
    assert(!strcmp(ug_strtab_get(&t,77),"\xea\xb0\x80"));
    p[area+1]=0;
    assert(!ug_strtab_load(&t,b,8+area+3,err,sizeof err));
    assert(!strcmp(ug_strtab_get(&t,77),"\xea\xb0\x80"));
    p[area+1]=0x7f;
    assert(!ug_strtab_load(&t,b,8+area+3,err,sizeof err));
    p[area+1]=0x80; map[0x80*2]=4;
    assert(!ug_strtab_load(&t,b,8+area+3,err,sizeof err));
    map[0x80*2]=2; map[256*2+1]=0;
    assert(!ug_strtab_load(&t,b,8+area+3,err,sizeof err));
    map[256*2+1]=0xd8; /* U+D800 is not a Unicode scalar value */
    assert(!ug_strtab_load(&t,b,8+area+3,err,sizeof err));
    assert(!strcmp(ug_strtab_get(&t,77),"\xea\xb0\x80"));
    ug_strtab_free(&t);
}
int main(void) {
    (void)mkdir("build/scratch",0755);
    (void)mkdir("build/scratch/lang-assets",0755);
    (void)mkdir("build/scratch/lang-assets/LANGUAGES",0755);
    const char *root="build/scratch/lang-assets";
    extended_map_test();
    char font_name[64];
    ug_assets_font_name("Korean", "ConduitMdITC_TT21i.ffn", font_name, sizeof font_name);
    assert(!strcmp(font_name, "conduitmditc_tt21i_korean"));
    ug_assets_font_name("Korean", "ConduitMdITC_TT14i.ffn", font_name, sizeof font_name);
    assert(!strcmp(font_name, "conduitmditc_tt14i_korean"));
    ug_assets_font_name("Korean", "Speedo.ffn", font_name, sizeof font_name);
    assert(!strcmp(font_name, "speedo"));
    ug_assets_font_name("French", "ConduitMdITC_TT21i.ffn", font_name, sizeof font_name);
    assert(!strcmp(font_name, "conduitmditc_tt21i"));
    make_table("English",2,0,0);
    make_table("French",2,0,0xe9);
    make_table("Short",1,0,0);
    make_table("Broken",2,1,0);
    make_table("Tail",2,2,0);
    make_table("Duplicate",2,3,0);
    make_table("Empty",2,4,0);
    UgStrTab t; ug_strtab_init(&t); char err[160];
    assert(ug_assets_load_language(&t,root,"English",err,sizeof err));
    assert(!strcmp(ug_strtab_get(&t,100),"A"));
    const char *bad[]={"Short","Broken","Tail","Duplicate","Empty","../English","Missing"};
    for(size_t i=0;i<sizeof bad/sizeof *bad;i++) {
        assert(!ug_assets_load_language(&t,root,bad[i],err,sizeof err));
        assert(!strcmp(ug_strtab_get(&t,100),"A"));
    }
    assert(ug_assets_load_language(&t,root,"French",err,sizeof err));
    assert(!strcmp(ug_strtab_get(&t,100),"\xc3\xa9"));
    UgFGlyph glyphs[1]={{.cp=0xe9}};
    UgFace face={0}; face.g=glyphs; face.ng=1; face.tex=1;
    UgAssets fonts={0}; fonts.face=&face; fonts.nface=1; fonts.main_face=0;
    uint32_t missing=0;
    assert(ug_assets_language_supported(&fonts,root,"French",&missing));
    face.tex=0;
    assert(!ug_assets_language_supported(&fonts,root,"French",&missing));
    face.tex=1; face.ng=0;
    assert(!ug_assets_language_supported(&fonts,root,"French",&missing));
    assert(missing==0xe9);
    ug_assets_set_language("Short");
    UgAssets assets; char msg[256];
    (void)ug_assets_open(&assets,root,NULL,msg,sizeof msg);
    assert(!strcmp(assets.language,"English"));
    assert(!strcmp(ug_strtab_get(&assets.strings,100),"A"));
    ug_assets_close(&assets);
    ug_assets_set_language("French");
    (void)ug_assets_open(&assets,root,NULL,msg,sizeof msg);
    assert(!strcmp(assets.language,"French"));
    assert(!strcmp(ug_strtab_get(&assets.strings,100),"\xc3\xa9"));
    ug_assets_close(&assets);
    ug_assets_set_language(NULL);
    ug_strtab_free(&t);
    puts("language_assets_test: PASS");
    return 0;
}

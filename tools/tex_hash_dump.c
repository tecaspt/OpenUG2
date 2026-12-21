/* Enumerate TPK texture payload hashes without writing image data.
 * cc -O2 -D_DEFAULT_SOURCE -Wno-unused-function tools/tex_hash_dump.c -o tex_hash_dump -lcrypto -lm -lz
 * ./tex_hash_dump GAME_ROOT > textures.tsv
 */
#define _XOPEN_SOURCE 700
#include "../src/nfsu2.h"
#include <openssl/evp.h>
#include <ftw.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>

static void output(const char *path, const unsigned char *name, uint32_t key,
                   int w, int h, const char *fmt, const unsigned char *data, size_t n) {
    unsigned char hash[EVP_MAX_MD_SIZE]; unsigned int hn=0;
    if (!EVP_Digest(data,n,hash,&hn,EVP_md5(),NULL)) return;
    printf("%s\t",path);
    for (int j=0;j<24 && name[j]>=32 && name[j]<127;j++) putchar(name[j]=='\t'?' ':name[j]);
    printf("\t%08x\t%d\t%d\t%s\t",key,w,h,fmt);
    for (unsigned j=0;j<hn;j++) printf("%02x",hash[j]);
    putchar('\n');
}
static size_t data_size(unsigned fmt,int w,int h) {
    if (w<1 || h<1 || w>4096 || h>4096) return 0;
    if (fmt==0x22 || fmt==0x24 || fmt==0x26)
        return (size_t)((w+3)/4)*((h+3)/4)*(fmt==0x22?8:16);
    if (fmt==0x20) return (size_t)w*h*4;
    if (fmt==0x08) return (size_t)w*h;
    return 0;
}
static const char *fmtname(unsigned fmt) {
    switch(fmt) { case 0x22:return "D3DFMT_DXT1"; case 0x24:return "D3DFMT_DXT3";
    case 0x26:return "D3DFMT_DXT5"; case 0x20:return "D3DFMT_A8R8G8B8";
    case 0x08:return "D3DFMT_P8"; default:return "unknown"; }
}
static const unsigned char *safe_slots(const unsigned char *d,long len,uint32_t *sz) {
    for(long i=0;i+8<=len;i++) if(n2_u32(d+i)==0xb3310000u) {
        uint32_t size=n2_u32(d+i+4); long start=i+8;
        if(size>(uint64_t)(len-start)) continue;
        long end=start+size;
        for(long p=start;p+8<=end;) {
            uint32_t tag=n2_u32(d+p), n=n2_u32(d+p+4);
            if(n>(uint64_t)(end-p-8)) break;
            if(tag==0x33310003u) { *sz=n; return d+p+8; }
            p+=8+n;
        }
    }
    return NULL;
}
static void file_scan(const char *path) {
    long len=0; unsigned char *d=n2_read_file(path,&len); if(!d)return;
    N2Tpk t=n2_tpk_open(d,len);
    for(int b=0;b<t.nblk;b++) {
        long end=t.blk[b].hbeg+t.blk[b].hsize, base=t.blk[b].dbase;
        for(long i=t.blk[b].hbeg;i+0x40<end;i++) {
            if(!((d[i]>='A'&&d[i]<='Z')||(d[i]>='0'&&d[i]<='9'))||d[i+0x17])continue;
            int w=d[i+0x38]|d[i+0x39]<<8,h=d[i+0x3a]|d[i+0x3b]<<8;
            unsigned fmt=d[i+0x3e]; size_t size=data_size(fmt,w,h); uint32_t off=n2_u32(d+i+0x24);
            if(size && base>=0 && base<=len && off<=(uint64_t)(len-base) && size<=(uint64_t)(len-base-off)) {
                output(path,d+i,n2_u32(d+i+0x18),w,h,fmtname(fmt),d+base+off,size);
                if(fmt==0x08) {
                    uint32_t pal=n2_u32(d+i+0x28), palsz=n2_u32(d+i+0x30);
                    if(palsz>=1024 && pal<=(uint64_t)(len-base) && 1024<=(uint64_t)(len-base-pal)) {
                        unsigned char *bgra=malloc(size*4);
                        if(bgra) {for(size_t k=0;k<size;k++) memcpy(bgra+k*4,d+base+pal+d[base+off+k]*4,4);
                            output(path,d+i,n2_u32(d+i+0x18),w,h,"D3DFMT_A8R8G8B8",bgra,size*4); free(bgra);}
                    }
                }
            }
            i+=0x7b;
        }
    }
    /* Car slots contain individually compressed streams and a trailing header. */
    uint32_t sz=0; const unsigned char *slots=safe_slots(d,len,&sz);
    if(slots && (uint64_t)(slots-d)+sz<=(uint64_t)len) for(uint32_t i=0;i+24<=sz;i+=24) {
        uint32_t key=n2_u32(slots+i),off=n2_u32(slots+i+4),enc=n2_u32(slots+i+8),dec=n2_u32(slots+i+12),hfe=n2_u32(slots+i+16);
        if(!dec || dec>256u*1024*1024 || off>(uint64_t)len || enc>(uint64_t)len-off)continue;
        unsigned char *raw=malloc(dec); if(!raw)continue;
        int huff=enc>=20 && !memcmp(d+off,"HUFF",4);
        int ok=huff?n2_huff(d+off+16,enc-16,raw,dec):n2_jdlz(d+off,enc,raw,dec);
        if(ok==(int)dec) {
            long pos=(long)dec-(long)hfe+0x88; unsigned fmt=0; int w=0,h=0; const unsigned char *name=(const unsigned char*)"";
            if(huff && dec>=144 && n2_u32(raw+dec-144+0x18)==key) {
                name=raw+dec-144; w=name[0x38]|name[0x39]<<8; h=name[0x3a]|name[0x3b]<<8;
                uint32_t f=n2_u32(name+0x84); fmt=f==0x31545844?0x22:f==0x33545844?0x24:f==0x35545844?0x26:0;
                pos=dec-144;
            } else if(pos>=24 && pos+0x28<=dec && n2_u32(raw+pos)==key) {
                name=raw+pos-24; w=raw[pos+0x20]|raw[pos+0x21]<<8; h=raw[pos+0x22]|raw[pos+0x23]<<8; fmt=raw[pos+0x26];
            }
            size_t size=data_size(fmt,w,h);
            if(size && pos>=0 && size<=(size_t)pos) output(path,name,key,w,h,fmtname(fmt),raw,size);
        }
        free(raw);
    }
    free(t.blk); free(d);
}
static int visit(const char *path,const struct stat *st,int type,struct FTW *ftw) {
    (void)st;(void)ftw; if(type==FTW_F) file_scan(path); return 0;
}
int main(int argc,char **argv) {
    if(argc!=2){fprintf(stderr,"usage: %s GAME_ROOT\n",argv[0]);return 2;}
    puts("path\tname\tkey\twidth\theight\tformat\tmd5");
    const char *dirs[]={"GLOBAL","FRONTEND","TRACKS","CARS"}; int rc=0;
    for(size_t i=0;i<sizeof dirs/sizeof *dirs;i++) {char p[PATH_MAX];
        if(snprintf(p,sizeof p,"%s/%s",argv[1],dirs[i]) >= (int)sizeof p || nftw(p,visit,16,FTW_PHYS)) {perror(p); rc=1;}}
    return rc;
}

#include "../src/car_hull.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); return 0; } } while (0)

typedef struct { unsigned char b[2048]; size_t n; } Buf;
static void u32(Buf *b, uint32_t x) {
    b->b[b->n++]=(unsigned char)x; b->b[b->n++]=(unsigned char)(x>>8);
    b->b[b->n++]=(unsigned char)(x>>16); b->b[b->n++]=(unsigned char)(x>>24);
}
static void f32(Buf *b, float x) { uint32_t v; memcpy(&v,&x,4); u32(b,v); }
static size_t begin_chunk(Buf *b,uint32_t tag) { size_t p=b->n; u32(b,tag); u32(b,0); return p; }
static void end_chunk(Buf *b,size_t p) {
    uint32_t n=(uint32_t)(b->n-p-8);
    b->b[p+4]=(unsigned char)n; b->b[p+5]=(unsigned char)(n>>8);
    b->b[p+6]=(unsigned char)(n>>16); b->b[p+7]=(unsigned char)(n>>24);
}
typedef struct { size_t header, vertices, adjacent; } Shape;

static Shape mesh(Buf *b,const char *name,const float *ys,size_t count,int pad) {
    size_t h=begin_chunk(b,0x39200u);
    for(int i=0;i<pad;i+=4)u32(b,0x11111111u);
    size_t fields=b->n;
    uint32_t hash=UINT32_MAX;
    for(const unsigned char *p=(const unsigned char *)name;*p;p++)hash=hash*33u+*p;
    u32(b,3); u32(b,3); u32(b,0); u32(b,0); u32(b,1); u32(b,(uint32_t)count); u32(b,hash);
    memcpy(b->b+b->n,name,strlen(name)+1);
    b->n=fields+88;
    end_chunk(b,h);
    size_t v=begin_chunk(b,0x39201u);
    for(size_t i=0;i<count;i++) {
        b->n+=16;
        f32(b,1); f32(b,ys[i]); f32(b,2);
        b->n+=20;
    }
    end_chunk(b,v);
    size_t a=begin_chunk(b,0x39202u);
    u32(b,0); end_chunk(b,a);
    return (Shape){fields,v,a};
}

static Shape fixture(Buf *b,int pad,int duplicate) {
    memset(b,0,sizeof *b);
    size_t m=begin_chunk(b,0x80034020u);
    const float wheel[]={-20,20}, body[]={-0.8f,1.1f,0.2f}, other[]={-3,3};
    mesh(b,"PEUGOT_W01_CV",wheel,2,pad);
    Shape chassis=mesh(b,"PEUGOT_CV",body,3,pad);
    if(duplicate)mesh(b,"PEUGOT_CV",other,2,0);
    end_chunk(b,m);
    return chassis;
}

static int near(float a,float b) { return fabsf(a-b)<1e-6f; }

static int synthetic(void) {
    Buf b;
    float w=-1;
    for(int pad=0;pad<=12;pad+=4) {
        fixture(&b,pad,0);
        CHECK(car_hull_half_width(b.b,(long)b.n,"peugot",&w) && near(w,0.95f));
    }
    fixture(&b,8,1);
    CHECK(car_hull_half_width(b.b,(long)b.n,"PEUGOT",&w) && near(w,0.95f));

    w=7;
    Shape q=fixture(&b,4,0);
    CHECK(!car_hull_half_width(b.b,(long)b.n,"CIVIC",&w));
    CHECK(!car_hull_half_width(NULL,(long)b.n,"PEUGOT",&w));
    CHECK(!car_hull_half_width(b.b,-1,"PEUGOT",&w));
    CHECK(!car_hull_half_width(b.b,(long)b.n,NULL,&w));
    CHECK(!car_hull_half_width(b.b,(long)b.n,"",&w));
    CHECK(!car_hull_half_width(b.b,(long)b.n,"PEUGOT",NULL));
    CHECK(!car_hull_half_width(b.b,(long)b.n,"01234567890123456789012345678",&w));
    for(long len=0;len<(long)b.n;len++)CHECK(!car_hull_half_width(b.b,len,"PEUGOT",&w));
    CHECK(w==7);

    const size_t corrupt[]={q.header+20,q.header+24,q.vertices,q.vertices+4,q.adjacent,q.adjacent+4};
    for(size_t i=0;i<sizeof corrupt/sizeof corrupt[0];i++) {
        b.b[corrupt[i]]^=0x40;
        CHECK(!car_hull_half_width(b.b,(long)b.n,"PEUGOT",&w) && w==7);
        b.b[corrupt[i]]^=0x40;
    }
    for(int axis=0;axis<3;axis++) {
        size_t len=b.n;
        b.n=q.vertices+8+16+4*axis;
        f32(&b,NAN);
        b.n=len;
        CHECK(!car_hull_half_width(b.b,(long)b.n,"PEUGOT",&w) && w==7);
        q=fixture(&b,4,0);
    }
    return 1;
}

static int installed(const char *root,const char *car,float want) {
    char path[1024]; snprintf(path,sizeof path,"%s/CARS/%s/GEOMETRY.BIN",root,car);
    FILE *f=fopen(path,"rb");
    if(!f){printf("SKIP missing chassis file for %s\n",car);return 1;}
    if(fseek(f,0,SEEK_END)){fclose(f);return 0;} long n=ftell(f);
    if(n<0||fseek(f,0,SEEK_SET)){fclose(f);return 0;}
    unsigned char *data=malloc((size_t)n); if(!data){fclose(f);return 0;}
    int ok=fread(data,1,(size_t)n,f)==(size_t)n; fclose(f); float w=0;
    ok=ok&&car_hull_half_width(data,n,car,&w)&&near(w,want); free(data);
    if(!ok)fprintf(stderr,"installed hull mismatch: %s\n",car);
    else printf("%s collision half-width %.8f m\n",car,w);
    return ok;
}
int main(int argc,char **argv) {
    if(!synthetic())return 1;
    if(argc>1 && (!installed(argv[1],"PEUGOT",0.84307674f) ||
                  !installed(argv[1],"CIVIC",0.85892829f)))return 1;
    puts("car_hull_test: ok"); return 0;
}

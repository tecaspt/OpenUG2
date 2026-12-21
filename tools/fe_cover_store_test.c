#include "fe_cover_store.h"
#include "fe_cover_tex.h"
#include "fe_cover_capture.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif
static int checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); } } while (0)
static void forgotten(void *ctx, int index) { *(int *)ctx = index + 1; }
int main(void) {
    uint8_t sample[] = {1,2,3, 4,5,6, 7,8,9, 10,11,12};
    uint8_t *image=malloc(FE_COVER_BYTES), *loaded=malloc(FE_COVER_BYTES);
    CHECK(image && loaded); if (!image || !loaded) { free(image); free(loaded); return 1; }
    CHECK(fe_cover_scale(sample,2,2,image));
    CHECK(!memcmp(image,sample,3));
    CHECK(!memcmp(image+((size_t)511*512+511)*3,sample+9,3));
    CHECK(!fe_cover_scale(sample,0,2,image));
    int w=640,h=480;
    uint8_t *frame=malloc((size_t)w*h*3); CHECK(frame!=NULL);
    if (frame) {
        for (int y=0;y<h;y++) for (int x=0;x<w;x++) {
            uint8_t *p=frame+((size_t)y*w+x)*3;
            p[0]=(uint8_t)x; p[1]=(uint8_t)y; p[2]=(uint8_t)(x>>8);
        }
        CHECK(fe_cover_crop_rgb(frame,&w,&h) && w==333 && h==430);
        CHECK(fe_cover_scale(frame,w,h,loaded));
        CHECK(loaded[0]==150 && loaded[1]==20 && loaded[2]==0);
        size_t last=((size_t)511*512+511)*3;
        CHECK(loaded[last]==(uint8_t)482 && loaded[last+1]==(uint8_t)449 && loaded[last+2]==1);
        free(frame);
    }
    CrAward award={CR_AWARD_MAGAZINE,3}; char path[1024];
    CHECK(!fe_cover_path("build/scratch","../bad",award,path,sizeof path));
    CHECK(!fe_cover_path("build/scratch","Driver",(CrAward){CR_AWARD_DVD,CR_DVD_COVERS},path,sizeof path));
#ifndef _WIN32
    char root[]="build/scratch/cover-test-XXXXXX", profile[1024];
    CHECK(mkdtemp(root)!=NULL);
    snprintf(profile,sizeof profile,"%s/Driver",root);
    CHECK(mkdir(profile,0700)==0);
    CHECK(fe_cover_write(root,"Driver",award,image));
    memset(loaded,0,FE_COVER_BYTES);
    CHECK(fe_cover_read(root,"Driver",award,loaded) && !memcmp(image,loaded,FE_COVER_BYTES));
    image[0]=91;
    CHECK(fe_cover_write(root,"Driver",award,image));
    CHECK(fe_cover_read(root,"Driver",award,loaded) && loaded[0]==91);
    UgAssets *assets=calloc(1,sizeof *assets); CHECK(assets != NULL);
    if (assets) {
        ug_texlib_init(&assets->tex);
        int tex=fe_cover_texture(assets,root,"Driver",award);
        CHECK(tex>0 && assets->tex.t[tex-1].rgba[0]==91 && assets->tex.t[tex-1].rgba[3]==255);
        CHECK(fe_cover_texture(assets,root,"Driver",award)==tex && assets->tex.n==1);
        image[0]=42; CHECK(fe_cover_write(root,"Driver",award,image));
        int forgotten_tex=0;
        fe_cover_texture_invalidate(assets,root,"Driver",award,forgotten,&forgotten_tex);
        int fresh=fe_cover_texture(assets,root,"Driver",award);
        CHECK(forgotten_tex==tex && fresh>0 && assets->tex.t[fresh-1].rgba[0]==42);
        ug_texlib_free(&assets->tex); free(assets);
    }
    CHECK(fe_cover_path(root,"Driver",award,path,sizeof path));
    FILE *f=fopen(path,"ab"); CHECK(f!=NULL);
    if(f) { fputc(0,f); fclose(f); }
    CHECK(!fe_cover_read(root,"Driver",award,loaded));
    remove(path); rmdir(profile); rmdir(root);
#endif
    free(image); free(loaded);
    printf("fe_cover_store_test: %d checks, %d failures\n",checks,failures);
    return failures!=0;
}

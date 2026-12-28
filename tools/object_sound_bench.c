/* Offline cost of joining one region from the loader's existing buffers. */
#include "object_sound.h"
#include <errno.h>
#include <stdio.h>
#include <time.h>

enum { WARMUP = 5, SAMPLES = 50 };

static unsigned char *read_file(const char *path, long *length) {
    FILE *f=fopen(path,"rb");
    if (!f) { perror(path);return NULL; }
    if (fseek(f,0,SEEK_END) || (*length=ftell(f))<0 || fseek(f,0,SEEK_SET)) {
        fclose(f);return NULL;
    }
    unsigned char *bytes=malloc(*length?(size_t)*length:1);
    if (!bytes || fread(bytes,1,(size_t)*length,f)!=(size_t)*length) {
        free(bytes);fclose(f);return NULL;
    }
    fclose(f);return bytes;
}
static double milliseconds(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC,&t)) return -1;
    return (double)t.tv_sec*1000.0+(double)t.tv_nsec/1000000.0;
}
static int compare_double(const void *a,const void *b) {
    double x=*(const double *)a,y=*(const double *)b;
    return (x>y)-(x<y);
}
int main(int argc,char **argv) {
    if (argc!=3) {
        fprintf(stderr,"usage: %s COMPANION.BUN STREAM.BUN\n",argv[0]);return 2;
    }
    long clen=0,slen=0;
    unsigned char *companion=read_file(argv[1],&clen),*stream=read_file(argv[2],&slen);
    if (!companion || !stream) { free(companion);free(stream);return 1; }
    double parse[SAMPLES],lookup[SAMPLES];size_t expected=0;
    volatile uint32_t checksum=0;
    for (int i=-WARMUP;i<SAMPLES;i++) {
        ObjectSoundMap map={0};double start=milliseconds();
        int ok=object_sound_parse(companion,clen,stream,slen,&map);
        double parsed=milliseconds();
        if (!ok || start<0 || parsed<start || (i!=-WARMUP && map.count!=expected)) {
            fprintf(stderr,"join failed or yielded inconsistent count\n");
            object_sound_free(&map);free(companion);free(stream);return 1;
        }
        expected=map.count;
        for (size_t j=0;j<map.count;j++) {
            uint32_t hash;
            if (!object_sound_lookup(&map,map.items[j].key,&hash)) {
                fprintf(stderr,"joined placement missing\n");
                object_sound_free(&map);free(companion);free(stream);return 1;
            }
            checksum^=hash;
        }
        double looked_up=milliseconds();
        object_sound_free(&map);
        if (looked_up<parsed) { free(companion);free(stream);return 1; }
        if (i>=0) { parse[i]=parsed-start;lookup[i]=looked_up-parsed; }
    }
    qsort(parse,SAMPLES,sizeof *parse,compare_double);
    qsort(lookup,SAMPLES,sizeof *lookup,compare_double);
    printf("companion=%ld bytes stream=%ld bytes placements=%zu; warmup=%d samples=%d\n",
           clen,slen,expected,WARMUP,SAMPLES);
    printf("join parse median=%.3f ms p95=%.3f ms; %zu lookups median=%.3f ms p95=%.3f ms\n",
           (parse[24]+parse[25])*.5,parse[47],expected,
           (lookup[24]+lookup[25])*.5,lookup[47]);
    printf("file I/O excluded; lookups model one call per joined placement; checksum=%u\n",checksum);
    printf("join_extra_read_bytes=0 (companion and stream buffers already loaded)\n");
    free(companion);free(stream);return 0;
}

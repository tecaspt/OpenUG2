#include "screen_tint.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
static void near(float a,float b) { assert(fabsf(a-b)<0.001f); }
int main(int argc,char **argv) {
    assert(argc==2); FILE *f=fopen(argv[1],"rb"); if(!f) { perror(argv[1]); return 1; }
    assert(!fseek(f,0,SEEK_END)); long n=ftell(f); assert(n>0); rewind(f);
    unsigned char *data=malloc((size_t)n); assert(data && fread(data,1,(size_t)n,f)==(size_t)n); fclose(f);
    ScreenTint t, reference; float a[7],b[7];
    assert(screen_tint_load(&t,data,(size_t)n));
    assert(screen_tint_sample(&t,0,0,1,a));
    const float sunrise[]={175,204,150,0.823f,0.4f,0.8f,0.15f};
    for(int i=0;i<7;i++) near(a[i],sunrise[i]);
    assert(screen_tint_load(&t,data,(size_t)n)); assert(screen_tint_sample(&t,0,0,0,a));
    const float night[]={74.3f,145,71,0.78f,0.5f,0.68f,0.16f};
    for(int i=0;i<7;i++) near(a[i],night[i]);
    assert(screen_tint_load(&t,data,(size_t)n)); assert(screen_tint_sample(&t,0,0,0.25f,a));
    for(int i=0;i<7;i++) near(a[i],sunrise[i]*0.25f+night[i]*0.75f);
    /* The recorded free-roam frame: camera position, f = 1. */
    assert(screen_tint_load(&t,data,(size_t)n)); assert(screen_tint_sample(&t,1722.3f,-802.7f,1,a));
    float tint[4], gain; screen_tint_constants(a,tint,&gain);
    const float recorded[]={0.16751f,0.05495f,0.10015f,0.091f};
    for(int i=0;i<4;i++) assert(fabsf(tint[i]-recorded[i])<0.0001f);
    assert(fabsf(gain-0.2288f)<0.0001f);
    /* ForwardStartingPosition slot 0 from TrackPosMarkersFreeRoam: retail
     * and world coordinates share X/Y. The mirrored Y is a different cell. */
    assert(screen_tint_load(&t,data,(size_t)n)); assert(screen_tint_sample(&t,1695.2f,-883.6f,0,a));
    const float airport[]={189.65f,112.76f,103.78f,0.41f,0.3f,0.48f,0.266f};
    for(int i=0;i<7;i++) near(a[i],airport[i]);
    assert(screen_tint_load(&t,data,(size_t)n)); assert(screen_tint_sample(&t,1695.2f,883.6f,0,a));
    near(a[0],21); near(a[1],111); near(a[2],109);
    assert(screen_tint_load(&t,data,(size_t)n)); assert(screen_tint_sample(&t,2400,0,0,a));
    for(int i=0;i<7;i++) near(a[i],i<3?128:0);
    assert(screen_tint_load(&t,data,(size_t)n)); assert(screen_tint_sample(&t,-970,-2480,0,a));
    assert(screen_tint_load(&reference,data,(size_t)n)); assert(screen_tint_sample(&reference,-960,-2480,0,b));
    assert(b[0]>180);
    assert(screen_tint_sample(&t,-960,-2480,0,a));
    for(int i=0;i<7;i++) near(a[i],(i<3?128:0)*0.8f+b[i]*0.2f);
    ScreenTintCurve fog; float fog_values[8];
    assert(screen_curve_load(&fog,data,(size_t)n,0x1da6aca4,8));
    assert(screen_curve_sample(&fog,2400,0,50,fog_values));
    const float neutral[]={0.5f,200,128,128,128,0.75f,0.1f,1.0f};
    for(int i=0;i<8;i++) near(fog_values[i],neutral[i]);
    assert(!screen_curve_load(&fog,data,(size_t)n,0x1da6aca4,7));
    const float other[]={0.9f,100,200,40,80,0,0,0};
    float rgb[3], start, floor_visibility;
    screen_fog_blend(neutral,other,0.5f,rgb,&start,&floor_visibility);
    near(start,150); near(floor_visibility,0.3f);
    near(rgb[0],78.0f/255.0f); near(rgb[1],63.0f/255.0f); near(rgb[2],123.0f/255.0f);
    screen_fog_blend(neutral,other,1.0f,rgb,&start,&floor_visibility);
    near(start,200); near(floor_visibility,0.5f);
    screen_fog_blend(neutral,other,0.0f,rgb,&start,&floor_visibility);
    near(start,100); near(floor_visibility,0.1f);
    assert(screen_curve_load(&fog,data,(size_t)n,0x1da6aca4,8));
    assert(screen_curve_sample(&fog,1695.2f,-883.6f,50,fog_values));
    screen_fog_blend(fog_values,fog_values,1.0f,rgb,&start,&floor_visibility);
    near(rgb[0],74.0f/255.0f); near(rgb[1],55.0f/255.0f); near(rgb[2],99.0f/255.0f);
    near(start,200); near(floor_visibility,0.6f);
    assert(!screen_tint_load(&t,data,7)); free(data); puts("screen tint: ok"); return 0;
}

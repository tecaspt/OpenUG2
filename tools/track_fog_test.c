#include "screen_tint.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
static void near(float a,float b){assert(fabsf(a-b)<1e-5f);}
int main(void){
    /* channels: [0]=floor term, [1]=start, [2]=B, [3]=G, [4]=R */
    const float n[8]={0.25f,120,30,60,90,0,0,0};
    const float k[8]={0.25f,120,30,60,90,0,0,0};
    float rgb[3],start,fl;
    screen_fog_blend(n,k,1.0f,rgb,&start,&fl);
    near(rgb[0],floorf(90*.75f)/255.f);   /* R from channel 4 */
    near(rgb[1],floorf(60*.75f)/255.f);   /* G from channel 3 */
    near(rgb[2],floorf(30*.75f)/255.f);   /* B from channel 2 */
    near(start,120); near(fl,0.6f);          /* 1-.25=.75 capped to .6 */
    /* factor mixes normal (1) and night (0) linearly */
    const float a[8]={0,100,10,20,40,0,0,0}, b[8]={1,200,50,60,80,0,0,0};
    screen_fog_blend(a,b,0.25f,rgb,&start,&fl);
    near(start,100*.25f+200*.75f);
    near(fl,0.25f);                        /* 1-(0*.25+1*.75) */
    screen_fog_blend(a,b,1.0f,rgb,&start,&fl);
    near(start,100); near(fl,0.6f);
    screen_fog_blend(a,b,0.0f,rgb,&start,&fl);
    near(start,200); near(fl,0.0f);             /* 1-1 */
    /* clamp channels to 0..255 */
    const float hi[8]={0,0,-5,300,255,0,0,0};
    screen_fog_blend(hi,hi,0.5f,rgb,&start,&fl);
    near(rgb[0],floorf(255*.75f)/255.f); near(rgb[1],floorf(255*.75f)/255.f); near(rgb[2],0);
    puts("track_fog_test: ok");
    return 0;
}

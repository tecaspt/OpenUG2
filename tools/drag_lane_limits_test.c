#include "drag_lane_limits.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void u32(unsigned char *p,uint32_t v) {
    for(int i=0;i<4;i++)p[i]=(unsigned char)(v>>(i*8));
}
static void f32(unsigned char *p,float value) {
    uint32_t bits;memcpy(&bits,&value,4);u32(p,bits);
}
static void image(unsigned char *p,size_t n) {
    memset(p,0,n);p[0]='M';p[1]='Z';u32(p+60,0x80);
    memcpy(p+0x80,"PE\0\0",4);p[0x86]=1;p[0x94]=0xe0;
    u32(p+0x80+24+28,0x400000);
    unsigned char *section=p+0x80+24+0xe0;
    u32(section+12,0x3e9700);u32(section+16,0x800);u32(section+20,0x200);
}
static void row(unsigned char *p,int index) {
    u32(p,(uint32_t)(2+index%3));u32(p+4,(uint32_t)(3+index%3));
    f32(p+8,10.f+index*3);f32(p+12,11.f+index*3);
    p[16]=(unsigned char)(index%2);u32(p+20,(uint32_t)(index%2));
}
static void aim_curve(void) {
    unsigned char exe[0xa00];DragAimCurve curve;
    image(exe,sizeof exe);
    unsigned char *h=exe+0x894,*p=exe+0x860;
    u32(h,10);f32(h+4,0);f32(h+8,160);f32(h+12,9.f/160.f);u32(h+16,0x7e9d60);
    for(int k=0;k<10;k++)f32(p+4*k,24+2.f*k);
    assert(drag_aim_curve_read(&curve,exe,sizeof exe));
    assert(fabsf(drag_aim_distance(&curve,3,80,10)-33*1.1f)<.001f);
    assert(fabsf(drag_aim_distance(&curve,0,-1,10)-24*1.3f)<.001f);
    assert(fabsf(drag_aim_distance(&curve,1,160,10)-42*(1.3f-.2f/3))<.001f);
    assert(fabsf(drag_aim_distance(&curve,3,180,10)-42*1.1f)<.001f);
    f32(p+12,25);assert(!drag_aim_curve_read(&curve,exe,sizeof exe) && !curve.loaded);
    f32(p+12,NAN);assert(!drag_aim_curve_read(&curve,exe,sizeof exe));
    f32(p+12,30);assert(!drag_aim_curve_read(&curve,exe,0x8a7));
    u32(h+16,UINT32_MAX);assert(!drag_aim_curve_read(&curve,exe,sizeof exe));
    assert(!drag_aim_curve_read(&curve,NULL,0));
    assert(drag_aim_distance(&curve,3,20,45)==45);
    assert(drag_aim_distance(&curve,-1,20,10)>25);
}
int main(void) {
    aim_curve();
    unsigned char exe[0xa00];DragLaneLimits limits;
    const struct { int event,count,offset; } tables[]={
        {4211,16,0x228},{4212,18,0x3a8},{4213,12,0x558}
    };
    image(exe,sizeof exe);
    for(unsigned t=0;t<sizeof tables/sizeof tables[0];t++)
        for(int i=0;i<tables[t].count;i++)row(exe+tables[t].offset+24*i,i);
    for(unsigned t=0;t<sizeof tables/sizeof tables[0];t++) {
        assert(drag_lane_limits_read(&limits,exe,sizeof exe,tables[t].event));
        assert(limits.event==tables[t].event && limits.count==tables[t].count);
        for(int i=0;i<tables[t].count;i++) {
            int from=2+i%3,to=from+1,reverse=i%2;float low=10.f+i*3,high=low+1;
            assert(drag_lane_blocked(&limits,reverse,low,from,to));
            assert(drag_lane_blocked(&limits,reverse,high,from,to));
            assert(!drag_lane_blocked(&limits,reverse,nextafterf(low,-INFINITY),from,to));
            assert(!drag_lane_blocked(&limits,reverse,nextafterf(high,INFINITY),from,to));
            assert(!drag_lane_blocked(&limits,!reverse,low,from,to));
            assert(!drag_lane_blocked(&limits,reverse,low,to,from));
        }
        assert(!drag_lane_blocked(&limits,0,NAN,2,3));
    }
    assert(!drag_lane_limits_read(&limits,exe,sizeof exe,4200) && !limits.count && !limits.event);
    assert(!drag_lane_limits_read(&limits,NULL,sizeof exe,4211) && !limits.count);
    assert(!drag_lane_limits_read(&limits,exe,0x228+16*24-1,4211) && !limits.count);
    unsigned char *first=exe+0x228;
    u32(first,1);assert(!drag_lane_limits_read(&limits,exe,sizeof exe,4211) && !limits.count);row(first,0);
    u32(first+4,5);assert(!drag_lane_limits_read(&limits,exe,sizeof exe,4211) && !limits.count);row(first,0);
    f32(first+8,NAN);assert(!drag_lane_limits_read(&limits,exe,sizeof exe,4211) && !limits.count);row(first,0);
    f32(first+8,-1);assert(!drag_lane_limits_read(&limits,exe,sizeof exe,4211) && !limits.count);row(first,0);
    f32(first+12,9);assert(!drag_lane_limits_read(&limits,exe,sizeof exe,4211) && !limits.count);row(first,0);
    first[16]=2;assert(!drag_lane_limits_read(&limits,exe,sizeof exe,4211) && !limits.count);row(first,0);
    u32(first+20,2);assert(!drag_lane_limits_read(&limits,exe,sizeof exe,4211) && !limits.count);row(first,0);
    exe[0]=0;assert(!drag_lane_limits_read(&limits,exe,sizeof exe,4211) && !limits.count);
    assert(!drag_lane_limits_read(NULL,exe,sizeof exe,4211));
    puts("drag lane limits: PASS");return 0;
}

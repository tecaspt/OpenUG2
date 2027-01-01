#include "gps_retail.h"
#include <stdio.h>

static int road_slope_parse_test(void) {
    enum { HEADER=8, SECTOR=0x8c, STRIDE=0x38, SIZE=HEADER+2*SECTOR+3*STRIDE };
    unsigned char data[SIZE]={0};
    const unsigned char slopes[3][2]={{0x80,0x7f},{0x00,0xff},{0x01,0x00}};
    const int want[3][2]={{-128,127},{0,-1},{1,0}};
    const unsigned char lines[3][2]={{0x80,0x7f},{0xf9,0x2a},{0x7f,0x80}};
    const int want_lines[3][2]={{-128,127},{-7,42},{127,-128}};
    const unsigned char speeds[3][2]={{0,255},{127,128},{100,1}};
    const size_t second=HEADER+SECTOR+2*STRIDE;
    const size_t segment[3]={HEADER+SECTOR,HEADER+SECTOR+STRIDE,second+SECTOR};
    RoadSectors roads={0};
    unsigned payload=SIZE-HEADER;
    const uint32_t type[2]={0x12345678u,0x90abcdefu};
    const uint32_t flags[2]={0x0badc0deu,0xfedcba98u};
    data[0]=0x21; data[1]=0x41; data[2]=0x03;
    for (int i=0;i<4;i++) data[4+i]=(unsigned char)(payload>>(8*i));
    data[HEADER+0x34]=2;
    data[second+0x34]=1;
    for (int s=0;s<2;s++) {
        size_t base=s?second:HEADER;
        for (int i=0;i<4;i++) {
            data[base+0x0c+i]=(unsigned char)(type[s]>>(8*i));
            data[base+0x70+i]=(unsigned char)(flags[s]>>(8*i));
        }
    }
    data[HEADER+0x8b]=1; /* Last byte in the lane range. */
    data[second+0x83]=0x7f; /* The preceding byte must not count as a lane. */
    for (int i=0;i<3;i++) {
        data[segment[i]+0x20]=slopes[i][0];
        data[segment[i]+0x21]=slopes[i][1];
        data[segment[i]+0x22]=lines[i][0];
        data[segment[i]+0x23]=lines[i][1];
        data[segment[i]+0x2c]=speeds[i][0];
        data[segment[i]+0x2d]=speeds[i][1];
    }
    if (!road_sectors_parse(&roads,data,sizeof data)) {
        fprintf(stderr,"synthetic road record parse failed\n");
        return 0;
    }
    int ok=roads.sector_count==2 && roads.segment_count==3 &&
           roads.sectors[0].first_segment==0 && roads.sectors[0].segment_count==2 &&
           roads.sectors[1].first_segment==2 && roads.sectors[1].segment_count==1 &&
           roads.sectors[0].type==type[0] && roads.sectors[1].type==type[1] &&
           roads.sectors[0].flags==flags[0] && roads.sectors[1].flags==flags[1] &&
           roads.sectors[0].has_lanes && !roads.sectors[1].has_lanes;
    if (ok) {
        for (int i=0;i<3;i++)
            if (roads.segments[i].slope_lateral!=want[i][0] ||
                roads.segments[i].slope_longitudinal!=want[i][1] ||
                roads.segments[i].line[0]!=want_lines[i][0] ||
                roads.segments[i].line[1]!=want_lines[i][1] ||
                roads.segments[i].speed[0]!=speeds[i][0] ||
                roads.segments[i].speed[1]!=speeds[i][1]) ok=0;
    }
    road_sectors_free(&roads);
    if (roads.sectors || roads.segments || roads.sector_count || roads.segment_count) ok=0;
    if (!ok) fprintf(stderr,"synthetic road fields or ownership incorrect\n");
    return ok;
}

int main(void) {
    if (!road_slope_parse_test()) return 1;
    RoadSegment segments[2] = {
        {.x=0, .length=10, .left_width=2, .right_width=2, .dir_x=1,
         .flags=1u<<11, .connection={65535,65535}},
        {.x=10, .length=5, .left_width=3, .right_width=1, .dir_x=1,
         .flags=1u<<11, .connection={65535,65535}}
    };
    RoadSector sector={.id=1, .first_segment=0, .segment_count=2};
    GpsRetailNetwork n={.roads={.sectors=&sector, .segments=segments,
                               .sector_count=1, .segment_count=2}};
    GpsRetailPoint start={16,0,0};
    for (int branch=0; branch<2; ++branch) {
        GpsRetailRoute r={0};
        GpsRetailPoint goal={2,0,0};
        int ok=branch ? gps_retail_branch_search(&n,start,goal,0,&r,NULL)
                      : gps_retail_search(&n,start,goal,0,&r);
        if (!ok || r.count!=1 || r.steps[0].segment!=1) { fprintf(stderr,"goal behind segment was rejected\n"); return 1; }
        gps_retail_route_free(&r);
        goal.y=2;
        ok=branch ? gps_retail_branch_search(&n,start,goal,0,&r,NULL)
                  : gps_retail_search(&n,start,goal,0,&r);
        if (!ok || r.count!=1) { fprintf(stderr,"goal within left width was rejected\n"); return 1; }
        gps_retail_route_free(&r);
        goal.y=-2;
        ok=branch ? gps_retail_branch_search(&n,start,goal,0,&r,NULL)
                  : gps_retail_search(&n,start,goal,0,&r);
        if (!ok || r.count==1) { fprintf(stderr,"goal beyond right width was accepted early\n"); return 1; }
        gps_retail_route_free(&r);
        goal.y=0; goal.z=4.1f;
        ok=branch ? gps_retail_branch_search(&n,start,goal,0,&r,NULL)
                  : gps_retail_search(&n,start,goal,0,&r);
        if (ok) { fprintf(stderr,"goal above height limit was accepted\n"); return 1; }
    }
    /* Heading seed: from the middle of a straight sector, only the goal ahead of the heading is reachable. */
    {
        RoadSegment line[8];
        for (int i=0;i<8;i++) line[i]=(RoadSegment){.x=10.f*i,.length=10,.left_width=2,.right_width=2,.dir_x=1,.flags=1u<<11,.connection={65535,65535}};
        RoadSector ls={.id=2,.first_segment=0,.segment_count=8};
        GpsRetailNetwork m={.roads={.sectors=&ls,.segments=line,.sector_count=1,.segment_count=8}};
        GpsRetailPoint mid={45,0,0}, ahead={78,0,0}, behind={2,0,0};
        for (int branch=0; branch<2; ++branch) {
            const float hx[3]={1,-1,0};
            const int want_ahead[3]={1,0,1}, want_behind[3]={0,1,1};
            for (int k=0;k<3;k++) {
                gps_retail_set_heading(&m,hx[k],0);
                GpsRetailRoute r={0};
                int ok=branch ? gps_retail_branch_search(&m,mid,ahead,0,&r,NULL) : gps_retail_search(&m,mid,ahead,0,&r);
                gps_retail_route_free(&r);
                if (ok!=want_ahead[k]) { fprintf(stderr,"heading %g: goal ahead ok=%d\n",hx[k],ok); return 1; }
                ok=branch ? gps_retail_branch_search(&m,mid,behind,0,&r,NULL) : gps_retail_search(&m,mid,behind,0,&r);
                gps_retail_route_free(&r);
                if (ok!=want_behind[k]) { fprintf(stderr,"heading %g: goal behind ok=%d\n",hx[k],ok); return 1; }
            }
        }
    }
    puts("gps_retail_goal_test: PASS");
    return 0;
}

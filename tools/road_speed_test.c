/* Synthetic straight, corner and sloped profiles, then the optional route. */
#include "road_speed.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void corner_test(void) {
    RoadSegment r[3]={0};
    for (int i=0;i<3;i++) {
        r[i].x=30.f*i;
        r[i].dir_x=1;
        r[i].speed[0]=r[i].speed[1]=100;
    }
    RoadSector sector={.flags=1u<<6,.id=1,.segment_count=3};
    GpsRetailNetwork n={.roads={&sector,r,1,3}};
    RoadSpeedGraph g={0};
    CratRoadProfile profile={.cap_mps=80};
    for (int i=0;i<64;i++) profile.acceleration[i]=4;
    assert(road_speed_graph_build(&g,&n));
    assert(road_speed_compute(&g,&profile,8,1));
    for (size_t i=0;i<g.count;i++) assert(g.lines[i].speed==80);
    road_speed_graph_free(&g);

    r[2].x=r[2].y=30;
    r[1].dir_x=r[2].dir_x=0;
    r[1].dir_y=r[2].dir_y=1;
    assert(road_speed_graph_build(&g,&n));
    assert(road_speed_compute(&g,&profile,8,1));
    /* A right angle with 30 m legs has radius 30/sqrt(2). The incoming
     * bound uses 8 m/s², the outgoing bound uses the 4 m/s² profile. */
    for (unsigned d=0;d<2;d++) {
        assert(road_speed_line(&g,1,1,d)->speed==14);
        assert(road_speed_line(&g,1,d?2:0,d)->speed==26);
        assert(road_speed_line(&g,1,d?0:2,d)->speed==20);
    }
    assert(!road_speed_compute(&g,&profile,0,1));
    assert(!road_speed_compute(&g,&profile,8,NAN));
    assert(!road_speed_compute(&g,NULL,8,1));
    profile.acceleration[12]=-1;
    assert(!road_speed_compute(&g,&profile,8,1));
    profile.acceleration[12]=4;
    profile.cap_mps=256;
    assert(!road_speed_compute(&g,&profile,8,1));
    profile.cap_mps=80;
    road_speed_graph_free(&g);

    r[0].z=40;
    assert(road_speed_graph_build(&g,&n));
    assert(road_speed_compute(&g,&profile,8,1));
    /* Only the energy calculation sees the 50 m sloped chord. */
    assert(road_speed_line(&g,1,0,0)->speed==31);
    assert(road_speed_line(&g,1,0,1)->speed==24);
    assert(road_speed_line(&g,1,1,0)->speed==14);
    road_speed_graph_free(&g);
    for (int i=0;i<3;i++) for (int d=0;d<2;d++) assert(r[i].speed[d]==100);
}

static void installed(const char *root) {
    char path[2048];
    int bytes=snprintf(path,sizeof path,"%s/TRACKS/ROUTESL4RA/Routes4014F.bin",root);
    assert(bytes>0 && (size_t)bytes<sizeof path);
    GpsRetailNetwork n={0};
    RoadSpeedGraph g={0};
    CratData *data=NULL;
    assert(gps_retail_load(&n,path) && crat_load(&data,root));
    assert(road_speed_graph_build(&g,&n));
    assert(n.roads.segment_count==1641 && g.count==2*627);
    assert(g.join_count==88);
    for (int c=0;c<4;c++) {
        const CratRoadProfile *p=crat_road_profile(data,c);
        assert(p && road_speed_compute(&g,p,8,2.8f));
        for (size_t i=0;i<g.count;i++) {
            const RoadSpeedLine *l=&g.lines[i];
            assert(l->speed>0 && l->speed<=p->cap_mps);
            assert(l->road->speed[l->direction]==100 && l->count>=1 && l->count<=3);
        }
    }
    /* The Class 3 run was also compared with both directions on the
     * running game. Keep aggregate checks independent of point order. */
    const CratRoadProfile *profile=crat_road_profile(data,3);
    int variants=0, fastest=0, slowest=255, at_cap[2]={0}, skips=0;
    for (size_t i=0;i<g.count;i++) {
        const RoadSpeedLine *line=&g.lines[i];
        if (line->speed>fastest) fastest=line->speed;
        if (line->speed<slowest) slowest=line->speed;
        if (line->speed==(int)profile->cap_mps) at_cap[line->direction]++;
        skips+=line->edge[0].ahead!=line->edge[0].next;
        variants+=(int)line->count-1;
    }
    assert(variants==32 && skips==35 && slowest==31 && fastest==91);
    assert(at_cap[0]==138 && at_cap[1]==154);
    printf("Resort Loop: %zu lines, %zu joins, %d extra branches, %d..%d m/s, %d at cap\n",
           g.count,g.join_count,variants,slowest,fastest,at_cap[0]+at_cap[1]);
    road_speed_graph_free(&g);
    gps_retail_free(&n);
    crat_free(data);
}

int main(int argc,char **argv) {
    corner_test();
    if (argc>1) installed(argv[1]);
    puts("Road speed checks passed");
    return 0;
}

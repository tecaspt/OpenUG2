#include "road_junction.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define ACTIVE (1u << 6)
#define BOTH ((1u << 18) | (1u << 11))
typedef struct {
    RoadSegment p[6];
    RoadSector sector[2];
    GpsRetailConnection link;
    GpsRetailNetwork n;
    RoadSpeedGraph g;
} Fixture;
static void setup(Fixture *f) {
    memset(f,0,sizeof *f);
    for(int i=0;i<6;i++) {
        f->p[i].x=(float)(i%3)*11; f->p[i].y=(float)(i/3)*40;
        f->p[i].dir_x=1; f->p[i].left_width=f->p[i].right_width=4;
        f->p[i].flags=BOTH; f->p[i].speed[0]=f->p[i].speed[1]=1;
        f->p[i].connection[0]=f->p[i].connection[1]=UINT16_MAX;
    }
    f->sector[0]=(RoadSector){.id=1,.flags=ACTIVE,.first_segment=0,.segment_count=3};
    f->sector[1]=(RoadSector){.id=2,.flags=ACTIVE,.first_segment=3,.segment_count=3};
    f->link.sector[0]=1;f->link.sector[1]=2;
    f->link.flags=0x1234;
    f->n.roads=(RoadSectors){f->sector,f->p,2,6};
    f->n.connections=&f->link;f->n.connection_count=1;
}
static void build(Fixture *f) {
    assert(road_speed_graph_build(&f->g,&f->n));
    road_speed_stencil(&f->g,1);
}
static unsigned classify(float a,float b,float loop,unsigned initial) {
    Fixture f;setup(&f);
    f.p[2].race_distance=a;f.p[5].race_distance=b;
    f.link.raw_flags=initial;build(&f);
    assert(road_junction_prepare(&f.n,&f.g,loop,0));
    unsigned result=f.link.raw_flags&15;
    assert(f.link.flags==0x1234 && f.p[0].speed[0]==1 && f.p[5].speed[1]==1);
    road_speed_graph_free(&f.g);return result;
}
static void thresholds(void) {
    assert(classify(60,100,0,0)==1);
    assert(classify(140,100,0,1)==0);
    assert(classify(80,100,0,4)==4);
    assert(classify(120,100,0,4)==4);
    assert(classify(79,100,0,4)==1);
    assert(classify(121,100,0,4)==0);
    assert(classify(5,95,100,4)==4);
    assert(classify(95,5,100,4)==4);
}
static void budget_and_dead_end(void) {
    Fixture f;setup(&f);
    f.p[0].race_distance=50;f.p[3].race_distance=50;
    f.p[1].race_distance=50;f.p[4].race_distance=50;
    f.p[2].race_distance=10;f.p[5].race_distance=90;
    build(&f);
    /* Both walks charge the first 11 m, then compare the uncharged point. */
    assert(road_junction_prepare(&f.n,&f.g,0,0) && (f.link.raw_flags&15)==1);
    road_speed_graph_free(&f.g);
    setup(&f);
    for(int i=0;i<6;i++)f.p[i].speed[0]=2;
    f.p[0].race_distance=10;f.p[3].race_distance=90;
    f.p[2].race_distance=90;f.p[5].race_distance=10;
    build(&f);
    /* The walk exhausts both paths, so the endpoints determine the result. */
    assert(road_junction_prepare(&f.n,&f.g,0,0) && (f.link.raw_flags&15)==1);
    road_speed_graph_free(&f.g);
    setup(&f);
    f.p[1].x=10;f.p[4].x=10;
    f.p[2].race_distance=10;f.p[5].race_distance=90;
    build(&f);
    assert(road_junction_prepare(&f.n,&f.g,0,0) && (f.link.raw_flags&15)==1);
    road_speed_graph_free(&f.g);
}
static void disabled(void) {
    for(int k=0;k<8;k++) {
        Fixture f;setup(&f);
        f.p[2].race_distance=10;f.p[5].race_distance=90;
        f.link.raw_flags=4;
        if(k==0)f.sector[0].flags=0;
        if(k==1)f.sector[0].flags|=1u<<9;
        if(k==2)f.sector[1].flags|=1u<<10;
        if(k==3)f.p[0].flags=0;
        if(k==4)f.p[3].flags=0;
        if(k==5)f.link.sector[0]=f.link.sector[1];
        if(k==6)f.link.raw_flags=2;
        build(&f);
        uint32_t before=f.link.raw_flags;
        assert(road_junction_prepare(&f.n,&f.g,0,k==7 ? 2 : 0));
        assert(f.link.raw_flags==before && f.link.flags==0x1234);
        road_speed_graph_free(&f.g);
    }
}
static void marked_turn(void) {
    for (unsigned d=0;d<2;d++) {
        Fixture f;setup(&f);
        GpsRetailConnection links[2]={f.link,{.sector={2,1},.index={1,1},
            .raw_flags=2u|(1u<<26)|(1u<<23)|(d<<18)}};
        links[0].raw_flags=4;
        f.n.connections=links;f.n.connection_count=2;
        f.p[1].connection[0]=1;
        f.p[1].x=7;
        f.p[0].race_distance=f.p[5].race_distance=90;
        f.p[4].race_distance=38;
        build(&f);
        /* Seven seconds to the turn and three to cross it. In the
         * opposite direction the turn is ignored and the road ends. */
        assert(road_junction_prepare(&f.n,&f.g,0,0));
        assert((links[0].raw_flags&15)==(d?4:1));
        road_speed_graph_free(&f.g);
    }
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
    assert(road_speed_compute(&g,crat_road_profile(data,3),8,2.8f));
    assert(!road_junction_prepare(&n,&g,-1,0));
    assert(road_junction_prepare(&n,&g,3001.135f,0x71));
    size_t count[16]={0};
    for (size_t i=0;i<n.connection_count;i++) ++count[n.connections[i].raw_flags&15];
    printf("Resort Loop: %zu links, %zu ahead, %zu behind, %zu undecided\n",
           n.connection_count,count[0],count[1],count[4]);
    assert(n.connection_count==444 && count[0]==7 && count[1]==7 && count[4]==2);
    road_speed_graph_free(&g);
    gps_retail_free(&n);
    crat_free(data);
}
int main(int argc,char **argv) {
    thresholds();budget_and_dead_end();disabled();marked_turn();
    if (argc>1) installed(argv[1]);
    puts("road-junction-test: ok");
    return 0;
}

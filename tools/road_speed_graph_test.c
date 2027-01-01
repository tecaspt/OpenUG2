#include "road_speed_graph.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define ACTIVE (1u<<6)
#define BOTH ((1u<<18)|(1u<<11))
static RoadSegment point(float x,float y) {
    RoadSegment r={0};
    r.x=x;r.y=y;r.dir_x=1;r.left_width=4;r.right_width=8;r.flags=BOTH;
    r.connection[0]=r.connection[1]=UINT16_MAX;
    return r;
}
static GpsRetailConnection join(int from,int fi,int to,int ti,unsigned type,unsigned direction,unsigned flip) {
    GpsRetailConnection c={0};
    c.sector[1]=from;c.index[1]=fi;c.sector[0]=to;c.index[0]=ti;
    c.raw_flags=type|(direction<<18)|(flip<<23);
    return c;
}
static void geometry(void) {
    RoadSegment p[3]={point(0,0),point(10,0),point(20,0)};
    p[0].dir_x=0;p[0].dir_y=1;
    p[1].line[0]=32;p[1].line[1]=-16;p[1].slope_lateral=64;
    RoadSector sector={.id=2,.flags=ACTIVE,.segment_count=3};
    GpsRetailNetwork n={.roads={&sector,p,1,3}};
    RoadSpeedGraph g={0};assert(road_speed_graph_build(&g,&n));
    assert(g.count==6 && !g.join_count);
    RoadSpeedLine *a=road_speed_line(&g,2,1,0),*b=road_speed_line(&g,2,1,1);
    assert(a && b && a->tx==1 && a->ty==0 && b->tx==0 && b->ty==-1);
    assert(fabsf(a->x-10)<1e-5f && fabsf(a->y+2)<1e-5f && fabsf(a->z-1)<1e-5f);
    assert(fabsf(b->x-11)<1e-5f && fabsf(b->y)<1e-5f && fabsf(b->z-.5f)<1e-5f);
    assert(a->edge[0].next->line==road_speed_line(&g,2,2,0));
    assert(a->edge[0].previous->line==road_speed_line(&g,2,0,0));
    assert(b->edge[0].next->line==road_speed_line(&g,2,0,1));
    assert(b->edge[0].previous->line==road_speed_line(&g,2,2,1));
    assert(!road_speed_line(&g,2,3,0) && !road_speed_line(&g,2,1,2));
    road_speed_graph_free(&g);road_speed_graph_free(&g);
}
static void stencil(void) {
    RoadSegment p[15];for(int i=0;i<15;i++)p[i]=point((float)i,0);
    RoadSector sector={.id=1,.flags=ACTIVE,.segment_count=15};
    GpsRetailNetwork n={.roads={&sector,p,1,15}};RoadSpeedGraph g={0};
    assert(road_speed_graph_build(&g,&n));
    RoadSpeedEdge *e=&road_speed_line(&g,1,0,0)->edge[0];
    road_speed_stencil(&g,1);
    assert(e->ahead->line==road_speed_line(&g,1,1,0) && !e->behind);
    road_speed_stencil(&g,30);
    assert(e->ahead->line==road_speed_line(&g,1,11,0));
    e=&road_speed_line(&g,1,14,0)->edge[0];
    assert(!e->ahead && e->behind->line==road_speed_line(&g,1,3,0));
    e=&road_speed_line(&g,1,12,0)->edge[0];
    assert(e->ahead->line==road_speed_line(&g,1,14,0));
    road_speed_graph_free(&g);
}
static void links(void) {
    RoadSegment p[6];for(int i=0;i<6;i++)p[i]=point((float)(i*10),0);
    RoadSector s[3]={{.id=1,.flags=ACTIVE,.first_segment=0,.segment_count=2},
                     {.id=2,.flags=ACTIVE,.first_segment=2,.segment_count=2},
                     {.id=3,.flags=ACTIVE,.first_segment=4,.segment_count=2}};
    GpsRetailConnection c[2]={join(1,1,2,0,2,0,0),join(1,1,3,0,1,0,0)};
    GpsRetailNetwork n={.roads={s,p,3,6},.connections=c,.connection_count=2};RoadSpeedGraph g={0};
    assert(road_speed_graph_build(&g,&n) && g.join_count==2);
    RoadSpeedLine *b=road_speed_line(&g,1,1,0),*a=road_speed_line(&g,2,0,0),*alt=road_speed_line(&g,3,0,0);
    assert(b->count==2 && b->edge[0].next==&a->edge[0] && a->edge[0].previous==&b->edge[0]);
    assert(b->edge[1].next==&alt->edge[0] && alt->edge[0].previous==&b->edge[1]);
    assert(b->edge[1].previous==b->edge[0].previous);
    road_speed_graph_free(&g);
    c[0].raw_flags|=1u<<26;c[1].raw_flags=7;
    assert(road_speed_graph_build(&g,&n) && !g.join_count);
    road_speed_graph_free(&g);
    c[0]=join(1,1,2,0,2,0,1);c[1].raw_flags=3;
    assert(road_speed_graph_build(&g,&n));
    b=road_speed_line(&g,1,1,0);a=road_speed_line(&g,2,0,1);
    /* Entering segment zero in reverse leaves the approach from segment
     * one intact. The new connection gets its own incoming branch. */
    assert(a->count==2 && a->edge[0].previous==&road_speed_line(&g,2,1,1)->edge[0]);
    assert(b->edge[0].next==&a->edge[1] && a->edge[1].previous==&b->edge[0]);
    road_speed_graph_free(&g);
    p[2].flags=0;c[0]=join(1,1,2,0,2,0,0);
    assert(road_speed_graph_build(&g,&n) && g.join_count==1);
    assert(!road_speed_line(&g,1,1,0)->edge[0].next);
    road_speed_graph_free(&g);
}
static void reciprocal_cleanup(void) {
    RoadSegment p[6]; for(int i=0;i<6;i++)p[i]=point((float)(i*10),0);
    RoadSector s[2]={{.id=1,.flags=ACTIVE,.first_segment=0,.segment_count=3},
                     {.id=2,.flags=ACTIVE,.first_segment=3,.segment_count=3}};
    GpsRetailConnection c[2]={join(1,1,2,1,2,0,0),join(2,1,1,1,2,1,0)};
    c[1].raw_flags|=1u<<26;p[4].connection[0]=1;
    GpsRetailNetwork n={.roads={s,p,2,6},.connections=c,.connection_count=2};RoadSpeedGraph g={0};
    assert(road_speed_graph_build(&g,&n) && g.join_count==1);
    RoadSpeedLine *b=road_speed_line(&g,1,1,0),*a=road_speed_line(&g,2,1,0);
    assert(b->edge[0].next==&a->edge[0] && a->edge[0].previous==&b->edge[0]);
    assert(!road_speed_line(&g,1,2,0)->edge[0].previous);
    assert(!road_speed_line(&g,2,0,0)->edge[0].next);
    road_speed_graph_free(&g);
}
static void link_filters(void) {
    RoadSegment p[4];for(int i=0;i<4;i++)p[i]=point((float)i,0);
    RoadSector s[2]={{.id=1,.flags=ACTIVE,.first_segment=0,.segment_count=2},
                     {.id=2,.flags=ACTIVE,.first_segment=2,.segment_count=2}};
    GpsRetailConnection c=join(1,1,2,0,2,0,0);
    GpsRetailNetwork n={.roads={s,p,2,4},.connections=&c,.connection_count=1};
    RoadSpeedGraph g={0};
    for(int k=0;k<4;k++) {
        s[1].flags=k==0 ? 0 : k==1 ? ACTIVE|(1u<<9) : k==2 ? ACTIVE|(1u<<10) : ACTIVE;
        assert(road_speed_graph_build(&g,&n));
        assert(g.join_count==(size_t)(k==3));
        if(k==2) assert(road_speed_line(&g,2,0,0));
        if(k==3) assert(road_speed_line(&g,1,1,0)->edge[0].next==&road_speed_line(&g,2,0,0)->edge[0]);
        road_speed_graph_free(&g);
    }
    for(int k=0;k<4;k++) {
        p[1].flags=k&1 ? BOTH : 0;p[2].flags=k&2 ? BOTH : 0;
        assert(road_speed_graph_build(&g,&n) && g.join_count==1);
        RoadSpeedEdge *b=&road_speed_line(&g,1,1,0)->edge[0];
        RoadSpeedEdge *a=&road_speed_line(&g,2,0,0)->edge[0];
        assert((b->next==a)==(k==3));assert((a->previous==b)==(k==3));
        road_speed_graph_free(&g);
    }
    p[1].flags=p[2].flags=BOTH;
    c=join(1,1,2,0,2,0,1);p[2].flags=1u<<18;
    assert(road_speed_graph_build(&g,&n) && g.join_count==1);
    assert(!road_speed_line(&g,1,1,0)->edge[0].next);
    road_speed_graph_free(&g);
    c=join(1,1,1,0,2,0,0);
    assert(road_speed_graph_build(&g,&n) && !g.join_count);road_speed_graph_free(&g);
    c=join(1,1,3,0,2,0,0);
    assert(road_speed_graph_build(&g,&n) && !g.join_count);road_speed_graph_free(&g);
    c=join(1,1,2,0,8,0,0);
    assert(road_speed_graph_build(&g,&n) && !g.join_count);road_speed_graph_free(&g);
}
static void displaced_variants(void) {
    RoadSegment p[6];for(int i=0;i<6;i++)p[i]=point((float)i,0);
    RoadSector s[2]={{.id=1,.flags=ACTIVE,.first_segment=0,.segment_count=3},
                     {.id=2,.flags=ACTIVE,.first_segment=3,.segment_count=3}};
    GpsRetailConnection c[2]={join(2,0,1,2,1,0,0),join(1,1,2,1,2,0,0)};
    GpsRetailNetwork n={.roads={s,p,2,6},.connections=c,.connection_count=2};RoadSpeedGraph g={0};
    assert(road_speed_graph_build(&g,&n));
    RoadSpeedLine *displaced=road_speed_line(&g,1,2,0);
    assert(displaced->count==2 && !displaced->edge[0].previous && !displaced->edge[1].previous);
    RoadSpeedLine *b=road_speed_line(&g,1,1,0),*a=road_speed_line(&g,2,1,0);
    assert(b->edge[0].next==&a->edge[1] && a->edge[1].previous==&b->edge[0]);
    road_speed_graph_free(&g);
}
static void invalid_and_capacity(void) {
    RoadSegment p[8];for(int i=0;i<8;i++)p[i]=point((float)i,0);
    RoadSector s[4]={{.id=1,.flags=ACTIVE,.first_segment=0,.segment_count=2},
                     {.id=2,.flags=ACTIVE,.first_segment=2,.segment_count=2},
                     {.id=3,.flags=ACTIVE,.first_segment=4,.segment_count=2},
                     {.id=4,.flags=ACTIVE,.first_segment=6,.segment_count=2}};
    GpsRetailConnection c[3]={join(1,1,2,0,1,0,0),join(1,1,3,0,1,0,0),join(1,1,4,0,1,0,0)};
    GpsRetailNetwork n={.roads={s,p,4,8},.connections=c,.connection_count=3};RoadSpeedGraph g={0};
    assert(!road_speed_graph_build(&g,&n));
    assert(!g.lines && !g.count);road_speed_graph_free(&g);
    n.connection_count=0;s[3].id=3;
    assert(!road_speed_graph_build(&g,&n));s[3].id=4;
    s[3].first_segment=5;assert(!road_speed_graph_build(&g,&n));
    s[3].first_segment=8;assert(!road_speed_graph_build(&g,&n));
    s[3].first_segment=6;p[0].x=NAN;assert(!road_speed_graph_build(&g,&n));p[0].x=0;
    n.roads.segments=NULL;assert(!road_speed_graph_build(&g,&n));
    road_speed_graph_free(&g);
}
int main(void) {
    geometry();stencil();links();reciprocal_cleanup();link_filters();displaced_variants();invalid_and_capacity();
    puts("road-speed-graph-test: ok");
    return 0;
}

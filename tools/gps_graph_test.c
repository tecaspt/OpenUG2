#include "gps_graph.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
int main(int argc,char **argv) {
    if(argc==2) {
        GpsGraph graph={0};if(!gps_graph_load(&graph,argv[1]))return 1;
        int bins[5]={0};
        for(int j=0;j<graph.roads.njoin;j++) {int a=graph.roads.join[j][0],b=graph.roads.join[j][1];
            float dx=graph.roads.xy[2*a]-graph.roads.xy[2*b],dy=graph.roads.xy[2*a+1]-graph.roads.xy[2*b+1],dz=graph.z[a]-graph.z[b];
            float gap=sqrtf(dx*dx+dy*dy+dz*dz);bins[gap<=3?0:gap<=5?1:gap<=10?2:gap<=50?3:4]++;}
        printf("join gaps <=3 %d <=5 %d <=10 %d <=50 %d >50 %d\n",bins[0],bins[1],bins[2],bins[3],bins[4]);
        float d=0,dist=0;int start=gps_graph_nearest(&graph,1695.2f,-883.6f,53.5f,1,&d);
        int goal=gps_graph_nearest(&graph,719,-505,0,0,NULL),path[8192];
        int n=gps_graph_route(&graph,start,goal,path,8192,&dist);
        printf("airport nearest %d distance %.2f z %.2f; route %d distance %.2f\n",start,d,graph.z[start],n,dist);
        for(int i=0;i<n && i<8;i++){int j=path[i];printf("%d %.2f %.2f %.2f\n",j,graph.roads.xy[2*j],graph.roads.xy[2*j+1],graph.z[j]);}
        gps_graph_free(&graph);return 0;
    }
    GpsGraph graph={0};AiRoadNet *r=&graph.roads;r->n=6;
    const float xy[]={0,0, 10,0, 11,0, 20,0, 11,0, 20,0};
    const float z[]={0,0,0,0,20,20};
    const int next[]={1,-1,3,-1,5,-1};
    r->xy=malloc(sizeof xy);memcpy(r->xy,xy,sizeof xy);
    r->next=malloc(sizeof next);memcpy(r->next,next,sizeof next);
    graph.z=malloc(sizeof z);memcpy(graph.z,z,sizeof z);
    r->join=malloc(sizeof *r->join);r->join[0][0]=1;r->join[0][1]=2;r->njoin=1;
    r->join_known=malloc(6);memset(r->join_known,1,6);
    assert(gps_graph_build(&graph));
    int path[16];float d;
    assert(gps_graph_route(&graph,0,3,path,16,&d)==4);
    assert(path[0]==0 && path[1]==1 && path[2]==2 && path[3]==3);
    assert(fabsf(d-20)<.01f);
    assert(!gps_graph_route(&graph,3,0,path,16,&d));
    assert(!gps_graph_route(&graph,0,4,path,16,&d));
    assert(gps_graph_nearest(&graph,11,0,19,1,&d)==4 && fabsf(d-1)<.01f);
    assert(gps_graph_nearest_layer(&graph,11,0,10,5,&d)==-1);
    assert(gps_graph_nearest_layer(&graph,11,0,19,5,&d)==4);
    assert(!gps_graph_route(&graph,0,3,path,2,&d));
    gps_graph_free(&graph);
    /* Exercise geometric seams without authored joins, including a stacked road. */
    for(int stacked=0;stacked<2;stacked++) {
        GpsGraph seam={0};seam.roads.n=4;
        const float points[]={0,0,10,0,10,0,20,0};
        const int links[]={1,-1,3,-1};
        seam.roads.xy=malloc(sizeof points);memcpy(seam.roads.xy,points,sizeof points);
        seam.roads.next=malloc(sizeof links);memcpy(seam.roads.next,links,sizeof links);
        seam.z=calloc(4,sizeof *seam.z);seam.z[2]=seam.z[3]=stacked?20:0;
        assert(gps_graph_build(&seam));
        assert((gps_graph_route(&seam,0,3,path,16,&d)>0)==!stacked);
        gps_graph_free(&seam);
    }
    puts("gps_graph_test: PASS");return 0;
}

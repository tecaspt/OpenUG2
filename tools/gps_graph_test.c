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
        /* SPEED2.trace drive (docs/parity/GPS-ROUTING.md): start (1695.1,-883.6) to the car lot
         * (-725,-887.7). The driven retail route is about 3,300 m; before lane-end joins the port's
         * shortest route was 3,984 m because two lane ends (start node, frame 2460 ramp) dead-ended. */
        int ls=gps_graph_nearest(&graph,1695.1f,-883.6f,23.9f,1,NULL),lg=gps_graph_nearest(&graph,-725,-887.7f,18,1,NULL);
        float ld=0;int ln=gps_graph_route(&graph,ls,lg,path,8192,&ld);
        printf("capture drive route %d nodes %.0f m\n",ln,ld);
        int fail=!(ln>1 && ld<3600);
        /* Frame 2460 ramp: lane end 6403 region (1469,-297) to the through road ahead (1408,-276). */
        int ra=gps_graph_nearest(&graph,1477.5f,-309.8f,26.7f,1,NULL),rb=gps_graph_nearest(&graph,1396.6f,-270.5f,18.5f,1,NULL);
        float rd=0;int rn=gps_graph_route(&graph,ra,rb,path,8192,&rd);
        printf("frame 2460 ramp route %d nodes %.0f m\n",rn,rd);
        fail|=!(rn>1 && rd<200);
        if(fail)puts("gps_graph_test: FAIL (capture drive)");
        gps_graph_free(&graph);return fail;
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
    /* 735236cf joins lane ends within 10 m, including 1 to 3. */
    assert(gps_graph_route(&graph,0,3,path,16,&d)==3);
    assert(path[0]==0 && path[1]==1 && path[2]==3);
    assert(fabsf(d-20)<.01f);
    assert(gps_graph_route(&graph,3,0,path,16,&d)==3);
    assert(path[0]==3 && path[1]==1 && path[2]==0 && fabsf(d-20)<.01f);
    assert(!gps_graph_route(&graph,0,4,path,16,&d));
    assert(gps_graph_nearest(&graph,11,0,19,1,&d)==4 && fabsf(d-1)<.01f);
    assert(gps_graph_nearest_layer(&graph,11,0,10,5,&d)==-1);
    assert(gps_graph_nearest_layer(&graph,11,0,19,5,&d)==4);
    assert(!gps_graph_route(&graph,0,3,path,2,&d));
    gps_graph_free(&graph);
    /* Two alternatives: the search must choose the shorter total
       distance, not simply the first edge encountered. */
    {
        GpsGraph branch={0};branch.roads.n=4;
        const float points[]={0,0, 10,0, 20,0, 10,10};
        const int links[]={3,2,-1,2};
        branch.roads.xy=malloc(sizeof points);memcpy(branch.roads.xy,points,sizeof points);
        branch.roads.next=malloc(sizeof links);memcpy(branch.roads.next,links,sizeof links);
        branch.roads.join=malloc(sizeof *branch.roads.join);
        branch.roads.join[0][0]=0;branch.roads.join[0][1]=1;branch.roads.njoin=1;
        branch.roads.join_known=malloc(4);memset(branch.roads.join_known,1,4);
        branch.z=calloc(4,sizeof *branch.z);
        /* Authored joins farther than the builder's limit are discarded. */
        branch.roads.xy[2]=4;
        assert(gps_graph_build(&branch));
        assert(gps_graph_route(&branch,0,2,path,16,&d)==3);
        assert(path[0]==0 && path[1]==1 && path[2]==2 && fabsf(d-20)<.01f);
        gps_graph_free(&branch);
    }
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
    /* Closure-aware routes prefer the unblocked fork, then retry when every
       approach is blocked. The unrestricted entry remains unchanged. */
    {
        float xy[]={0,0,20,0,0,20,20,20}; float heights[]={0,0,0,0};
        int heads[]={0,2,4,6}, to[]={1,2,0,3,0,3,2,1}, next[]={1,-1,3,-1,5,-1,7,-1};
        GpsGraph g={0};g.roads.n=4;g.roads.xy=xy;g.z=heights;g.head=heads;g.to=to;g.next=next;
        CareerRoads roads={.count=1,.selection=-2};
        roads.lines[0]=(CareerRoadLine){{10,-5,10,5},1};
        assert(gps_graph_route_closed(&g,&roads,0,1,path,16,&d)==4 && fabsf(d-60)<.01f);
        assert(path[0]==0 && path[1]==2 && path[2]==3 && path[3]==1);
        assert(gps_graph_route(&g,0,1,path,16,&d)==2 && d==20);
        roads.lines[0]=(CareerRoadLine){{-5,10,25,10},1};
        /* Also block the direct edge: only the unrestricted retry survives. */
        roads.count=2;roads.lines[1]=(CareerRoadLine){{10,-5,10,5},1};
        assert(gps_graph_route_closed(&g,&roads,0,1,path,16,&d)==2 && d==20);
        /* Legacy rows remain effective alongside an incomplete city table. */
        roads.count=1;roads.lines[0]=(CareerRoadLine){{100,-5,100,5},1};
        CareerRoadLine legacy={{10,-5,10,5},1};
        assert(career_roads_set_legacy(&roads,&legacy,1));
        assert(gps_graph_route_closed(&g,&roads,0,1,path,16,&d)==4 && fabsf(d-60)<.01f);
        assert(career_roads_set_legacy(&roads,NULL,0));
        roads.count=1;roads.lines[0]=(CareerRoadLine){{0,-5,0,5},1};
        assert(gps_graph_route_closed(&g,&roads,0,1,path,16,&d)==2 && d==20); /* start touches barrier */
        career_roads_select(&roads,-1);
        assert(gps_graph_route_closed(&g,&roads,0,1,path,16,&d)==2 && d==20);
    }
    puts("gps_graph_test: PASS");return 0;
}

/* Compare extracted capture poses with the current free-roam route policy.
 * Usage: gps_capture_compare TRACKS DEST_X DEST_Y FRAME_SECONDS < poses.csv
 * Input frames must be consecutive; missing rows reset the comparison state.
 * Blank arrow headings still advance the route state without emitting an error.
 * Output is provisional until the input world transforms and frame timing are
 * independently verified. gps_graph_load also writes a diagnostic to stdout. */
#define GPS_MARKER_NO_GPU
#include "gps_marker.h"
#include "gps_graph.h"
int main(int argc,char **argv) {
    if(argc!=5){fprintf(stderr,"usage: %s TRACKS DEST_X DEST_Y FRAME_SECONDS\n",argv[0]);return 2;}
    GpsGraph g={0}; if(!gps_graph_load(&g,argv[1]))return 1;
    int goal=gps_graph_nearest(&g,strtof(argv[2],0),strtof(argv[3],0),0,0,0),path[8192],n=0,prev=-1;
    float dt=strtof(argv[4],0); GpsRouteState s={0}; char line[1024];fgets(line,sizeof line,stdin);
    puts("frame,car_x,car_y,car_z,retail_deg,port_deg,error_deg,segment,offroad,route_nodes");
    while(fgets(line,sizeof line,stdin)) {
        int frame;float x,y,z,retail=0;
        if(sscanf(line,"%d,%f,%f,%f",&frame,&x,&y,&z)!=4)continue;
        char *heading=line; for(int i=0;i<4 && heading;i++) { heading=strchr(heading,','); if(heading)heading++; }
        int has_heading=heading && *heading!=',' && sscanf(heading,"%f",&retail)==1;
        if(frame!=prev+1){n=0;memset(&s,0,sizeof s);} prev=frame;
        if(!n){float nearest=0,layer=0,dist=0;int closest=gps_graph_nearest(&g,x,y,z,1,&nearest);
            int start=gps_graph_nearest_layer(&g,x,y,z,5,&layer);
            if((start<0||layer>50)&&closest>=0&&nearest<=100){start=closest;layer=0;}
            if(start>=0&&layer<=50)n=gps_graph_route(&g,start,goal,path,8192,&dist);
            s.segment=0;s.fraction=0;s.off_seconds=0;s.solve_x=x;s.solve_y=y;
        }
        GpsRouteSample sample;
        if(n<2||!gps_route_sample(&s,g.roads.xy,g.roads.n,path,n,x,y,&sample))continue;
        float bearing=gps_route_bearing(&s,atan2f(sample.y-y,sample.x-x),dt)*180.0f/(float)M_PI;
        float err=atan2f(sinf((bearing-retail)*(float)M_PI/180),cosf((bearing-retail)*(float)M_PI/180))*180/(float)M_PI;
        if(has_heading) printf("%d,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%d,%.3f,%d\n",frame,x,y,z,retail,bearing,err,sample.segment,sample.distance,n);
        if(sample.distance>GPS_OFF_ROUTE_M)s.off_seconds+=dt;else s.off_seconds=0;
        float dx=x-s.solve_x,dy=y-s.solve_y;
        if(s.off_seconds>GPS_OFF_ROUTE_SECONDS && dx*dx+dy*dy>GPS_RETRY_MOVE_M*GPS_RETRY_MOVE_M)n=0;
    }
    gps_graph_free(&g);return 0;
}

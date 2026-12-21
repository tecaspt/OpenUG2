#define GPS_MARKER_NO_GPU
#include "gps_marker.h"
#include "gps_retail.h"
int main(int argc,char **argv){
 if(argc!=5)return 2; GpsRetailNetwork g={0}; if(!gps_retail_load(&g,argv[1]))return 1;
 GpsRetailPoint goal={strtof(argv[2],0),strtof(argv[3],0),strtof(argv[4],0)}; GpsRetailRoute route={0}; GpsRouteState s={0};int prev=-1; char line[1024];fgets(line,sizeof line,stdin);
 puts("frame,car_x,car_y,car_z,retail_deg,port_deg,error_deg,segment,offroad,route_nodes");
 while(fgets(line,sizeof line,stdin)) {int frame;float x,y,z,retail; if(sscanf(line,"%d,%f,%f,%f",&frame,&x,&y,&z)!=4)continue;char *h=line;for(int i=0;i<4&&h;i++){h=strchr(h,',');if(h)h++;}int has=h&&sscanf(h,"%f",&retail)==1;
 if(frame!=prev+1){gps_retail_route_free(&route);memset(&s,0,sizeof s);}prev=frame;
 if(!route.count){GpsRetailPoint start={x,y,z}; if(!gps_retail_branch_search(&g,start,goal,0,&route,NULL))continue; s.segment=0;s.fraction=0;s.off_seconds=0;s.solve_x=x;s.solve_y=y;}
 if(route.count<2||route.count>8192)continue;float xy[16384];int path[8192];for(size_t i=0;i<route.count;i++){xy[2*i]=route.points[i].x;xy[2*i+1]=route.points[i].y;path[i]=(int)i;}
 GpsRouteSample q;if(!gps_route_sample(&s,xy,route.count,path,route.count,x,y,&q))continue;float bearing=gps_route_bearing(&s,atan2f(q.y-y,q.x-x),1.f/30)*180/M_PI;
 if(has){float e=atan2f(sinf((bearing-retail)*M_PI/180),cosf((bearing-retail)*M_PI/180))*180/M_PI;printf("%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%d,%.2f,%zu\n",frame,x,y,z,retail,bearing,e,q.segment,q.distance,route.count);}
 if(q.distance>GPS_OFF_ROUTE_M)s.off_seconds+=1.f/30;else s.off_seconds=0;float dx=x-s.solve_x,dy=y-s.solve_y;if(s.off_seconds>GPS_OFF_ROUTE_SECONDS && dx*dx+dy*dy>GPS_RETRY_MOVE_M*GPS_RETRY_MOVE_M)gps_retail_route_free(&route);
 }gps_retail_route_free(&route);gps_retail_free(&g);return 0;}

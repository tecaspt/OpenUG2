#ifndef OPENUG2_GPS_GRAPH_H
#define OPENUG2_GPS_GRAPH_H
#include "ai.h"

typedef struct {
    AiRoadNet roads;
    float *z;
    int *head, *to, *next, *region, edges, capacity;
} GpsGraph;

int gps_graph_build(GpsGraph *graph);
int gps_graph_load(GpsGraph *graph, const char *tracks_root);
void gps_graph_free(GpsGraph *graph);
int gps_graph_nearest(const GpsGraph *graph, float x, float y, float z, int use_z, float *distance);
int gps_graph_nearest_layer(const GpsGraph *graph, float x, float y, float z, float max_height, float *distance);
int gps_graph_route_closed(const GpsGraph *graph,const CareerRoads *roads,int start,int goal,int *path,int capacity,float *distance);
int gps_graph_route(const GpsGraph *graph, int start, int goal, int *path, int capacity, float *distance);
#endif

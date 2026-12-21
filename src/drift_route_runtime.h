#ifndef OPENUG2_DRIFT_ROUTE_RUNTIME_H
#define OPENUG2_DRIFT_ROUTE_RUNTIME_H

#include "drift_route.h"

/* The object owns its decoded data and spline buffers. Input chunks remain
 * caller-owned; points, segment records and group rows exclude chunk headers. */
typedef struct {
    int node_count,segment_count,order_count,path_count,loop,tracker_initialized;
    float length;
    float (*points)[2];
    int *owners;
    RrDriftRouteNode *nodes;
    RrDriftRouteBounds *bounds;
    RrDriftRouteSegment *graph;
    uint16_t (*ids)[7];
    RrDriftRouteControls *templates;
    RrDriftTrackerSegment *segments;
    RrDriftRouteBuffer *buffers;
    RrDriftRouteAttachment *attachments;
    unsigned char *regions;
    size_t region_bytes;
    RrDriftRouteLink order[RR_DRIFT_ROUTE_MAX_SELECTED];
    RrDriftAssembledPath paths[RR_DRIFT_ROUTE_MAX_PATHS];
    RrDriftTracker tracker;
} RrDriftRoute;
typedef struct { float percentage,position[3]; int found; } RrDriftRouteMarkerResult;
typedef struct { RrDriftRouteMarkerResult start,finish,split[2],extra_split; } RrDriftRouteMarkers;
typedef struct { float percentage[5];int count,start_index,finish_index; } RrDriftMarkerArray;

RrDriftRoute *rr_drift_route_create(const unsigned char *nodes,size_t nodes_size,
        const unsigned char *segments,size_t segments_size,
        const unsigned char *groups,size_t groups_size,
        const unsigned char *outline,size_t outline_size,uint16_t event_id,int reverse,
        const uint32_t *barrier_hashes,size_t barrier_count);
/* Decode the relevant chunks and matching outline from one supplied Paths file. */
RrDriftRoute *rr_drift_route_create_package(const unsigned char *data,size_t size,
        uint16_t event_id,int reverse,const uint32_t *barrier_hashes,size_t barrier_count);
void rr_drift_route_destroy(RrDriftRoute *route);
int rr_drift_route_update(RrDriftRoute *route,const float position[2],float threshold);
/* A found region points into the route and remains valid until destruction. */
int rr_drift_route_region(const RrDriftRoute *route,const unsigned char **region);
int rr_drift_route_marker(const RrDriftRoute *route,const unsigned char *rows,size_t bytes,
                          uint32_t hash,uint32_t track,uint32_t selector,float fallback,
                          RrDriftRouteMarkerResult *result);
uint32_t rr_drift_route_hash(const char *name);
int rr_drift_route_markers(const RrDriftRoute *route,const unsigned char *rows,size_t bytes,
                           uint32_t track,uint32_t selector,int reverse,int separate_finish,
                           RrDriftRouteMarkers *result);
int rr_drift_route_marker_array(const RrDriftRouteMarkers *markers,int reverse,int separate_finish,
                                RrDriftMarkerArray *result);

#endif

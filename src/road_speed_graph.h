#ifndef OPENUG2_ROAD_SPEED_GRAPH_H
#define OPENUG2_ROAD_SPEED_GRAPH_H
#include "gps_retail.h"

/* Directions here index the file's line and speed bytes. Direction 0 moves
 * towards higher segment indices. Each branch has immediate neighbours
 * and a second pair selected at the requested minimum spacing. */
typedef struct RoadSpeedLine RoadSpeedLine;
typedef struct RoadSpeedEdge RoadSpeedEdge;
struct RoadSpeedEdge { RoadSpeedLine *line; RoadSpeedEdge *next, *previous, *ahead, *behind; };
struct RoadSpeedLine {
    const RoadSegment *road;
    unsigned direction, count;
    int sector, index;
    float x,y,z,tx,ty;
    uint8_t speed;
    RoadSpeedEdge edge[3];
};
typedef struct { RoadSpeedLine *from,*to; size_t connection; } RoadSpeedJoin;
typedef struct {
    RoadSpeedLine *lines;
    size_t count;
    RoadSpeedJoin *joins;
    size_t join_count;
    size_t *sector_start, *sector_size;
} RoadSpeedGraph;
/* The output must be empty. The network owns the underlying road records
 * and must outlive the graph. The graph owns its arrays and internal links. */
int road_speed_graph_build(RoadSpeedGraph *empty,const GpsRetailNetwork *network);
void road_speed_graph_free(RoadSpeedGraph *g);
RoadSpeedLine *road_speed_line(const RoadSpeedGraph *g,int sector,int index,unsigned direction);
void road_speed_stencil(RoadSpeedGraph *g,float distance);
#endif

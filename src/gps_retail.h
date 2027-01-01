#ifndef GPS_RETAIL_H
#define GPS_RETAIL_H
#include "road_sectors.h"

typedef struct { float x, y, z; } GpsRetailPoint;
typedef struct {
    int16_t index[2], sector[2];
    uint32_t flags;      /* branch types used by the GPS search */
    uint32_t raw_flags;  /* event direction and original link type */
    float race_distance;
    /* Paired signpost endpoints, separate from the normal link endpoints. */
    int16_t choice_sector[2], choice_index[2];
} GpsRetailConnection;
typedef struct {
    RoadSectors roads;
    GpsRetailConnection *connections;
    size_t connection_count;
    unsigned char *seg_blocked;  /* step segment i -> i+1 crosses an active closure */
    unsigned char *conn_blocked; /* per connection, bit slot-independent */
    float heading[2]; /* car heading for the start seed; (0,0) = both directions */
} GpsRetailNetwork;
typedef struct { uint16_t sector, segment; unsigned char direction; } GpsRetailStep;
typedef struct {
    GpsRetailStep *steps;
    GpsRetailPoint *points;
    size_t count;
    float cost;
} GpsRetailRoute;
/* Load RoutesFreeRoam.bin (or RoutesAll.bin). Network and route outputs must be zero initialized. */
int gps_retail_load(GpsRetailNetwork *network, const char *path);
typedef struct { float x0,y0,x1,y1; } GpsRetailBarrier;
/* Active 0x3414d closures (0x5d5010). count 0 opens everything. */
int gps_retail_set_barriers(GpsRetailNetwork *network, const GpsRetailBarrier *b, size_t count);
/* 1 when p is inside some segment of the route, within margin (0x41af90; the previous segment's length
 * extends it backwards). Retail searches again when the car is in none (0x42a5ab). */
int gps_retail_on_route(const GpsRetailNetwork *network, const GpsRetailRoute *route,
                        GpsRetailPoint p, float margin);
/* Retail clears the arrow under 30 m from the goal with |dz| under 4 (0x42a3b2-0x42a3e2). */
static inline int gps_retail_arrived(GpsRetailPoint car, GpsRetailPoint goal) {
    float x=goal.x-car.x, y=goal.y-car.y, z=goal.z-car.z;
    return x*x+y*y<30.f*30.f && z<4.f && z>-4.f;
}
void gps_retail_free(GpsRetailNetwork *network);
/* Optionally seed only the start direction along a heading. The game leaves it at (0,0): retail seeds
 * both directions (0x422dad-0x422ec9). */
void gps_retail_set_heading(GpsRetailNetwork *network, float hx, float hy);
void gps_retail_route_free(GpsRetailRoute *route);
/* Returns 1 on success, 0 if no route or on error. mode is 0, 1 or 2. */
int gps_retail_search(const GpsRetailNetwork *network, GpsRetailPoint start,
                      GpsRetailPoint goal, int mode, GpsRetailRoute *out);
/* Branch search; closed_count receives the number of expanded branch endpoints. */
int gps_retail_branch_search(const GpsRetailNetwork *network, GpsRetailPoint start,
                             GpsRetailPoint goal, int mode, GpsRetailRoute *out,
                             size_t *closed_count);
#endif

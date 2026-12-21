#ifndef GPS_RETAIL_H
#define GPS_RETAIL_H
#include "road_sectors.h"

typedef struct { float x, y, z; } GpsRetailPoint;
typedef struct { int16_t index[2], sector[2]; uint32_t flags; } GpsRetailConnection;
typedef struct {
    RoadSectors roads;
    GpsRetailConnection *connections;
    size_t connection_count;
    float heading[2]; /* car heading for the start seed; (0,0) = both directions */
} GpsRetailNetwork;
typedef struct { uint16_t sector, segment; unsigned char direction; } GpsRetailStep;
typedef struct {
    GpsRetailStep *steps;
    GpsRetailPoint *points;
    size_t count;
    float cost;
} GpsRetailRoute;
/* Load RoutesAll.bin. Network and route outputs must be zero initialized. */
int gps_retail_load(GpsRetailNetwork *network, const char *path);
void gps_retail_free(GpsRetailNetwork *network);
/* Seed only the start direction along the car heading (both captures, docs/parity/GPS-CAPTURE-2.md).
 * Pass (0,0) to seed both directions. */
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

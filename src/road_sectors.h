#ifndef ROAD_SECTORS_H
#define ROAD_SECTORS_H
#include <stddef.h>
#include <stdint.h>

typedef struct {
    float x, y, z, length, left_width, right_width, dir_x, dir_y;
    uint32_t flags;
    uint16_t connection[2];
    int8_t slope_lateral, slope_longitudinal; /* in 1/128 units */
    int8_t line[2]; /* forward and reverse line 0 */
    float race_distance;
    uint8_t speed[2]; /* forward and reverse, unsigned m/s */
} RoadSegment;
typedef struct {
    uint16_t id;
    uint32_t type, flags;
    unsigned char has_lanes;
    float min_x, min_y, max_x, max_y;
    size_t first_segment, segment_count;
} RoadSector;
typedef struct {
    RoadSector *sectors;
    RoadSegment *segments;
    size_t sector_count, segment_count;
} RoadSectors;

/* Parse a complete 0x34121 chunk, including its eight-byte header.
 * On success the caller owns the returned arrays; free with road_sectors_free.
 * The output must be empty on entry. Returns zero on malformed data or OOM. */
int road_sectors_parse(RoadSectors *out, const void *chunk, size_t size);
void road_sectors_free(RoadSectors *roads);
#endif

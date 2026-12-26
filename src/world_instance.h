#ifndef WORLD_INSTANCE_H
#define WORLD_INSTANCE_H

#include <stdint.h>

#include "nfsu2.h"
#include "scenery_cull.h"

typedef struct {
    int id;
    float bb[4];
    float *xy;
    int nxy;
} WInstRegion;

typedef struct {
    uint16_t type_index;
    uint16_t flags;
    /* Populated by the section walker from 0x34102, not from 0x34103. */
    uint32_t model_keys[3];
    uint32_t placement_id; /* section/row, independent of the selected LOD */
    const unsigned char *hidden_cells; /* its row of 0x34106, NULL without one */
    unsigned char knockdown;
    unsigned char animated;  /* drawn by the world animations, not as scenery */
    float bounds_min[3], bounds_max[3];
    float matrix[16];
} WInstPlacement;

typedef struct {
    long instances_seen;
    long instances_in_range;
    long meshes_placed;
    long missing_models;
    long own_matrix_meshes;
    /* ROAD/TERRAIN meshes placed at a record's own transform instead of by the
     * ground pass: the instanced-ground repair's regression handle. */
    long instanced_ground_meshes;
    long rejected_meshes;
    long keyed_models;
    long lod_fallbacks;
    long unkeyed_models;
    long scenery_hidden; /* explicit event preview only; before scene emission */
    /* What the builder actually selected, which is not always what was asked:
     * a positive request the bundle authors no group for degrades to 0
     * (unfiltered). Diagnostics must report this, not the request. */
    int  scenery_effective;
    int regions_total;
    int regions_selected;
    int home_region;
    int union_limited;        /* detached union exceeded secondary geometry allowance */
    size_t primary_bytes, union_bytes;
    char bundle[64];
} WInstStats;

/* Split screen: most mesh payload of both players' areas together [our choice, docs/parity/SPLIT-SCREEN.md]. The installed courses need at
 * most 302 MiB for two players and 230 MiB for one, before identical meshes are shared. */
#ifndef WINST_UNION_BYTES   /* the test uses a small one */
#define WINST_UNION_BYTES (320u << 20)
#endif
int  winst_parse_regions(const unsigned char *data, long len,
                         WInstRegion **out, int *count);
void winst_free_regions(WInstRegion *regions, int count);
int  winst_select_regions(const WInstRegion *regions, int count,
                          float x, float y, float radius,
                          unsigned char *selected, int selected_cap,
                          int *home_index);
/* Choose a deterministic authored focus from a companion-region polygon whose
 * region id is actually present in the selected STREAM bundle. */
int  winst_default_focus(const unsigned char *companion, long companion_len,
                         const unsigned char *stream, long stream_len,
                         float out_xy[2]);
int  winst_decode_placement(const unsigned char *record, long len,
                            WInstPlacement *out);
int  winst_place_mesh(N2Scene *dst, const N2Mesh *src,
                      const float matrix[16], const char *asset_name,
                      WInstStats *stats);
int world_instance_build(N2Scene *scene, N2Scene *vista,
                         const char *track_root,
                         const char *const *bundles, int bundle_count,
                         float focus_x, float focus_y, float view_radius,
                         const unsigned char *shared, long shared_len,
                         WInstStats *stats);
/* Explicit load-time scenery preview: 0 = unchanged, -1 = free roam,
 * positive = authored event group id. scenery_markers = active shop marker group
 * (WG_MARKERS_*, world_scenery.h). Not a live race/career state machine. */
int world_instance_build_for_event(N2Scene *scene, N2Scene *vista,
                         const char *track_root,
                         const char *const *bundles, int bundle_count,
                         float focus_x, float focus_y, float view_radius,
                         const unsigned char *shared, long shared_len,
                         WInstStats *stats, int scenery_event, int scenery_markers);
/* The same, and fills records (zero-initialised, may be NULL) with the zone
 * lists and the per-placement visibility data the scene's meshes refer to. */
int world_instance_build_records(N2Scene *scene, N2Scene *vista,
                         const char *track_root,
                         const char *const *bundles, int bundle_count,
                         float focus_x, float focus_y, float view_radius,
                         const unsigned char *shared, long shared_len,
                         WInstStats *stats, int scenery_event, int scenery_markers,
                         SceneryRecords *records);
/* Two discs, primary pass first, shared placements emitted once. NULL secondary
 * calls the original path. Secondary geometry may use at most the primary's
 * geometry bytes; overflow fails the detached build, preserving the active world. */
int world_instance_build_union(N2Scene *scene, N2Scene *vista,
                         const char *track_root, const char *const *bundles, int bundle_count,
                         float focus_x, float focus_y, float view_radius,
                         const unsigned char *shared, long shared_len,
                         WInstStats *stats, int scenery_event, int scenery_markers,
                         SceneryRecords *records, const float secondary[2]);
/* Zones of a companion bundle: each 0x34152 polygon with its 0x34153 section list. */
int winst_parse_zones(const unsigned char *data, long len, SceneryRecords *records);

#ifdef WORLD_INSTANCE_TESTING
typedef int (*WInstVisitFn)(const WInstPlacement *placement,
                            const char *type_name, void *userdata);
int winst_test_collect_placements(const unsigned char *section_data,
                                  long section_len,
                                  float focus_x, float focus_y,
                                  float view_radius,
                                  WInstVisitFn visit, void *userdata,
                                  WInstStats *stats);
#endif

/* Highway crash-cushion barrels (XO_CrashBarrel*): breakable props with the light-debris response, never walls.
 * [data] name family in the STREAM bundles; [inferred] that retail lets them scatter (owner report: they must collide). */
static inline int n2_crash_barrel(const char *name) {
    return name && !strncmp(name, "XO_", 3) && n2_icontains((const unsigned char *)name + 3, (long)strlen(name + 3), "CRASHBARREL");
}

#endif

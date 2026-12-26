#ifndef OPENUG2_WORLD_RESIDENT_H
#define OPENUG2_WORLD_RESIDENT_H

#include "world.h"
#include "world_mesh.h"

typedef struct {
    float resident_radius;
    float draw_radius;
    float safety_margin;
    float cell_size;
} WResidentPolicy;

typedef struct WorldResident WorldResident;

/* Conservative coverage guard for split-screen ticks only. */
int world_resident_can_move(const WorldResident *active, const WResidentPolicy *policy,
                            const float pos[3], const float velocity[2]);
int world_resident_policy_valid(const WResidentPolicy *policy);
int world_resident_target(const WResidentPolicy *policy,
                          float player_x, float player_y,
                          float active_x, float active_y,
                          float out_center[2]);
int world_resident_route_point(const WResidentPolicy *policy,
                               const WorldResident *active,
                               const WorldCity *city,
                               float from_x, float from_y, float reference_z,
                               const float (*visited)[2], int visited_count,
                               float out_pos[3], float out_center[2]);

typedef struct {
    uint32_t *texture_keys;
    RhiTexture *textures;
    unsigned char *texture_modes;
    int texture_count;
    RhiTexture *mesh_textures;
    unsigned char *mesh_modes;
    int *mesh_batch;
    int mesh_count;
    RhiTexture terrain_texture;
    N2Batch *ordinary, *sky, *glow, *vista;
    int ordinary_count, sky_count, glow_count, vista_count;
    WorldMeshBatch *debug_batches;
    int *vista_mesh;
    float (*obstacles)[4];
    float (*obstacle_z)[2];
    int *obstacle_src;
    int obstacle_count;
    int collision_mesh;       /* next source mesh in the detached collision scan */
    uint64_t collision_ticks;
    WorldBatchUpload *upload;  /* owns partial ordinary batches until complete */
    WTextureBind texture_binding;
    WTextureStage *texture_stage; /* detached worker-owned decode results */
    uint64_t texture_ticks;
    uint64_t batch_ticks;      /* aggregate across sliced GL-thread work */
    int *glow_batch;           /* per mesh, -1 = not a glow */
    SceneryBatches scenery;    /* ordinary, glow, then vista batches */
    unsigned long scenery_updates;   /* recomputed cells since the build */
    float scenery_us;          /* cost of the last one */
    unsigned char scenery_allowed;   /* SCV_* views the batches may be hidden from */
} WorldResidentResources;

/* Optional build timing output (M151). Pass NULL to skip. */
typedef struct {
    uint32_t neighborhood_ms;  /* world_neighborhood_load */
    uint32_t validate_ms;      /* world_resident_validate_cpu */
    uint32_t textures_ms;      /* world_bind_textures + mesh tex lookup */
    uint32_t batches_ms;       /* upload_*_batches + debug_batches */
    uint32_t collision_ms;     /* phys_collect_walls */
    uint32_t total_ms;
} WResidentBuildTiming;

/* Brings the scenery visibility of one eye (SCE_*) up to date for a camera at
 * pos and copies it to the batches. Only the SCV_* views in `allowed` can hide
 * a batch, so 0 shows everything. Cheap while the camera stays in its cell.
 * Returns 1 when the batches changed. */
int world_resident_scenery(WorldResident *resident, int eye, const float pos[3], unsigned allowed);
/* 1 while the zone lists decide what the main view draws. The skyline pieces
 * (the vista batches) are then ordinary scenery, as they are in retail. */
int world_resident_main_rule(const WorldResident *resident);

int world_resident_resources_build(WorldResidentResources *resources,
                                   WorldNeighborhood *neighborhood,
                                   WResidentBuildTiming *timing);
void world_resident_resources_free(WorldResidentResources *resources);

struct WorldResident {
    WorldNeighborhood world;
    WorldResidentResources resources;
    float center[2];
    float radius;
    unsigned long generation;
    int second;
    float secondary[2];
};

typedef struct {
    const char *track_root;
    const char *trackname;
    int scenery_event;
    int sky_profile;
    WResidentPolicy policy;
    int scenery_markers; /* WG_MARKERS_* */
    int second;
    float secondary[2];
} WResidentBuildArgs;

int world_resident_validate_cpu(const WorldResident *resident,
                                float player_x, float player_y, float player_z);
int world_resident_build(WorldResident *candidate,
                         const WResidentBuildArgs *args,
                         float center_x, float center_y,
                         float player_x, float player_y, float player_z,
                         WResidentBuildTiming *timing);

/* Prepare owns CPU/file data only; candidate must be zero-initialized. Partial
 * failure is still owned by candidate. Finish runs on the GL thread and checks
 * the CURRENT player position, not a pose captured when preparation started. */
int world_resident_prepare(WorldResident *candidate, const WResidentBuildArgs *args,
                           float center_x, float center_y,
                           WResidentBuildTiming *timing);
int world_resident_finish(WorldResident *candidate, float x, float y, float z,
                          WResidentBuildTiming *timing);
/* Background finish: 0 pending, 1 complete, -1 failed. Retains partial resources
 * in candidate; free safely on cancellation. The quota also bounds collision
 * scanning to 16 source meshes per batch allowance. Check CURRENT support on the last
 * step as well as validating the detached scene before the first upload. */
int world_resident_finish_step(WorldResident *candidate, float x, float y, float z,
                          int max_batches, WResidentBuildTiming *timing);

/* Single-loader contract: while a job is outstanding, do not invoke another
 * neighborhood/instance load or activate/free the active ground grid. Rendering
 * and ground queries on the immutable active scene may continue. All job APIs
 * are called on the frame thread. Arguments are copied; no active-world pointers
 * are borrowed. Take joins only after completion, then transfers the CPU owner
 * (including partial failed output). Cancel joins and disposes on the caller. */
typedef struct WResidentJob WResidentJob;
/* A single shared CPU loader. Start/take/cancel run on the frame thread;
 * callbacks do CPU work only. The caller owns data and result cleanup, and
 * must serialize synchronous calls using the same parser translation unit
 * while a task is outstanding. The gate remains reserved until take/cancel
 * joins the worker. */
typedef struct WLoaderTask WLoaderTask;
int world_loader_task_start(WLoaderTask **task, int (*run)(void *), void *data, const char *name);
int world_loader_task_take(WLoaderTask **task, int *result);
void world_loader_task_cancel(WLoaderTask **task);
int world_resident_job_start(WResidentJob **job, const WResidentBuildArgs *args,
                             float center_x, float center_y);
/* 0 = not ready/no job (outputs untouched), 1 = prepared, -1 = load failed. */
int world_resident_job_take(WResidentJob **job, WorldResident **candidate,
                            WResidentBuildTiming *timing);
void world_resident_job_cancel(WResidentJob **job);
void world_resident_activate(WorldResident **active,
                             WorldResident **candidate);
void world_resident_free(WorldResident *resident);
/* GL-thread cleanup of an INACTIVE resident, at most max_items batches/meshes
 * per call. Returns 1 and clears the slot when done; 0 leaves a partial owner.
 * The partial owner must not be queried/rendered. world_resident_free remains
 * safe for immediate shutdown/cancellation at any step. */
int world_resident_retire_step(WorldResident **resident, int max_items);

#endif

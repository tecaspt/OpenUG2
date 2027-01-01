/* ai.h — shared source roads, free-roam traffic and physics-driven racers. */
#ifndef OPENUG2_AI_H
#define OPENUG2_AI_H

#include "nfsu2.h"
#include "physics.h"
#include "debug.h"
#include "race_ai_source.h"
#include "career_data.h"
#include "career_roads.h"

#define N_AI 4
#define N_RACE_AI 5
#define N_TRAFFIC_MAX 16
#define N_ROAM_VISUALS (N_AI + 2) /* reuse four traffic models and two racer models */
#define N_OPENWORLD_AI (N_TRAFFIC_MAX + 2)
#define N_WORLD_AI (N_OPENWORLD_AI + N_RACE_AI)
/* Keep the original racer slots stable as traffic density changes. */
static inline int ai_traffic_is_racer(int k) { return k>=N_AI && k<N_ROAM_VISUALS; }
static inline int ai_traffic_visual(int k) { return k<N_ROAM_VISUALS?k:k%N_AI; }
static inline int ai_event_visual(int k) { return N_AI+k%(N_ROAM_VISUALS-N_AI); }
/* Measured full-throttle acceleration for a model, in m/s². A zero bin count
 * leaves the existing chassis response in charge. The curve travels with its
 * car when grids, recovery candidates and forecasts are copied. */
#define AI_ENGINE_BINS 40
#define AI_ENGINE_STEP 2.5f
typedef struct { int bins; float accel[AI_ENGINE_BINS], top; } AiEngine;
typedef struct { float capacity, left; int active, strong; } AiNitrous;   /* strong: one of the higher two bottles */
int ai_race_engine_kind(int kind);
/* an AI racer following the racing line */
struct AiCar {
    float pos[3], head, spd, wheel_angle, turn_rate, col[3];
    float half_length, half_width, height;
    float mass; /* tonnes from GLOBALB when available; zero uses neutral mass */
    int t, lap, prevrel, braking;
    float vel[2], steer, target_speed;
    PhysVehicle vehicle;
    N2PhysicsAttr powertrain;
    int has_powertrain;float tyre_radius;
    float sound_reference_mps, previous_mps[3]; /* Audio uses velocity before the last physics step. */
    float sound_drive_pedal; int sound_handbrake; /* actual signed pedal and handbrake passed to the last step */
    AiEngine engine, boosted;
    AiNitrous nos;
    PhysRideState ride;
    PhysRideSupport support;
    int ride_ready;
    float wall_speed; /* m/s removed by walls in the last step, along ride.wall_normal */
    float contact_impulse; /* sum of pair impulses in the most recent shared solve, tonne m/s */
    float drag_wall_peak,drag_car_peak; /* largest individual impulses this tick, tonne m/s */
    int traffic_hit; /* a traffic counterpart delivered a positive impulse in the shared solve */
    int local_contact; /* a resolved pair had a local player as its other car */
    int pair_contact;  /* a pair was resolved in the most recent shared solve */
    float wheel_steer[2]; /* actual player front angles for render interpolation */
    int render_visible; /* renderer's last conservative frustum test; never simulation input */
    int traffic; /* free-roam traffic: career closure quads let it through */
};

/* Render-only pose between the last two ticks; never feed it to simulation.
   before.wheel_angle must be unwrapped relative to after for this tick. */
void ai_render_pose(AiCar *out,const AiCar *before,const AiCar *after,float alpha);

/* Road nodes read from the game's shared RoutesFreeRoam.bin files. A record's
 * points are ordered; next[] joins consecutive points within that record. */
typedef struct { int node; float score; } AiSpawnCandidate;
typedef struct {
    float distance;
    uint32_t flags;
    int road_start;
    unsigned char lanes[8], speed[8], reversed, off_route;
    int8_t slot_center[8];
    uint16_t width_negative,width_positive; /* in 1/256 m */
    int16_t tangent_x,tangent_y; /* in 1/32766 units */
    int16_t height_eighths;
    int8_t slope_lateral,slope_longitudinal; /* in 1/128 units */
} AiTrafficNode;
/* Raw sampling includes closed slots and valid zero centres. */
static inline int ai_traffic_slot_raw_offset(const AiTrafficNode *node,int slot,float *offset) {
    if(!node || !offset || slot<0 || slot>=8)return 0;
    uint16_t width=node->width_negative>node->width_positive?node->width_negative:node->width_positive;
    *offset=(float)node->slot_center[slot]*(float)width/(128.0f*256.0f);
    return 1;
}
/* Return whether a slot is active; a valid centre offset may be zero. */
static inline int ai_traffic_slot_offset(const AiTrafficNode *node,int slot,float *offset) {
    if(!node || slot<0 || slot>=8 || !node->lanes[slot])return 0;
    return ai_traffic_slot_raw_offset(node,slot,offset);
}
typedef struct {
    float *points;
    int count, gap_index[3];
} AiTrafficZone;
typedef struct {int target; uint32_t flags;} AiEventLink;
typedef struct {
    float *xy; int *next, n; float *half_width;
    /* Explicit source route-point joins; packed traffic flags remain undecoded. */
    int (*join)[2], njoin, joins_present;
    int *join_start;
    unsigned char *join_known; /* per node: its source file has a join table */
    /* Optional query index built by ai_roads_index (zero = linear scans):
       predecessors per node and a uniform node grid. Never changes results. */
    int *pred_start, *pred_list, *cell_start, *cell_list, gw, gh;
    float gx0, gy0;
    /* Mutable scratch for sequential traffic queries. Shallow copies share it;
       only the owning road network may free it. Queries are not reentrant. */
    AiSpawnCandidate *spawn_scratch;
    size_t spawn_capacity;
    AiTrafficNode *traffic_nodes;
    int traffic_metadata_valid;
    AiTrafficZone *traffic_zones; int traffic_zone_count;
    float traffic_gaps[3][3][2]; int traffic_gaps_valid;
    AiEventLink (*event_links)[2];
} AiRoadNet;
/* Append one free-roam file with authored heights and directed joins.
   Caller owns *height and passes a shared capacity initialized to zero. */
int ai_roads_append_3d(AiRoadNet *roads, const unsigned char *data, long len,
                       int *capacity, float **height);
int ai_roads_index(AiRoadNet *roads);
int ai_roads_load(AiRoadNet *roads, const char *tracks_root);
int ai_roads_load_event(AiRoadNet *roads,const char *tracks_root,int event_id,int reverse);
int ai_roads_traffic_global(AiRoadNet *roads,const unsigned char *data,long len);
/* Load-time inferred membership of the prepared event corridor. */
void ai_roads_traffic_course(AiRoadNet *roads,const N2Path *path);
void ai_roads_free(AiRoadNet *roads);

#define AI_RACER_PLAN 40
#define AI_RACER_AVOID 8
/* Free-roam outrun encounters with roaming racers (see roam_encounter). */
enum { AI_ENCOUNTER_CRUISE, AI_ENCOUNTER_RACING, AI_ENCOUNTER_WON, AI_ENCOUNTER_LOST };
#define AI_OUTRUN_ENGAGE_M 25.0f /* challenge range */
#define AI_OUTRUN_LEAD_M 300.0f
#define AI_OUTRUN_LEAD_IMPERIAL_M (AI_OUTRUN_LEAD_M + 4.9f)
/* Free-roam cars follow the authored road paths, independently of circuits. */
typedef struct {
    int closure_selection;
    unsigned closure_revision;
    int prev, from, to, after;
    float along, travelled, cruise_speed;
    int stop_reason, present;
    unsigned respawns, wait_ticks;
    float lane_offset, max_impact;
    unsigned air_ticks;
    /* Driver preview is stable within one immutable resident and body size. */
    const N2Mesh *preview_scene;
    float preview_body[3], preview_z[8];
    int preview_from[8], preview_to[8], preview_after[8];
    unsigned preview_valid;
    float lane_limit;
    int clearance_valid;
    int racer; /* free-roam rival: plans corners and gaps like circuit racers */
    float racer_limit; /* m/s for the road ahead, refreshed every 5 ticks */
    int plan[AI_RACER_PLAN], nplan, plan_end; /* racer's nodes from `to` on */
    float pass_want, pass_shift; /* racer's overtaking shift left of its lane, m */
    int pass_ok; /* the shifted line is wall-clear and supported */
    int encounter, outrun_ticks; /* AI_ENCOUNTER_*, racers only */
    unsigned result_ticks; /* Retain the result through the four-second HUD display. */
    int player_leads, lead_changes, chase; /* chase: route choices head for goal */
    float outrun_lead, outrun_goal_m; /* metres, lead is positive for the player */
    float goal[2]; /* rival chase target */
    int avoid[AI_RACER_AVOID][2], navoid; /* racer's banned dead-end branches */
    unsigned avoid_next;
    int traffic_direction, traffic_lane, traffic_authored;
    unsigned traffic_cursor;
    unsigned traffic_last_tick; int traffic_tick_valid;
    float traffic_placement_distance;
} AiTraffic;
typedef struct {
    N2Scene *scene;
    const CareerRoads *career_roads;
    const float (*obst)[4], (*obstz)[2];
    const int *obstsrc;
    int nobst;
    float eye[3], view[2];
    float recovery_eye[2][3], recovery_view[2][2]; int recovery_views;
    int traffic_target; /* 0..N_TRAFFIC_MAX, roaming racers are independent */
    int ambient_only; /* road races retain traffic, without free-roam rivals */
    const RaceAiSource *race_source;
    int race_source_choice,race_difficulty; /* source-order variant; 0 easy, 1 medium, 2 hard */
    uint32_t race_source_key; /* career event hash when race_source_exact is set */
    int race_source_exact;
    const WRace *race_player; /* active player checkpoint state for catch-up */
    float race_pace; /* km/h; <0 each car's own flat-out speed, 0 conservative diagnostic pace */
    const AiCar *ambient;
    const AiTraffic *ambient_routes;
    int ambient_count;
    const RrOptions *race_options; /* borrowed opt-in; NULL preserves legacy policy */
    int race_humans; /* 0: local policy; otherwise complete network field, including owner */
    int race_split; /* local second player, kept separate from network allocation */
    /* Career road closures (0x3414d): lines with closed_bit set in their stage
       mask turn free-roam racers away. Borrowed; 0 bits means all open. */
    const CdBarrier *closed; int nclosed; uint32_t closed_bit;
    const N2EventInfo *traffic_info;
    int traffic_density,traffic_direction;
    float traffic_loop_length,traffic_grid_distance;
    const AiCar *local_players; int local_player_count;
    const AiCar *racers; int racer_count;
    const struct UG2TrackCollision *drift_collision; int drift_event_group;
    unsigned traffic_tick;
} AiTrafficWorld;
/* Only spawned traffic with a usable route contributes, never racers. */
static inline int ai_drift_traffic_distances(const AiTrafficWorld *world,const float pos[3],float out[N_OPENWORLD_AI]) {
    if(!world || !pos || !world->ambient || !world->ambient_routes)return 0;
    int count=0,limit=world->ambient_count;
    if(limit>N_OPENWORLD_AI)limit=N_OPENWORLD_AI;
    for(int k=0;k<limit;k++) {
        const AiCar *car=world->ambient+k;const AiTraffic *route=world->ambient_routes+k;
        if(!route->present || !car->traffic || (route->to<0 && route->stop_reason!=9))continue;
        float x=car->pos[0]-pos[0],y=car->pos[1]-pos[1],z=car->pos[2]-pos[2];
        float d=sqrtf(x*x+y*y+z*z);if(isfinite(d))out[count++]=d;
    }
    return count;
}
float ai_traffic_route_delta(float distance,float reference,float loop);
int ai_traffic_zone_gap(const AiRoadNet *roads,float x,float y,int density,float out[2]);
static inline int ai_actor_slot(int k,int racing) { return racing?k-N_RACE_AI:k; }
static inline int ai_actor_present(int k,int racing,int racers,const AiTraffic *routes) {
    if(racing && k>=0 && k<racers)return 1;
    int slot=ai_actor_slot(k,racing);
    return slot>=0 && slot<N_OPENWORLD_AI && routes[slot].present;
}
static inline int ai_actor_visual(int k,int racing,int racers,int event) {
    if(racing && k<racers)return event?ai_event_visual(k):ai_traffic_visual(k);
    int slot=ai_actor_slot(k,racing);return ai_traffic_visual(slot>=0?slot:0);
}
/* Next supported, collision-clear node; NULL car uses the default body size. */
int ai_road_next(const AiRoadNet *roads,const AiTrafficWorld *world,const AiCar *car,
                 int at,int previous,float z);
/* Optional read-only observer for behaviour audits; NULL in production. Called
 * once per free-roam simulation tick after contacts and population update. */
typedef void (*AiAuditHook)(const AiCar cars[N_OPENWORLD_AI],
                            const AiTraffic routes[N_OPENWORLD_AI], int n,
                            const AiRoadNet *roads, const AiTrafficWorld *world,
                            const AiCar *player, long tick);
extern AiAuditHook g_ai_audit_hook;
/* Optional observer of actual position corrections; never changes the solver.
 * kind 0: world walls/rails, kind 1: vehicle separation. */
typedef void (*AiContactHook)(const float before[3],const float after[3],int kind);
extern AiContactHook g_ai_contact_hook;
/* Optional read-only attribution of the world contacts the production solver
 * returned; NULL in production. Supplying it only fills the solver's existing
 * contact log and first-rail record. phase 0: vehicle step, 1: separation fix.
 * walls holds at most 8 entries; nwalls is the solver's full count. */
typedef void (*AiWallAuditHook)(const AiCar *car,const PhysWallContact *walls,int nwalls,
                                int rail_mesh,int rail_tri,int nrails,int phase);
extern AiWallAuditHook g_ai_wall_audit_hook;
/* Work counters for the optional frame profiler; the caller resets them. */
typedef struct { long passes, pairs, hits, world_fixes, wall_candidates, spawn_checks; } AiPerf;
extern AiPerf g_ai_perf;
/* Resolve all live player/AI contacts together; return the player's hit level.
   Pass each car once. player may be NULL for AI-only simulation. */
float ai_car_contacts(AiCar *const cars[], int count, const AiTrafficWorld *world,
                       const AiCar *player);
/* One observation per player/other pair in this call, including near pairs
 * within 0.02 m. `other` is borrowed from cars; caller owns the output array.
 * normal points from player to other. The velocity and impulse fields describe
 * the greatest observed speed over the solver's relaxation passes; impulse
 * sums the magnitudes actually delivered by the solver before world fixes. */
typedef struct {
    const AiCar *other;
    float normal[2], closing_mps, tangent_mps, player_momentum, normal_impulse;
    int overlapping;
    float heading_dot, end_dot_player, end_dot_other;
} AiCarContact;
float ai_car_contacts_observed(AiCar *const cars[], int count, const AiTrafficWorld *world,
                               const AiCar *player, AiCarContact *out, int capacity, int *out_count);
/* As above, with a second optional local player for per-car contact flags. */
float ai_car_contacts_two_players(AiCar *const cars[], int count, const AiTrafficWorld *world,
                                  const AiCar *player, const AiCar *second,
                                  AiCarContact *out, int capacity, int *out_count);
int ai_traffic_offscreen(const float eye[3], const float view[2],
                         const float pos[3]);
/* Reset/spawn the requested traffic plus two rivals. Returns a slot range,
 * not a live count: inspect routes[k].present when iterating it. */
int ai_traffic_spawn(const AiRoadNet *roads, const AiTrafficWorld *world,
                     AiCar cars[N_OPENWORLD_AI],
                     AiTraffic routes[N_OPENWORLD_AI], const float player[3],
                     float player_heading);
int ai_traffic_respawn(const AiRoadNet *roads, const AiTrafficWorld *world,
                       AiCar cars[N_OPENWORLD_AI],
                       AiTraffic routes[N_OPENWORLD_AI], int k, const float player[3],
                       float player_heading);
/* Reconcile density without removing visible cars. At most one spawn attempt
 * per call; call periodically. Returns the slot range to iterate (holes allowed). */
int ai_traffic_update(const AiRoadNet *roads,const AiTrafficWorld *world,
                       AiCar cars[N_OPENWORLD_AI],AiTraffic routes[N_OPENWORLD_AI],
                       const float player[3],float heading);
/* Outrun: the nearest cruising rival the player may challenge now, or -1;
   ai_outrun_begin starts it (the player pressed Enter Race). */
int ai_outrun_challengeable(const AiCar cars[], const AiTraffic routes[], int count,
                            const AiCar *player);
void ai_outrun_begin(AiCar cars[], AiTraffic routes[], int k, int imperial_units);
void ai_traffic_follow(AiCar cars[N_OPENWORLD_AI], AiTraffic routes[N_OPENWORLD_AI],
                       const AiRoadNet *roads, int k, int count, const AiCar *player);
void ai_traffic_step(AiCar *car, AiTraffic *route, const AiRoadNet *roads,
                     const AiTrafficWorld *world);

/* (Re)load a racing-line circuit and grid the AI cars on it. Returns the AI
 * count (0 if the file has no usable loop). Frees any previously loaded path,
 * so it is safe to call repeatedly (e.g. when the menu switches circuit).
 * The player spawns at (cx,cy) — the densest built-up spot — facing the line. */
int load_circuit(const char *dataroot, const char *circuit, N2Scene *scene,
                 N2Path *aipath, AiCar *ais, float spawn[3],
                 float *heading0, int *start_idx, float cx, float cy);

/* Use the same shipped circuit line for free-roam rivals without moving or
 * rotating the player. Returns zero in districts with no usable loop. */
int load_roaming_circuit(const char *dataroot, const char *circuit, N2Scene *scene,
                         N2Path *aipath, AiCar *ais, const float player[3],
                         int *start_idx);

/* One tick for one AI: steer toward the next waypoint, pace for the bend
 * ahead, rubber-band toward player_prog (monotonic lap*n+rel progress),
 * follow the ground, count laps. k staggers per-car top speed. */
void ai_step(AiCar *ai, int k, const N2Path *aipath, N2Scene *scene,
             int start_idx, int player_prog);

/* Input-only driver. Borrows a validated open/closed XY polyline; never writes
 * the car pose/velocity or queries/snaps its ground height. Speeds: m/tick. */
typedef struct {
    const N2Path *path;
    int segment, direction, stalled, finished, failed, loop, turns;
    float start, progress, length, checkpoint, error, target[2], target_heading, target_kmh, error_limit;
} AiDrive;
typedef struct { float throttle, steer; int handbrake; } AiDriveInput;
int ai_drive_route_valid(const N2Path *path);
int ai_drive_init(AiDrive *drive, const N2Path *path, const float pos[3], float heading);
/* Authored corridor bound, with normal physical support/collision still required. */
int ai_drive_join(AiDrive *drive,const N2Path *path,const float pos[3],float heading,float corridor);
AiDriveInput ai_drive_step(AiDrive *drive, const float pos[3], float heading, float speed);

/* Event courses come from source lane distances; raw-list jumps are rejected. */
int ai_race_course(const char *tracks_root,const WEvent *event,N2Path *out);
float ai_course_heading(const N2Path *path,const float pos[3]);
float ai_course_lateral(const N2Path *path,const float pos[3]);
float ai_drag_lane_target(const AiTrafficWorld *world,const AiCar *car,const AiDrive *line,
        float current,const float *lanes,int count,int direction);
/* pass_side: sign of the committed passing offset, zero when no pass is active. */
typedef struct {
    WRace progress; AiDrive drive; PhysManual gearbox;
    float offset,finish_at,pass_side; int blocked,finishing;
    float turn_speed; /* m/s, zero when no lane-speed limit is active */
    int drop_phase,drop_ticks; /* 0: normal, 1: validated launch, 2: airborne; bounded by the forecast */
    int back_ticks,back_tries; /* backing away from what the nose is against, and how often at this place */
    float back_from[2],back_progress;
    int lost_ticks;            /* since the driver gave up: off the road, or no way on */
    int returns;float returned_at;   /* times put back at about the same place, and that place (progress, metres) */
    float road_z;              /* height of the road it last stood on: where a car that fell off the world is put back */
    const RaceAiSource *source;
    float source_scale;
    int source_skill,source_catch_up;
    int drift_class; float drift_reference_speed;
    int eliminated,entrant_id; /* optional KO state; 0 preserves ordinary field */
} AiRace;
/* [inferred] Eliminated racers leave all host actor lists; traffic is unchanged. */
static inline int ai_actor_present_rules(int k,int racing,int racers,const AiTraffic *routes,const AiRace *drivers) {
    if(racing && (racers<0 || racers>N_RACE_AI))return 0;
    if(!ai_actor_present(k,racing,racers,routes))return 0;
    return !racing || k>=racers || !drivers || !drivers[k].eliminated;
}
void ai_race_eliminate(AiCar *car,AiRace *driver);
void ai_drag_impact(const AiCar *car,AiRace *driver);
/* Produce a temporary chassis with fitted acceleration for ordinary local
 * race opponents. Returns zero when the caller should use the existing car. */
int ai_race_engine_vehicle(const AiCar *car,const AiRace *driver,
                           const AiTrafficWorld *world,float throttle,int handbrake,
                           PhysVehicle *vehicle);
/* Nominal intent from source settings; shared turn/body/braking limits still apply. */
float ai_race_pace(const AiCar *car,const AiRace *driver,int index,
                  const AiTrafficWorld *world,const AiCar *player);
/* Places numbered source grids as one field. slot[0] is the player's 1-based place in that field and slot[k]
   opponent k's (rr_grid); NULL, or anything but a permutation of the field, leaves the player last.
   Returns opponent count. race_humans prepares remote slots on the authored grid.
   Solo downhill returns zero with its player course
   and a borrowed player driver in drivers[0] for the physics checker. */
int ai_race_prepare(const char *tracks_root,const WEvent *event,WRace *race,
        const AiTrafficWorld *world,N2Path *path,AiCar cars[N_RACE_AI],AiRace drivers[N_RACE_AI],
        AiCar *player,const int *slot);
int ai_nitrous_step(AiCar *car, const AiRace *driver, const AiTrafficWorld *world, int slot, float target_mps, float throttle, float steer, float lead, float remaining);
void ai_race_step(AiCar cars[N_RACE_AI],AiRace drivers[N_RACE_AI],int k,int count,
        int circuit,const AiTrafficWorld *world,const AiCar *player);

#endif

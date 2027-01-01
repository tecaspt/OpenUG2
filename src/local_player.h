/* local_player.h - the second player on this machine (split screen). Included by main.c after the player car's helpers.
 *
 * Player two drives one of the race's opponent slots: the slot's AiCar holds the pose, so drawing, vehicle contacts,
 * positions, the minimap and the results treat it like any other car. Only its driver differs: instead of
 * ai_race_step, lp_step runs the same full drivetrain as player one's car, with this player's own controls.
 * Downhill drift uses a separate score state for each local driver. */
#ifndef OPENUG2_LOCAL_PLAYER_H
#define OPENUG2_LOCAL_PLAYER_H

#include "lamp_flare_math.h"

typedef struct LocalPlayer {
    int on;                    /* asked for */
    int ready;                 /* drive holds a car */
    int slot;                  /* index into the opponent cars, -1 before the race start */
    int mirror;                /* tests: repeat player one's controls */
    uint32_t src;              /* CX_SRC_* this player owns */
    char car[32];
    Stage1Drive drive;
    Stage5WorldSource ground;
    PhysSurface surface;
    float throttle, steer;
    int handbrake, nitrous;
    TyreNoise tyre_noise; float skid;
    float exhaust_burst;       /* latest drivetrain flame event awaiting the world pass */
    int burning;               /* the bottle is open */
    int finish_tick, place;    /* set when this player reaches the finish */
    int walls;                 /* wall contacts since the start */
    float style_wall_impulse;  /* last wall-solve velocity change times mass, tonne m/s */
    float road[4][4];          /* poses on the road, one every half second */
    int roads, road_tick, lost;
} LocalPlayer;

static int lp_load(LocalPlayer *p, const unsigned char *data, long len, const Stage5WorldSource *world)
{
    DrvCar engine; ResCar resistance; BrkCar brakes; LatCar lateral; CtCar contacts; BodyCar body;
    p->ready = 0; p->slot = -1;
    if (!data || !stage1_car_read(data, len, p->car, &engine) || !stage2_car_read(data, len, p->car, &resistance) ||
        !stage3_car_read(data, len, p->car, &brakes) || !stage4_car_read(data, len, p->car, &lateral) ||
        !stage5_car_read(data, len, p->car, &contacts) || !stage5_body_car_read(data, len, p->car, &body)) return 0;
    p->ground = (Stage5WorldSource){world->scene, world->collision, &p->drive, NULL, NULL};
    if (stage1_drive_init(&p->drive, &engine, &resistance, 0) || stage3_drive_brakes(&p->drive, &brakes, 0, 0) ||
        stage4_drive_lateral(&p->drive, &lateral, 1/lat_inertia(engine.mass, lateral.dimensions), 0) ||
        stage5_drive_contacts(&p->drive, &contacts, stage5_world_query, &p->ground) ||
        stage5_drive_body(&p->drive, &body, 1, 0, 0)) return 0;
    long row = n2_global_car_record(data, len, p->car);
    int forced = row >= 0 && row <= len - 0x890 && n2_u32(data + row + 0x844) != 0;
    stage1_drive_class(&p->drive, drv_perf_class_resolve(forced, crat_shift_score(&engine, resistance.drag)));
    p->surface = PHYS_SURF_ROAD;
    p->ready = 1;
    return 1;
}

/* On the grid, or put back on the road: the car stands still in its slot's pose. */
static void lp_place(LocalPlayer *p, AiCar *car, int slot)
{
    p->slot = slot; p->walls = 0; p->roads = p->road_tick = p->lost = 0; p->throttle = p->steer = 0; p->handbrake = 0;
    p->burning = 0; p->exhaust_burst = 0;
    p->style_wall_impulse=0;
    p->tyre_noise = (TyreNoise){0};
    p->skid = 0;
    car->vel[0] = car->vel[1] = car->spd = 0;
    p->ground.ride = &car->ride; p->ground.ride_ready = &car->ride_ready;
    stage1_drive_reset(&p->drive, car->vel, car->head);
}

static void lp_read_controls(LocalPlayer *p, const CxInput *cx, const Uint8 *keys, int allowed, int manual)
{
    p->throttle = allowed ? cx_throttle_src(cx, keys, p->src) : 0;
    p->steer = allowed ? cx_steer_src(cx, keys, p->src) : 0;
    p->handbrake = allowed && cx_action_down_src(cx, keys, CB_ACT_HANDBRAKE, p->src);
    p->nitrous = allowed && cx_action_down_src(cx, keys, CB_ACT_NITROUS, p->src);
    int up = allowed && cx_action_down_src(cx, keys, CB_ACT_SHIFT_UP, p->src);
    int down = allowed && cx_action_down_src(cx, keys, CB_ACT_SHIFT_DOWN, p->src);
    stage1_drive_controls(&p->drive,manual,up,down);
}

/* One simulation tick, in the order of player one's: controls, drivetrain and body, walls, ride pose. held: the car
 * stands on its brakes (countdown); racing: the race has started. */
static void lp_step(LocalPlayer *p, AiCar *car, const AiTrafficWorld *world, int racing, int held,
                    RrDrift *drift)
{
    const N2Scene *scene = world->scene;
    float old[3] = {car->pos[0], car->pos[1], car->pos[2]}, z = car->pos[2];
    float old_heading=car->head;
    float throttle = held ? fmaxf(0, p->throttle) : p->throttle, steer = held ? 0 : p->steer;
    const PhysSurface *want = world_ground_at(scene, old[0], old[1], old[2], &z) == WSURF_TERRAIN ? &PHYS_SURF_TERRAIN
                                                                                                 : &PHYS_SURF_ROAD;
    float *now = (float *)&p->surface; const float *target = (const float *)want;
    for (int i = 0; i < 5; i++) now[i] += (target[i] - now[i])*(1.0f/9.0f);
    p->drive.start_hold = held;
    p->drive.session = drive_session_local(racing, held);
    if (held) { car->vel[0] = car->vel[1] = car->spd = 0; stage1_nos_fill(&p->drive); }
    p->burning = stage1_nos_tick(&p->drive, racing && p->nitrous) > 0;
    DrvUpgrade flame_upgrade;
    career_drv_upgrade(p->car, &flame_upgrade);
    car_flame_prepare(&p->drive, flame_upgrade.turbo);
    stage1_drive_step(&p->drive, car->pos, car->vel, &car->head, &car->spd, throttle, steer, held || p->handbrake,
                      &p->surface, &car->vehicle, car->ride_ready ? &car->ride : NULL);
    car_flame_step(&p->drive, flame_upgrade.turbo, &p->exhaust_burst);
    int walls = 0, rails = 0;
    float before_wall[2]={car->vel[0],car->vel[1]};
    p->style_wall_impulse=0;
    if (racing) {
        PhysWallContact contacts[8]={0};
        WRailHit rail={0};
        float box[6] = {-car->half_length, -car->half_width, 0, car->half_length, car->half_width, car->height};
        float dz = car->ride_ready && !car->ride.contact_mask
                 ? (car->ride.vz - PHYS_RIDE_G/PHYS_TICKRATE)/PHYS_TICKRATE : 0;
        walls = world_body_walls_move(scene, old, car->pos, car->vel, car->head, box, car->pos[2] + .05f,
            car->pos[2] + car->height, dz, world->obst, world->obstz, world->nobst, world->obstsrc,
            drift?contacts:NULL, drift?8:0, drift?&rail:NULL, &rails);
        if(drift) {
            PhysWallContact hit=rail.contact;
            for(int k=0;k<walls && k<8;k++)if(contacts[k].incoming_mps>hit.incoming_mps)hit=contacts[k];
            if(hit.incoming_mps>0) {
                const float normal[2]={hit.nx,hit.ny};
                race_drift_wall_hit(drift,hit.incoming_mps,car->vel,p->drive.drivetrain.car.mass,
                    car->half_length,car->half_width,car->head,remainderf(car->head-old_heading,6.2831853f),normal);
            }
        }
    }
    if (walls || rails) {
        float mass=p->drive.drivetrain.car.mass;
        p->style_wall_impulse=hypotf(car->vel[0]-before_wall[0],car->vel[1]-before_wall[1])*
            PHYS_TICKRATE*(mass>0?mass:1.4f);
        p->walls++;
        car->spd = car->vel[0]*cosf(car->head) + car->vel[1]*sinf(car->head);
        if (p->drive.dynamic_initialized) stage5_body_host_correction(&p->drive, car->pos, car->vel);
    }
    if (p->drive.dynamic_initialized) { stage5_export_ride(&p->drive, car->pos, &car->ride); car->ride_ready = 1; }
    car->steer = steer;
    car->braking = lamp_player_braking(p->drive.drivetrain.brake, held);
    memcpy(car->wheel_steer, p->drive.wheel_angle, sizeof car->wheel_steer);
}

/* Player one's fall recovery for this car: no road below for 1.5 s, or 15 m under it, puts the car back where it was
 * about two seconds earlier. Returns 1 when it moved the car. */
static int lp_recover(LocalPlayer *p, AiCar *car, const N2Scene *scene)
{
    float z = car->pos[2];
    int ground = world_ground_at(scene, car->pos[0], car->pos[1], car->pos[2], &z);
    if (ground == WSURF_ROAD && car->ride_ready && car->ride.contact_mask) {
        p->lost = 0;
        if (++p->road_tick >= 30) {
            float *q = p->road[p->roads++ % 4];
            p->road_tick = 0; memcpy(q, car->pos, 3*sizeof *q); q[3] = car->head;
        }
    } else p->lost = ground == WSURF_ROAD || ground == WSURF_TERRAIN ? 0 : p->lost + 1;
    if (!p->roads || (p->lost <= 90 && car->pos[2] >= p->road[(p->roads - 1) % 4][2] - 15.0f)) return 0;
    const float *q = p->road[(p->roads >= 4 ? p->roads - 4 : 0) % 4];
    printf("recovery: player 2 lost the road at (%.1f %.1f %.1f), back to (%.1f %.1f %.1f)\n",
           car->pos[0], car->pos[1], car->pos[2], q[0], q[1], q[2]);
    memcpy(car->pos, q, 3*sizeof *q); car->head = q[3]; car->ride_ready = 0;
    lp_place(p, car, p->slot);
    return 1;
}

/* After the shared vehicle contacts moved the car. */
static void lp_contact(LocalPlayer *p, const AiCar *car, const float pos[3], const float vel[2])
{
    if (p->drive.dynamic_initialized && (memcmp(pos, car->pos, 2*sizeof *pos) || memcmp(vel, car->vel, 2*sizeof *vel)))
        stage5_body_host_correction(&p->drive, car->pos, car->vel);
}
#endif

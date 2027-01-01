/* Gameplay adapters for approved Stages 1–5 and body response. World query,
 * selectors and effective data are explicit. See docs/DRIVETRAIN.md. No IO. */
#ifndef OPENUG2_DRIVE_STAGE1_H
#define OPENUG2_DRIVE_STAGE1_H
#include <math.h>
#include "drivetrain.h"
#include "resistance.h"
#include "lateral.h"
#include "contact.h"
#include "physics.h"
#include "body_response.h"
#include "hydraulic_driver.h"
#include "hydraulic_motion.h"
#include "drive_session.h"
#include "nitro_flame.h"
/* TASK-BS rest hold: the largest forward body speed still counted as standstill.
 * The forward channel both call sites read is a body velocity in m/s - ct_export
 * projects CtPose.velocity, which the dynamic path fills from Drivetrain.body.velocity,
 * and the ordinary adapter projects the same velocity onto the body basis - so this
 * bound is m/s too, and it has to sit between two other speeds of the same policy:
 * above the 0.067 m/s (0.24 km/h) a car reaches under reverse idle thrust when the
 * hold first takes it, so idle thrust can never carry the car out of the window and
 * back out of the brake; and below the 0.3 m/s the braking term already recognises,
 * so a held pedal is never left with neither a brake nor a rest hold. 0.1 m/s is
 * 0.36 km/h, inside the 0.5 km/h the HUD already rounds to 0.00. Measured across the
 * candidate bounds in reports/parity/bs/ceiling.c: 0.025 m/s and lower lose the car to
 * idle thrust (it reaches 19.5 m/s on the held pedal), and 0.5 m/s and above open the
 * gap against the braking term. */
#define DRV_REST_SPEED 0.1f
/* How long the brake pedal must hold a genuinely still car before it is allowed
 * to hand off to reverse. The original car needs a deliberate hold on the
 * pedal to back off from a stop; 0.25 s of standstill is that deliberateness.
 * During the hold the pedal brakes; after it, the pedal can drive reverse. */
#define DRV_REST_REVERSE_S 0.25f
struct Stage1Drive;
typedef void (*StageBodyObserve)(void *user,const struct Stage1Drive *state,float h,int preparation);
typedef struct {
    DrvCar car;ResCar resistance;CtCar contacts;BodyCar body;float brake_bias;int alternate;
} DriftDriveBase;
typedef struct Stage1Drive {
    Drivetrain drivetrain;
    NitroFlameState flame; /* renderer can observe count and last_value */
    int flame_mode; /* 0 uninitialized, 1 ordinary gearbox, 2 manual drag */
    int dynamic_body,dynamic_initialized;BodyCar body_car;BodyMotion motion;BodyMode body_mode;
    unsigned inertia_selector;int body_race,impulses_suppressed;float body_gravity;int body_rest;float body_awake_s;
    DriveSession session; /* body_race retains the resolved lifecycle status, not event family. */
    StageBodyObserve body_observe;void *body_observe_user;
    int contact_ready;CtState contacts;CtQuery contact_query;void *contact_user;
    HydraulicDriver hydraulic_driver;
    HydraulicControl hydraulic_input;
    HydraulicMotion hydraulics;
    int8_t hydraulic_events; /* signed retained collision count, supplied by the host */
    CtPose contact_pose;float contact_force[4][3],contact_moment[4][3];
    float contact_event,contact_v0,contact_s0; /* explicit U5-3 supplied host channels */
    float contact_age,contact_top; /* seconds since the last touch (<0: none), top speed then in m/s */
    int ready,reverse,prepared;
    /* TASK-BS seconds the brake pedal has been holding the car genuinely still
     * (see drive_stage1_rest); 0 while the car moves or the pedal is released.
     * Once it passes DRV_REST_REVERSE_S the pedal is allowed to select reverse
     * instead of only braking; the hold itself never expires while held. */
    float rest_hold;
    /* Start-line hold, set by the host every tick (0x40a280, 0x41e37e-0x41e399): the controller
     * forces neutral and the full service brake and leaves the throttle alone, so the engine revs
     * freely. The first tick without it selects first gear through the ordinary automatic. */
    int start_hold;
    int transmission_manual,manual_gear,shift_previous; /* option, selected gear index, held shift bits */
    ResCar resistance_car;
    ResInput resistance_input;
    ResBody body;
    ResAero aero;
    float prepared_wheel[4][2],prepared_moment[4];
    int lateral_ready;
    LatCar lateral_car;
    LatCommand steering;
    float wheel_angle[4],exported_forward,yaw_rate,yaw_momentum,inverse_yaw_inertia;
    /* Explicit host choices for U4-2/5: 60 Hz box histories; supplied angular damping. */
    float input_history[33],rate_history[9],previous_mapped,yaw_damping;
    unsigned input_cursor,rate_cursor;
    /* Supplied host channels; independent of existing arcade surface.drag. */
    float body_surface[4],rolling_surface[4];
    unsigned damage_mask;
    int state_code,alternate_movement,disable_stabilize;
    unsigned initial_lock_mask; /* explicit host reset fixture, not a retail default */
    float wheel_travel; /* mean signed angular travel during the last host tick */
    float wheel_angular_travel[4]; /* output-only per-wheel travel, including phase wraps */
    float nos_capacity,nos_remaining;int nos_on; /* nitrous bottle in seconds (filled at build/race start) */
    const DriftDriveData *drift_data;
    float drift_next_peak; /* both rear wheels, for the next preparation */
    DriftDriveBase drift_base;float drift_upgrade[6];int drift_layout,drift_difficulty;
} Stage1Drive;
int drv_upgrade_level(float u);
/* The ordinary stage-1 selector supports automatic and manual (including direct reverse).
 * Sample once before its first step and after each advancing physics tick. */
static inline int stage1_flame_tick(Stage1Drive *s, float turbo, double dt) {
    if (s->flame_mode != 1) { s->flame.initialized = 0; s->flame_mode = 1; }
    int level = drv_upgrade_level(turbo);
    return nitro_flame_tick(&s->flame, 0, s->drivetrain.gear - 1,
                            s->drivetrain.mode == DRV_CLUTCH_LOCKED, level, 0, dt);
}
static inline int stage1_flame_drag_tick(Stage1Drive *s, const PhysManual *drag, float turbo, double dt) {
    if (s->flame_mode != 2) { s->flame.initialized = 0; s->flame_mode = 2; }
    return nitro_flame_tick(&s->flame, 1, drag->gear, drag->shift <= 0.0f,
                            drv_upgrade_level(turbo), 0, dt);
}
/* Read only approved stock S1-1 fields via independent GLOBALB framing. */
int stage1_car_read(const unsigned char *data,long length,const char *name,DrvCar *out);
/* TASK-BS: nonzero while the body is genuinely still, i.e. travelling slowly
 * enough that a held service brake is what the car should be doing rather than
 * launching backwards. `forward` is the exported forward body velocity in m/s
 * (see DRV_REST_SPEED). */
int drive_stage1_rest(float forward,const DrvCar *car);
/* Career performance upgrades applied while reading (fractions 0..1 from cr_perf_fraction, levels 0..3);
 * NULL or all-zero = stock: every upgraded reader then returns exactly the stock reader's bytes. Decoded effects
 * (docs/parity/PERF-PAINT.md): weight (mass, centre.x, yaw scale), transmission (gearbox block by level), nitrous
 * (bottle seconds, NOS torque), engine (add-curve 0x530, engine brake 0x554), turbo (secondary torque to 0x620),
 * suspension (springs/dampers by `suspension`, anti-roll by `sway`, steering gain by `steer`, ride height),
 * brakes (service/handbrake/bias to 0x6C0), ECU (rpm block by ecu_level, torque 0x5F0, engine brake 0x614,
 * governor off) and tires (grip lerp 0x1E0/0x200 -> 0x650/0x670). */
typedef struct DrvUpgrade {
    float engine; int ecu_level; int gear_level; float tires; float suspension;
    float weight,turbo,brakes,ecu,nitrous,sway,steer; int governor_off;
    float aero_front,aero_rear;
    float mode_transmission,mode_suspension,mode_aero; /* category means, 0x5a663c */
    unsigned unique;
    /* Career tuning (docs/parity/TUNING-PHYSICS.md): one 41-byte record (neutral byte 100) and the
     * 0x34A1A descriptors already filtered to installed parts. NULL/0 = untuned. */
    const unsigned char *tune; const struct DrvTuneDesc *tune_desc; int ntune_desc;
} DrvUpgrade;
/* Same layout as CdTuneDesc (career_data.h). */
typedef struct DrvTuneDesc { unsigned part; signed char grade; unsigned char id, rule; float a, b; } DrvTuneDesc;
int stage1_drift_load(const char *root,DriftDriveData *out);
/* NULL restores the ordinary composed parameters. No IO/allocation, safe each frame. */
void stage1_drive_drift(Stage1Drive *state,const DriftDriveData *data,const DrvUpgrade *up);
float stage1_drift_yaw(const Stage1Drive *state,float sigma,float steer);
void drv_tune_lowering(const unsigned char *row,const DrvUpgrade *up,float mount[4][3]);
/* Retail level rounding (int)(clamp(u,0,1)*3+0.5), not cr_perf_level_of. */
int drv_upgrade_has_tuning(const DrvUpgrade *up);
int drv_upgrade_level(float u);
/* Retail mass formula m*((r450-1)*u+1), shared by the drive and contact readers. */
float drv_upgrade_mass(float mass,float r450,float u);
int stage1_car_read_upgraded(const unsigned char *data,long length,const char *name,const DrvUpgrade *up,DrvCar *out);
/* Read only approved S2-1 stock fields from the same independent framing. */
int stage2_car_read(const unsigned char *data,long length,const char *name,ResCar *out);
int stage2_car_read_upgraded(const unsigned char *data,long length,const char *name,const DrvUpgrade *up,ResCar *out);
/* Read only approved S3-1 stock fields via the same framing. */
int stage3_car_read(const unsigned char *data,long length,const char *name,BrkCar *out);
int stage3_car_read_upgraded(const unsigned char *data,long length,const char *name,const DrvUpgrade *up,BrkCar *out);
int stage5_car_read(const unsigned char *data,long length,const char *name,CtCar *out);
int stage5_car_read_upgraded(const unsigned char *data,long length,const char *name,const DrvUpgrade *up,CtCar *out);
int stage5_body_car_read(const unsigned char *data,long length,const char *name,BodyCar *out);
int stage5_body_car_read_upgraded(const unsigned char *data,long length,const char *name,const DrvUpgrade *up,BodyCar *out);
/* Explicit selectors/suppression. Stock inertia and limits may be replaced by
 * a supplied effective BodyCar; configuration composition is external. */
int stage5_drive_body(Stage1Drive *state,const BodyCar *car,unsigned selector,int session_status,int suppress_impulses);
/* External host collision boundary: translate X with host origin correction
 * and seed only horizontal P/V; no wheel or angular reset. */
void stage5_body_host_correction(Stage1Drive *state,const float origin[3],const float velocity[2]);
int stage5_drive_contacts(Stage1Drive *state,const CtCar *car,CtQuery query,void *user);
/* The car touched another vehicle this tick. top_speed in m/s, see crat_top_speed. */
void stage1_contact_touch(Stage1Drive *state,float top_speed);
/* Advances the time since the last touch and returns the rear grip event it leaves (0..1). */
float stage1_contact_event(Stage1Drive *state,float dt);
/* Reads the time curves from <root>/speed2.exe; 0 keeps the built-in shapes. */
int stage1_contact_curves(const char *root);
void stage1_steering_frame(Stage1Drive *state,float raw,const ResBasis *basis);
float stage5_drive_step(Stage1Drive *state,float position[3],float velocity[2],float *heading,float *speed,float pedal,float steer,int handbrake,const PhysRideState *ride);
int stage4_car_read(const unsigned char *data,long length,const char *name,LatCar *out);
int stage4_car_read_upgraded(const unsigned char *data,long length,const char *name,const DrvUpgrade *up,LatCar *out);
/* Configure geometry. Isolated prescribed/planar fixtures supply the inverse
 * yaw scalar/damping explicitly; BR composition uses its selected inertia.
 * The lower-stage planar fixture has a zero-centre mount-arm boundary. */
int stage4_drive_lateral(Stage1Drive *state,const LatCar *car,float inverse_inertia,float angular_damping);
/* Stage3 configuration is mandatory for gameplay service brakes. Initial lock
 * mask and relief switch are explicit host inputs (U3-2/3), not retail defaults. */
int stage3_drive_brakes(Stage1Drive *state,const BrkCar *car,unsigned initial_lock_mask,int relief_disabled);
/* Initial reduction is mandatory (U2-1). This host supplies ordinary mode,
 * G=1, no bonus/alternate mode/damage and unit surface channels explicitly. */
int stage1_drive_init(Stage1Drive *state,const DrvCar *car,const ResCar *resistance,float reduction);
/* Spawn/reset: retain car tuning, discard transient shaft/clutch state and
 * seed wheel rolling speed from host velocity (metres per 60 Hz tick). */
void stage1_drive_reset(Stage1Drive *state,const float velocity[2],float heading);
/* Moves a parked dynamic body by `delta` and turns it by `yaw` radians about world z, keeping its
 * suspension state (a scripted car carried along a path). No-op before the body is initialized. */
void stage1_drive_carry(Stage1Drive *state,const float delta[3],float yaw);
/* Replace the configured car atomically, retaining host providers and session
 * inputs while resetting transient motion to the supplied host velocity. */
/* Performance class 0..3 of the composed car. The original copies it into the gearbox when it builds the
 * car (0x5b6139); it scales the first-gear reaction on the engine (0x5aa937). Survives resets. */
static inline void stage1_drive_class(Stage1Drive *state,int perf_class) {
    if(perf_class>=0&&perf_class<=3)state->drivetrain.tune.perf_class=state->drivetrain.perf_class=(signed char)perf_class;
}
int stage1_drive_reconfigure(Stage1Drive *state,const DrvCar *car,const ResCar *resistance,
    const BrkCar *brakes,const LatCar *lateral,const CtCar *contacts,const BodyCar *body,
    const float velocity[2],float heading);
/* Supply the legacy drag adapter with the composed driving parameters. The
 * returned configuration borrows `source`, which the caller must retain. */
int stage1_drag_config(const Stage1Drive *state,N2PhysicsAttr *source,PhysDragConfig *config);
/* Callback context is the live Stage1Drive and must outlive the physics call. */
float stage1_drag_nos_torque(const void *state,float rpm,int gear);
/* Pedals of a car held on the start line; see Stage1Drive.start_hold. The service brake alone holds it. */
static inline DrvInput stage1_start_hold_input(Drivetrain *d,float pedal) {
    /* A gear still pending from before the hold would go in on the first throttle: the direct command
     * does not cancel it when the gearbox is in neutral already. */
    if(d->gear==DRV_GEAR_N)d->target_gear=DRV_GEAR_N;
    return (DrvInput){.throttle=pedal>0?fminf(pedal,1):0,.brake=1,.handbrake=0,.gear_cmd=DRV_GEAR_N};
}
/* One host 60 Hz tick, subdivided per S1-2.2. Pedal: W=+1, S=-1.
 * S brakes forward then selects reverse at rest; W brakes reverse then auto.
 * Stage5 configuration selects geometric loads and handbrake/grip; body
 * configuration adds dynamic 3D response. The original
 * lower-stage supplied-load adapter remains for its independent fixtures. */
float stage1_drive_step(Stage1Drive *state,float position[3],float velocity[2],
    float *heading,float *speed,float pedal,float steer,int handbrake,
    const PhysSurface *surface,const PhysVehicle *vehicle,const PhysRideState *ride);
/* Sample device levels; each car owns its edges. The option is live, including
 * while paused. docs/parity/MANUAL-GEARS.md. */
void stage1_drive_controls(Stage1Drive *state,int manual,int up,int down);
/* Shared ordinary/contact driver boundary. */
int stage1_drive_command(const Stage1Drive *state,int reverse);
void stage1_drive_frame_begin(Stage1Drive *state,const DrvInput *input,float dt);
float stage1_drive_rpm(const Stage1Drive *state);
int stage1_drive_gear(const Stage1Drive *state); /* HUD: R=-1,N=0,forward=1..6 */
/* Nitrous bottle: refill to capacity (car build, race start; respawn/reset keeps the state). */
void stage1_nos_fill(Stage1Drive *state);
/* Advance by dt seconds with the button state; returns the burn level 0..3 (0 = off) and publishes it to the
 * drivetrain. Starts only from shut with fuel left, burns 1 s/s while held, stops on release or empty. */
int stage1_nos_update(Stage1Drive *state,int pressed,float dt);
/* Both players burn fuel inside the fixed-step loop. A display frame can
 * contain several ticks, each of which accounts for only its own time. */
static inline int stage1_nos_tick(Stage1Drive *state,int pressed){
    return stage1_nos_update(state,pressed,1.0f/PHYS_TICKRATE);
}
/* Remaining fraction of the bottle 0..1 (0 without a kit). */
float stage1_nos_fraction(const Stage1Drive *state);
#endif

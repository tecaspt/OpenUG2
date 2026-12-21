#ifndef FE_DYNO_MATH_H
#define FE_DYNO_MATH_H

#include <stddef.h>
#include <stdint.h>

/* A chart point derived from an already available retail-format torque curve.
 * This API neither starts a run nor supplies missing vehicle data. */
typedef struct { float rpm, torque, power; } FeDynoPoint;
typedef struct { float torque, torque_rpm, power, power_rpm; } FeDynoPeaks;
#define FE_DYNO_TORQUE_COLOR UINT32_C(0xffaa8000)
#define FE_DYNO_POWER_COLOR UINT32_C(0xff1a95af)

/* Slider arithmetic: 0x522579-0x5225a3, 0x4ff59e-0x4ff625,
 * 0x5273a7-0x527404. Display and input intervals may differ. */
float fe_dyno_slider_step(float display_min, float display_max);
float fe_dyno_slider_move(float value, float step, float input_min, float input_max, int direction);
int fe_dyno_slider_fill(float value, float input_min, float input_max,
                        float display_min, float display_max, float *left, float *right, float *offset);

/* UNVERIFIED capture fit: applies nine saved ECU bytes (neutral 100). */
void fe_dyno_apply_ecu(const float base[9], const uint8_t ecu[9], float out[9]);

/* Nine equally spaced torque samples; returns zero for invalid inputs or
 * insufficient output capacity. imperial selects lb-ft and mechanical hp. */
size_t fe_dyno_chart_points(const float torque[9], float min_rpm, float max_rpm,
                            int imperial, FeDynoPoint *out, size_t capacity);

/* Map a value between axis bounds into a corresponding output interval. */
int fe_dyno_axis_map(float value, float min, float max,
                     float output_min, float output_max, float *out);

/* Peak torque in curve units and power in kW, with their sampled RPMs. */
int fe_dyno_peaks(const float torque[9], float min_rpm, float max_rpm,
                  FeDynoPeaks *out);
/* Result strings in the selected units, including grouped RPM. */
int fe_dyno_readout(const float torque[9], float min_rpm, float max_rpm, int imperial,
                    char *torque_text, size_t torque_size, char *torque_rpm, size_t torque_rpm_size,
                    char *power_text, size_t power_size, char *power_rpm, size_t power_rpm_size);
/* Dyno controller core. The caller supplies observed vehicle values and
 * applies only the actions whose corresponding *_set flag is nonzero. */
typedef struct {
    int state, target_gear;
    float samples[20], sum, average;
    unsigned count, cursor;
} FeDynoControl;
typedef struct {
    int gear;
    float rpm, speed, max_rpm, override_rpm;
} FeDynoControlInput;
typedef struct {
    int gear_set, gear, throttle_set, brake_set, restore_vehicle;
    float throttle, brake, progress;
} FeDynoControlAction;
/* Starts state 1 and requests gear 2; vehicle/backend setup is external. */
int fe_dyno_control_begin(FeDynoControl *control, FeDynoControlAction *action);
/* Returns 0 for invalid inputs without changing control or action. */
int fe_dyno_control_tick(FeDynoControl *control, const FeDynoControlInput *input,
                         FeDynoControlAction *action);

/* Implementation-1 substep count and duration for a finite nonnegative tick. */
int fe_dyno_substeps(float seconds, int *count, float *step);

/* Engine speed clamp and limiter hysteresis, 0x5aa760. Speed is radians/s. */
int fe_dyno_engine_limit(float speed, float min_rpm, float max_rpm,
                         int *limiter, float *clamped_speed);

/* RPM export for table rows 0-3, 0x5a5956. Speed is radians/s. */
int fe_dyno_rpm_export(float speed, float previous_rpm, float seconds,
                       float inertia, float override_rpm, int row, int shifting,
                       float *out_rpm);
/* Engine +0x8c update, 0x5a11e0; a negative value disables the update. */
int fe_dyno_engine_condition(float *condition, float rpm, float rpm_threshold,
                             float seconds, int gear, float drivetrain_gate);

/* Engine torque at 0x594300. Curves contain 9, 3 and 9 samples respectively;
 * boost is required only when boost_level is nonzero. */
typedef struct {
    const float *primary, *braking, *boost;
    float min_rpm, max_rpm, boost_max_rpm, speed;
    float throttle, coupling, scale, boost_strength, condition;
    int multiplier_flag, limiter, boost_level, gear;
} FeDynoTorqueInput;
int fe_dyno_engine_torque(const FeDynoTorqueInput *input, float *torque);
/* Conditional vehicle factor update at 0x5f6740; pairs are four ordered x/y
 * rows. A failed gate leaves factor untouched; invalid inputs return zero. */
int fe_dyno_catchup_factor(float *factor, int player_record, int record_disabled,
                           int catchup, int vehicle_count, float current_position,
                           float other_position, float route_length, const float pairs[8]);
/* Select the base and engine factors at 0x5a4bfe/0x599170. */
int fe_dyno_vehicle_factor(float regular, float override_factor, int vehicle_flag,
                           int secondary_flag, int use_selected,
                           float *base_factor, float *engine_factor);
/* Engine angular acceleration from torque and drivetrain load, 0x5a1290. */
int fe_dyno_engine_derivative(float torque, float load, float inertia,
                              int clutch_state, float inertia_multiplier, float *out);
/* Apply the engine-side drivetrain transfer at 0x594a30. */
int fe_dyno_drivetrain_transfer(float *load, float *total, int gear,
                                 int active_wheels, float transfer);
/* Wheel-side transfer at 0x594a79; wheel loads are updated transactionally. */
int fe_dyno_drivetrain_distribute(float wheel_load[4], const float wheels[4],
                                  const int contact[4], const int locked[4],
                                  float transfer, float gear_ratio, float front_factor,
                                  float rear_factor, float axle_split, float bias_constant,
                                  int gear, int mode);
/* Apply the gear-2 load correction at 0x5aa8e7, after earlier solver writes. */
int fe_dyno_gear2_load(float *load, float torque, int gear, int mode);
/* Drivetrain angular speed from four wheel speeds, 0x5945f0. */
int fe_dyno_drivetrain_speed(const float wheels[4], float front_factor,
                             float rear_factor, float drive_bias, float gear_ratio,
                             float *out);
/* Average of driven wheels' +0x16c values, 0x5947c0. */
int fe_dyno_driven_metric(const float wheels[4], float drive_bias, float *out);
/* Earlier 0x5aa830 branch: synchronize wheels or add bounded load. */
int fe_dyno_drivetrain_coupling(float *load, float drivetrain_speed, float engine_speed,
                                float stiffness, float torque, float throttle,
                                float driven_metric, int gear, int clutch_state,
                                int active_wheels, int *synchronize);
/* Apply the wheel-speed synchronization action at 0x5a12d0. */
int fe_dyno_drivetrain_sync(float wheels[4], const int contact[4], float vehicle_speed,
                            float drivetrain_speed, float engine_speed, float drive_bias,
                            float gear_ratio, float front_factor, float rear_factor);
/* Candidate transfer in clutch state 3, 0x594da0; wheel_acceleration is the
 * result of 0x594840, supplied by the caller. */
int fe_dyno_solver_transfer(float torque, float load, float engine_inertia,
                            float wheel_acceleration, float drive_bias, float gear_ratio,
                            float front_factor, float rear_factor, float axle_split,
                            float front_inertia, float rear_inertia, float *out);
/* Driven-wheel acceleration at 0x594840, from four wheel torque, state,
 * coefficient and inertia values. */
int fe_dyno_drivetrain_acceleration(const float wheel_torque[4], const float wheel_state[4],
                                    const float wheel_coefficient[4], const float wheel_inertia[4],
                                    float front_factor, float rear_factor, float drive_bias,
                                    float gear_ratio, float *out);
/* Force-vector cap in 0x59d600; the caller supplies the computed surface limit. */
int fe_dyno_wheel_force_cap(float *longitudinal, float *lateral, float wheel_torque,
                            int locked, float limit, float temporary_multiplier);

void fe_dyno_chart_bounds(int imperial, float *torque_max, float *power_max);
/* Twenty-sample RPM window used by the dyno controller. */
typedef struct { float samples[20], sum, average; unsigned count, next; } FeDynoRpmWindow;
void fe_dyno_rpm_reset(FeDynoRpmWindow *window);
float fe_dyno_rpm_push(FeDynoRpmWindow *window, float rpm);
/* Finite-input progress calculation; returns zero if the denominator is invalid. */
float fe_dyno_progress(int state, int vehicle_state, float average_rpm, float max_rpm);
/* UNVERIFIED conversion using another capture's approximately 25.3 Hz rate. */
float fe_dyno_reveal(float seconds, int second_run, int *complete);
#endif

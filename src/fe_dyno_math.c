#include "fe_dyno_math.h"
#include "tune_curve_fit.h"
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

float fe_dyno_slider_step(float display_min, float display_max) {
    return (display_max - display_min) * 0.03333333507180214f;
}
float fe_dyno_slider_move(float value, float step, float input_min, float input_max, int direction) {
    /* Each direction clamps only against its own endpoint
     * (0x4ff59e-0x4ff5c0, 0x4ff5dc-0x4ff5fe). */
    if (!direction) return value;
    value += direction < 0 ? -step : step;
    if (direction < 0 && value < input_min) value = input_min;
    if (direction > 0 && value > input_max) value = input_max;
    return value;
}
int fe_dyno_slider_fill(float value, float input_min, float input_max,
                        float display_min, float display_max, float *left, float *right, float *offset) {
    /* The interval, reciprocal and products stay on the x87 stack until
     * each fraction is stored (0x5273a7-0x5273fd). */
    long double width = (long double)display_max - display_min;
    if (!left || !right || !offset) return 0;
    if (!isfinite(width) || width <= 0) {
        *left = *right = *offset = 0;
        return 0;
    }
    long double reciprocal = 1.0L / width;
    *left = (float)(((long double)value - input_min) * reciprocal);
    *right = (float)(((long double)input_max - value) * reciprocal);
    *offset = (float)(((long double)input_min - display_min) * reciprocal);
    return 1;
}

void fe_dyno_apply_ecu(const float base[9], const uint8_t ecu[9], float out[9]) {
    tune_curve_ecu_fit(base, ecu, out);
}

/* Retail result scans at 0x5b56e0 and 0x5b5810. */
int fe_dyno_peaks(const float torque[9], float min_rpm, float max_rpm,
                  FeDynoPeaks *out) {
    if (!torque || !out || !isfinite(min_rpm) || !isfinite(max_rpm) ||
        min_rpm < 0 || max_rpm <= min_rpm || max_rpm > 100000.0f) return 0;
    for (int i = 0; i < 9; ++i) if (!isfinite(torque[i])) return 0;
    float scale = (float)(8.0L / ((long double)max_rpm - min_rpm));
    FeDynoPeaks peaks = {0};
    for (float rpm = min_rpm; rpm <= max_rpm; rpm += 50.0f) {
        float x = (float)(((long double)rpm - min_rpm) * scale);
        int i = (int)x;
        long double t = i >= 8 ? torque[8] :
            (1.0L - (x - i)) * torque[i] + (long double)(x - i) * torque[i + 1];
        long double power = t * 1000.0f * rpm * 0.00010471203859196976f;
        if (t > peaks.torque) { peaks.torque = (float)t; peaks.torque_rpm = rpm; }
        if (power > peaks.power) { peaks.power = (float)power; peaks.power_rpm = rpm; }
    }
    *out = peaks;
    return 1;
}

/* Clamped affine mapping used for each coordinate at 0x4fe050. */
int fe_dyno_axis_map(float value, float min, float max,
                     float output_min, float output_max, float *out) {
    if (!out || !isfinite(value) || !isfinite(min) || !isfinite(max) ||
        !isfinite(output_min) || !isfinite(output_max) || max <= min) return 0;
    if (value < min) value = min;
    if (value > max) value = max;
    *out = output_min + (value - min) / (max - min) * (output_max - output_min);
    return 1;
}

/* Chart construction: 0x53d317-0x53d42b, 0x53d460-0x53d4d2;
 * interpolation: 0x5764d0-0x576557. Constants: 0x7880bc, 0x79bef8,
 * 0x79befc, 0x79bef0. Input torque is in the executable's curve units. */
size_t fe_dyno_chart_points(const float torque[9], float min_rpm, float max_rpm,
                            int imperial, FeDynoPoint *out, size_t capacity) {
    if (!torque || !out || !isfinite(min_rpm) || !isfinite(max_rpm) ||
        max_rpm <= min_rpm) return 0;
    for (int i = 0; i < 9; ++i) if (!isfinite(torque[i])) return 0;
    /* The interval arithmetic remains extended precision until the step and
     * interpolator scale are stored (0x53d31c-0x53d33b, 0x53d378-0x53d3b6). */
    const float step = (float)(((long double)max_rpm - min_rpm) * 0.032258063554763794f);
    const float scale = (float)(8.0L / ((long double)max_rpm - min_rpm));
    if (!isfinite(step) || step <= 0.0f || !isfinite(scale)) return 0;
    size_t n = 0;
    for (float rpm = min_rpm; rpm <= max_rpm;) {
        if (n == capacity || n == 32) return 0;
        float x = (float)(((long double)rpm - min_rpm) * scale);
        int i = (int)x;
        /* 0x5764d0-0x57654b stores the position but returns the weighted
         * interpolation on the x87 stack. The chart stores metric torque and
         * power before applying the optional unit factors (0x53d3d9-0x53d402,
         * 0x53d477-0x53d4ae). */
        long double fraction = (long double)x - i;
        long double t = i >= 8 ? torque[8] :
            (1.0L - fraction) * torque[i] + fraction * torque[i+1];
        float nm = (float)(t * 1000.0f);
        out[n].rpm = rpm;
        out[n].torque = imperial ? nm * 0.7375621199607849f : nm;
        float kw = (float)(t * 1000.0f * rpm * 0.00010471203859196976f);
        out[n].power = imperial ? (float)(kw * 1.34102209) : kw;
        ++n;
        float next = rpm + step;
        if (next <= rpm) return 0;
        rpm = next;
    }
    return n;
}

void fe_dyno_chart_bounds(int imperial, float *torque_max, float *power_max) {
    if (torque_max) *torque_max = imperial ? 600.0f : 813.49077f;
    if (power_max) *power_max = imperial ? 600.0f : 447.4199232f;
}

int fe_dyno_readout(const float torque[9], float min_rpm, float max_rpm, int imperial,
                    char *tt, size_t ts, char *tr, size_t trs,
                    char *pt, size_t ps, char *pr, size_t prs) {
    FeDynoPeaks p;
    if (!tt || !tr || !pt || !pr || !fe_dyno_peaks(torque,min_rpm,max_rpm,&p)) return 0;
    /* The chart adds 0.5 before converting each peak position to an integer
     * (0x54a6c1-0x54a6d2, 0x54a792-0x54a7a3). RPM is nonnegative here. */
    int a=(int)(p.torque_rpm + 0.5f), b=(int)(p.power_rpm + 0.5f);
    /* 0x54a635-0x54a702 and 0x54a70c-0x54a7d0 select a localized
     * placeholder instead of formatting a non-positive result. Empty pairs
     * signal the caller to resolve language key 0xa4c02484. */
    if (p.torque <= 0) { if (ts) tt[0] = 0; if (trs) tr[0] = 0; }
    else {
        snprintf(tt,ts,imperial ? "%.1f ft-lbs" : "%.1f Nm",
                 p.torque * (imperial ? 737.5621199607849 : 1000.0));
        if (a>=1000) snprintf(tr,trs,"@ %d,%03d rpm",a/1000,a%1000);
        else snprintf(tr,trs,"@ %d rpm",a);
    }
    if (p.power <= 0) { if (ps) pt[0] = 0; if (prs) pr[0] = 0; }
    else {
        snprintf(pt,ps,imperial ? "%.1f bhp" : "%.1f kW",
                 p.power * (imperial ? 1.34102209 : 1.0));
        if (b>=1000) snprintf(pr,prs,"@ %d,%03d rpm",b/1000,b%1000);
        else snprintf(pr,prs,"@ %d rpm",b);
    }
    return 1;
}

/* The controller resets the ring to zero at 0x56d40a-0x56d411.
 * 0x576970-0x5769c1 adds the new sample, subtracts the overwritten
 * sample, divides by the growing count, and wraps at twenty entries. Host
 * binary32 rounding can differ from the executable's x87 intermediates.
 * TODO(0x56e722-0x56e7e6): connect this to the live vehicle updates
 * once their controller state and RPM producer are available. */
void fe_dyno_rpm_reset(FeDynoRpmWindow *window) {
    *window = (FeDynoRpmWindow){0};
}

float fe_dyno_rpm_push(FeDynoRpmWindow *window, float rpm) {
    if (window->count < 20) ++window->count;
    /* The intermediate store at 0x576992 does not pop the x87 register;
     * subtraction at 0x576995 uses the unrounded intermediate. */
    window->sum = (float)((double)window->sum + rpm - window->samples[window->next]);
    window->samples[window->next] = rpm;
    window->average = window->sum / (float)window->count;
    if (++window->next == 20) window->next = 0;
    return window->average;
}

float fe_dyno_progress(int state, int vehicle_state, float average_rpm, float max_rpm) {
    /* 0x56d440-0x56d49e gates state 2 and clamps the RPM average divided
     * by maximum engine RPM minus 200. Exceptional x87 inputs are untraced. */
    if ((state == 2 && vehicle_state != 4) || !isfinite(average_rpm) ||
        !isfinite(max_rpm) || max_rpm <= 200.0f) return 0;
    /* The subtraction and division both stay in x87 registers until the
     * result is stored at 0x56d468; do not round the denominator first. */
    float progress = (float)((long double)average_rpm / ((long double)max_rpm - 200.0L));
    if (progress < 0) return 0;
    if (progress > 1) return 1;
    return progress;
}

float fe_dyno_reveal(float seconds, int second_run, int *complete) {
    /* TODO(0x56d440-0x56d49f, 0x56e789-0x56e7e6): integrate the live
     * vehicle state and 20-sample RPM average used by the progress producer.
     * UNVERIFIED: use the approximately 25.3 Hz measured in another capture.
     * Interpolation between measured marker positions is also an approximation. */
    static const float first[][2]={{0,-.6316f},{41,-.6316f},{43,-.6139f},{44,-.6052f},{45,-.5966f},{60,-.4468f},{100,-.2698f},{140,-.0311f},{180,.2582f},{200,.3548f},{208,.3859f}};
    static const float next[][2]={{0,-.6316f},{38,-.6316f},{41,-.6051f},{100,-.2444f},{140,-.0043f},{180,.2592f},{208,.3833f},{209,.3859f}};
    const float (*a)[2]=second_run?next:first;
    size_t n=second_run?sizeof next/sizeof next[0]:sizeof first/sizeof first[0];
    float f=seconds*25.3f;
    if (complete) *complete=f>=a[n-1][0];
    if (f<=0) return a[0][1];
    for (size_t i=1;i<n;i++) if (f<a[i][0])
        return a[i-1][1]+(a[i][1]-a[i-1][1])*(f-a[i-1][0])/(a[i][0]-a[i-1][0]);
    return a[n-1][1];
}

/* Controller state transitions at 0x56d340 and 0x56e70e. The live vehicle
 * integration, command dispatch and x87 exceptional values are external. */
int fe_dyno_control_begin(FeDynoControl *control, FeDynoControlAction *action) {
    if (!control || !action) return 0;
    memset(control, 0, sizeof *control);
    memset(action, 0, sizeof *action);
    control->state = 1;
    control->target_gear = 2;
    action->gear_set = 1;
    action->gear = 2;
    return 1;
}
static void dyno_control_sample(FeDynoControl *control, float sample) {
    float old = control->samples[control->cursor];
    if (control->count < 20) ++control->count;
    control->sum = (float)((double)control->sum + sample - old);
    control->samples[control->cursor] = sample;
    control->cursor = (control->cursor + 1) % 20;
    control->average = control->sum / control->count;
}
static float dyno_control_progress(const FeDynoControl *control, const FeDynoControlInput *input) {
    /* Use the same extended-precision subtraction and divide as the
     * progress producer (0x56d440-0x56d49e). */
    return fe_dyno_progress(control->state, input->gear, control->average, input->max_rpm);
}
int fe_dyno_control_tick(FeDynoControl *control, const FeDynoControlInput *input,
                         FeDynoControlAction *action) {
    if (!control || !input || !action || control->state < 0 || control->state > 4 ||
        control->count > 20 || control->cursor >= 20 ||
        (control->state == 1 && (control->target_gear < 2 || control->target_gear > 4)) ||
        !isfinite(control->sum) ||
        !isfinite(control->average) || !isfinite(input->rpm) || !isfinite(input->speed) ||
        !isfinite(input->max_rpm) || input->max_rpm <= 200 || !isfinite(input->override_rpm)) return 0;
    FeDynoControl next = *control;
    FeDynoControlAction out = {0};
    float rpm = input->override_rpm != 100.0f ? input->override_rpm : input->rpm;
    if (next.state == 1) {
        out.brake_set = 1;
        if (input->gear == 4) {
            next.state = 2;
        } else if (input->gear != next.target_gear) {
            out.gear_set = out.throttle_set = 1;
            out.gear = next.target_gear;
        } else {
            out.throttle_set = 1;
            out.throttle = 1;
            if (rpm >= 3000.0f) ++next.target_gear;
            dyno_control_sample(&next, 0);
            if (!isfinite(next.sum) || !isfinite(next.average)) return 0;
        }
    } else if (next.state == 2) {
        out.brake_set = out.throttle_set = 1;
        out.throttle = 1;
        dyno_control_sample(&next, rpm);
        if (!isfinite(next.sum) || !isfinite(next.average)) return 0;
        if (dyno_control_progress(&next, input) == 1) {
            out.gear_set = 1;
            out.gear = -1;
            next.state = 3;
        }
    } else if (next.state == 3) {
        out.throttle_set = out.brake_set = 1;
        out.brake = input->gear > 2 ? 1 : 0;
        if (input->speed == 0) next.state = 4;
    } else if (next.state == 4) {
        out.restore_vehicle = 1;
        next.state = 0;
    }
    out.progress = dyno_control_progress(&next, input);
    if (!isfinite(out.progress)) return 0;
    *control = next;
    *action = out;
    return 1;
}

/* 0x5b7344–0x5b736a, approximating the executable's x87 arithmetic. */
int fe_dyno_substeps(float seconds, int *count, float *step) {
    if (!count || !step || !isfinite(seconds) || seconds < 0) return 0;
    double units = (double)seconds / (double)0.0044f;
    if (units >= INT_MAX) return 0;
    int n = (int)units + 1;
    float interval = (float)((double)seconds / (float)n);
    *count = n;
    *step = interval;
    return 1;
}

int fe_dyno_engine_limit(float speed, float min_rpm, float max_rpm,
                         int *limiter, float *clamped_speed) {
    if (!limiter || !clamped_speed || !isfinite(speed) || !isfinite(min_rpm) ||
        !isfinite(max_rpm) || min_rpm < 0 || max_rpm <= min_rpm ||
        (*limiter != 0 && *limiter != 1)) return 0;
    long double lower = (long double)min_rpm * 0.10471966862678528f;
    float upper = (float)((long double)max_rpm * 0.10471966862678528f);
    if (!isfinite((float)lower) || !isfinite(upper)) return 0;
    long double bounded = speed;
    if (bounded < lower) bounded = lower;
    if (bounded > upper) bounded = upper;
    long double rpm = bounded * 9.549304008483887f;
    int next = *limiter;
    if (next) {
        if (rpm < (long double)max_rpm - (long double)0.012500000186264515f * max_rpm)
            next = 0;
    } else if (rpm > (long double)max_rpm - 25.0f) {
        next = 1;
    }
    *limiter = next;
    *clamped_speed = (float)bounded;
    return 1;
}

int fe_dyno_rpm_export(float speed, float previous_rpm, float seconds,
                       float inertia, float override_rpm, int row, int shifting,
                       float *out_rpm) {
    if (!out_rpm || !isfinite(speed) || !isfinite(previous_rpm) ||
        !isfinite(seconds) || seconds < 0 || !isfinite(inertia) || inertia <= 0 ||
        !isfinite(override_rpm) || row < 0 || row > 3 ||
        (shifting != 0 && shifting != 1)) return 0;
    float prior = override_rpm != 100.0f ? override_rpm : previous_rpm;
    float limit = (float)(-(long double)(shifting ? 15.0f : 2.5f) / inertia);
    if (!isfinite(limit)) return 0;
    long double candidate = (long double)speed * 9.549304008483887f;
    if (seconds > 0 && (candidate - prior) / seconds < limit) {
        float bounded = (float)((long double)prior + (long double)limit * seconds);
        if (!isfinite(bounded)) return 0;
        if (bounded > candidate) candidate = bounded;
    }
    long double result = candidate * 0.550000011920929f +
                         (long double)prior * 0.44999998807907104f;
    if (!isfinite(result) || result > FLT_MAX || result < -FLT_MAX) return 0;
    *out_rpm = (float)result;
    return 1;
}

int fe_dyno_engine_condition(float *condition, float rpm, float rpm_threshold,
                             float seconds, int gear, float drivetrain_gate) {
    if (!condition || !isfinite(*condition) || !isfinite(rpm) ||
        !isfinite(rpm_threshold) || !isfinite(seconds) || seconds < 0 ||
        !isfinite(drivetrain_gate)) return 0;
    if (*condition < 0 || *condition >= 2.0f || (gear == 2 && drivetrain_gate > 0))
        return 1;
    long double next = (long double)*condition +
        (long double)(rpm > rpm_threshold ? 0.44999998807907104f : -0.10000000149011612f) * seconds;
    if (next < 0) next = 0;
    *condition = next >= 1.2000000476837158f ? 2.0f : (float)next;
    return 1;
}

/* Interpolator 0x5764d0, with host approximations of its x87 intermediates. */
static int dyno_curve_sample(const float *values, int count, float min, float max,
                             float rpm, long double *out) {
    if (!values || !isfinite(min) || !isfinite(max) || max <= min) return 0;
    for (int i = 0; i < count; ++i) if (!isfinite(values[i])) return 0;
    float scale = (float)((long double)(count - 1) / ((long double)max - min));
    float x = (float)(((long double)rpm - min) * scale);
    if (!isfinite(scale) || !isfinite(x)) return 0;
    if (x <= 0) *out = values[0];
    else if (x >= count - 1) *out = values[count - 1];
    else {
        int i = (int)x;
        long double t = (long double)x - i;
        *out = (1 - t) * values[i] + t * values[i + 1];
    }
    return 1;
}
static int dyno_float_store(long double value, float *out) {
    if (!isfinite(value) || value > FLT_MAX || value < -FLT_MAX) return 0;
    *out = (float)value;
    return 1;
}

int fe_dyno_engine_torque(const FeDynoTorqueInput *input, float *torque) {
    static const float boost_multiplier[4] = {0, 1, 1.399999976158142f, 1.7000000476837158f};
    if (!input || !torque || !isfinite(input->speed) || !isfinite(input->throttle) ||
        !isfinite(input->coupling) || !isfinite(input->scale) ||
        !isfinite(input->boost_strength) || !isfinite(input->condition) ||
        input->boost_level < 0 || input->boost_level > 3 ||
        (input->limiter != 0 && input->limiter != 1)) return 0;
    float rpm;
    if (!dyno_float_store((long double)input->speed * 9.549304008483887f, &rpm)) return 0;
    long double primary, braking;
    if (!dyno_curve_sample(input->primary, 9, input->min_rpm, input->max_rpm, rpm, &primary) ||
        !dyno_curve_sample(input->braking, 3, input->min_rpm, input->max_rpm, rpm, &braking)) return 0;
    long double pedal = input->limiter ? 0 : (long double)input->throttle * input->coupling;
    primary *= input->scale;
    if (input->multiplier_flag) primary *= 1.0499999523162842f;
    float accumulated;
    if (!dyno_float_store(primary * pedal, &accumulated)) return 0;
    if (input->boost_level) {
        long double boost;
        if (!dyno_curve_sample(input->boost, 9, input->min_rpm, input->boost_max_rpm, rpm, &boost) ||
            !dyno_float_store((long double)accumulated + boost * input->boost_strength *
                              boost_multiplier[input->boost_level] * pedal, &accumulated)) return 0;
    }
    if (input->condition > 0.6000000238418579f) {
        long double level = input->condition > 1 ? 1 : input->condition;
        long double factor = 1 - (level - 0.6000000238418579f) /
            (1 - (long double)0.6000000238418579f) * 0.75f;
        if (!dyno_float_store(accumulated * factor, &accumulated)) return 0;
    }
    long double result = accumulated - braking * (1 - pedal) * (input->limiter ? 2 : 1);
    if (result < 0 && !input->limiter)
        result *= input->gear == 1 ? 0.6499999761581421f : 0.8500000238418579f;
    return dyno_float_store(result, torque);
}

int fe_dyno_catchup_factor(float *factor, int player_record, int record_disabled,
                           int catchup, int vehicle_count, float current_position,
                           float other_position, float route_length, const float pairs[8]) {
    if (!factor) return 0;
    if (player_record != 1 || record_disabled || !catchup || vehicle_count != 2) return 1;
    if (!pairs || !isfinite(current_position) || !isfinite(other_position) ||
        !isfinite(route_length)) return 0;
    for (int i = 0; i < 4; ++i) {
        if (!isfinite(pairs[i * 2]) || !isfinite(pairs[i * 2 + 1]) ||
            (i && pairs[i * 2] < pairs[(i - 1) * 2])) return 0;
    }
    float distance;
    if (!dyno_float_store((long double)current_position * route_length -
                          (long double)other_position * route_length, &distance)) return 0;
    if (distance <= pairs[0]) { *factor = pairs[1]; return 1; }
    if (distance >= pairs[6]) { *factor = pairs[7]; return 1; }
    for (int i = 0; i < 3; ++i) {
        float x0 = pairs[i * 2], x1 = pairs[i * 2 + 2];
        if (distance < x0 || distance > x1) continue;
        long double delta = (long double)pairs[i * 2 + 3] - pairs[i * 2 + 1];
        long double span = (long double)x1 - x0;
        long double t = fabsl(span) > 9.999999974752427e-7f ?
            ((long double)distance - x0) / span : 0.5L;
        return dyno_float_store(pairs[i * 2 + 1] + delta * t, factor);
    }
    return 0;
}

int fe_dyno_vehicle_factor(float regular, float override_factor, int vehicle_flag,
                           int secondary_flag, int use_selected,
                           float *base_factor, float *engine_factor) {
    if (!base_factor || !engine_factor || base_factor == engine_factor ||
        !isfinite(regular) || !isfinite(override_factor)) return 0;
    float base = use_selected ? (override_factor != 0 && !vehicle_flag ? override_factor : regular) : 1;
    float engine = base;
    if (vehicle_flag && secondary_flag &&
        !dyno_float_store((long double)base * 0.4000000059604645f, &engine)) return 0;
    *base_factor = base;
    *engine_factor = engine;
    return 1;
}

int fe_dyno_engine_derivative(float torque, float load, float inertia,
                              int clutch_state, float inertia_multiplier, float *out) {
    if (!out || !isfinite(torque) || !isfinite(load) || !isfinite(inertia) ||
        inertia <= 0 || !isfinite(inertia_multiplier) || inertia_multiplier <= 0 ||
        clutch_state < 0 || clutch_state > 3) return 0;
    long double denominator = inertia;
    if (clutch_state == 0 || clutch_state == 2) denominator *= inertia_multiplier;
    return dyno_float_store(((long double)torque + load) / denominator, out);
}

int fe_dyno_drivetrain_transfer(float *load, float *total, int gear,
                                 int active_wheels, float transfer) {
    if (!load || !total || load == total || !isfinite(*load) || !isfinite(*total) ||
        !isfinite(transfer) || active_wheels < 0 || active_wheels > 4) return 0;
    if (gear == 1) return 1;
    float next_load, next_total;
    int wheels = active_wheels > 1 ? active_wheels : 1;
    if (!dyno_float_store((long double)*total + transfer, &next_total) ||
        !dyno_float_store((long double)*load - (long double)wheels * 0.25f * transfer,
                          &next_load)) return 0;
    *load = next_load;
    *total = next_total;
    return 1;
}

static long double dyno_axle_share(float first, float second, int both_contact,
                                   float bias_constant, int mode, int first_share) {
    long double threshold = both_contact ? bias_constant : 0.5f;
    if (mode == 1) return 1 - threshold;
    if (mode == 2) return threshold;
    long double sum = (long double)first + second;
    if (fabsl(sum) <= 0.000009999999747378752f) return 0.5f;
    long double share = (first_share ? first : second) / sum;
    if (share < threshold) return 1 - (long double)bias_constant * 0.5f;
    if (share > 1 - threshold) return (long double)bias_constant * 0.5f;
    return share;
}

int fe_dyno_drivetrain_distribute(float wheel_load[4], const float wheels[4],
                                  const int contact[4], const int locked[4],
                                  float transfer, float gear_ratio, float front_factor,
                                  float rear_factor, float axle_split, float bias_constant,
                                  int gear, int mode) {
    if (!wheel_load || !wheels || !contact || !locked || !isfinite(transfer) ||
        !isfinite(gear_ratio) || !isfinite(front_factor) || !isfinite(rear_factor) ||
        !isfinite(axle_split) || axle_split < 0 || axle_split > 1 ||
        !isfinite(bias_constant) || bias_constant < 0 || bias_constant > 1) return 0;
    for (int i=0; i<4; ++i) if (!isfinite(wheel_load[i]) || !isfinite(wheels[i])) return 0;
    if (gear == 1) return 1;
    long double base = (long double)transfer * gear_ratio;
    float front;
    if (!dyno_float_store(base * (1 - (long double)axle_split) * front_factor, &front)) return 0;
    long double rear = base * rear_factor * axle_split;
    long double f = dyno_axle_share(wheels[0], wheels[1], contact[0] && contact[1], bias_constant, mode, 0);
    long double r = dyno_axle_share(wheels[2], wheels[3], contact[2] && contact[3], bias_constant, mode, 1);
    long double additions[4] = {(1-f)*front, f*front, r*rear, (1-r)*rear};
    float next[4];
    for (int i=0; i<4; ++i) {
        next[i] = wheel_load[i];
        if (!locked[i] && !dyno_float_store((long double)wheel_load[i] + additions[i], &next[i])) return 0;
    }
    memcpy(wheel_load, next, sizeof next);
    return 1;
}

int fe_dyno_gear2_load(float *load, float torque, int gear, int mode) {
    static const float x[5] = {-10.0f, -7.5f, -3.5f, -0.3f, -0.05f};
    static const float y[5] = {1.0f, 0.9599999785423279f, 0.925000011920929f, 0.875f, 0};
    static const float multiplier[5] = {0, -0.20000000298023224f, -0.4000000059604645f,
                                         -0.699999988079071f, 0};
    if (!load || !isfinite(*load) || !isfinite(torque) || mode < 0 || mode > 4) return 0;
    if (gear != 2 || *load >= torque) return 1;
    float combined;
    if (!dyno_float_store((long double)*load + torque, &combined)) return 0;
    if (combined >= 0) return 1;
    float sample;
    if (combined <= x[0]) sample = y[0];
    else if (combined >= x[4]) sample = y[4];
    else {
        int i = 0;
        while (combined >= x[i + 1]) ++i;
        float t = (float)(((long double)combined - x[i]) / ((long double)x[i + 1] - x[i]));
        if (!dyno_float_store((1 - (long double)t) * y[i] + (long double)t * y[i + 1], &sample)) return 0;
    }
    return dyno_float_store((long double)*load + (long double)sample * multiplier[mode] * combined, load);
}

int fe_dyno_drivetrain_speed(const float wheels[4], float front_factor,
                             float rear_factor, float drive_bias, float gear_ratio,
                             float *out) {
    if (!wheels || !out || !isfinite(front_factor) || !isfinite(rear_factor) ||
        !isfinite(drive_bias) || !isfinite(gear_ratio)) return 0;
    for (int i=0; i<4; ++i) if (!isfinite(wheels[i])) return 0;
    long double speed = 0;
    if (drive_bias >= 0.0010000000474974513f)
        speed = ((long double)wheels[2] + wheels[3]) * 0.5f * rear_factor;
    if (drive_bias <= 0.9990000128746033f) {
        speed += ((long double)wheels[0] + wheels[1]) * 0.5f * front_factor;
        if (drive_bias >= 0.0010000000474974513f) speed *= 0.5f;
    }
    return dyno_float_store(speed * gear_ratio, out);
}

int fe_dyno_driven_metric(const float wheels[4], float drive_bias, float *out) {
    if (!wheels || !out || !isfinite(drive_bias)) return 0;
    for (int i=0; i<4; ++i) if (!isfinite(wheels[i])) return 0;
    long double sum = 0;
    int count = 0;
    if (drive_bias >= 0.0010000000474974513f) {
        sum += (long double)wheels[2] + wheels[3]; count += 2;
    }
    if (drive_bias <= 0.9990000128746033f) {
        sum += (long double)wheels[0] + wheels[1]; count += 2;
    }
    return dyno_float_store(sum / count, out);
}

int fe_dyno_drivetrain_coupling(float *load, float drivetrain_speed, float engine_speed,
                                float stiffness, float torque, float throttle,
                                float driven_metric, int gear, int clutch_state,
                                int active_wheels, int *synchronize) {
    if (!load || !synchronize || !isfinite(*load) || !isfinite(drivetrain_speed) ||
        !isfinite(engine_speed) || !isfinite(stiffness) || !isfinite(torque) ||
        !isfinite(throttle) || !isfinite(driven_metric) || clutch_state < 0 ||
        clutch_state > 3 || active_wheels < 0 || active_wheels > 4) return 0;
    int sync = 0;
    float next = *load;
    if (gear != 1 && clutch_state == 3 && active_wheels > 0) {
        if (throttle > 0.20000000298023224f && driven_metric > 0.10000000149011612f) {
            sync = 1;
        } else {
            float delta, transfer;
            if (!dyno_float_store((long double)drivetrain_speed - engine_speed, &delta) ||
                !dyno_float_store((long double)delta * stiffness, &transfer)) return 0;
            float limit = fabsf(torque);
            if (transfer < -limit) transfer = -limit;
            if (transfer > limit) transfer = limit;
            if (!dyno_float_store((long double)*load + transfer, &next)) return 0;
        }
    }
    *load = next;
    *synchronize = sync;
    return 1;
}

int fe_dyno_drivetrain_sync(float wheels[4], const int contact[4], float vehicle_speed,
                            float drivetrain_speed, float engine_speed, float drive_bias,
                            float gear_ratio, float front_factor, float rear_factor) {
    if (!wheels || !contact || !isfinite(vehicle_speed) || !isfinite(drivetrain_speed) ||
        !isfinite(engine_speed) || !isfinite(drive_bias) || !isfinite(gear_ratio) ||
        !isfinite(front_factor) || !isfinite(rear_factor)) return 0;
    for (int i=0; i<4; ++i) if (!isfinite(wheels[i])) return 0;
    float next[4];
    memcpy(next, wheels, sizeof next);
    long double delta = (long double)engine_speed - drivetrain_speed;
    int slow = (long double)vehicle_speed * 2.236999988555908f < 40.0f;
    for (int axle=0; axle<2; ++axle) {
        if ((axle == 0 && drive_bias > 0.9990000128746033f) ||
            (axle == 1 && drive_bias < 0.0010000000474974513f)) continue;
        int i = axle * 2;
        long double denominator = (long double)gear_ratio * (axle ? rear_factor : front_factor);
        if (denominator == 0) return 0;
        long double correction = delta / denominator;
        long double left = wheels[i], right = wheels[i + 1];
        if (slow || (!contact[i] && !contact[i + 1])) left = right = (left + right) * 0.5f;
        if (!dyno_float_store(left + correction, &next[i]) ||
            !dyno_float_store(right + correction, &next[i + 1])) return 0;
    }
    memcpy(wheels, next, sizeof next);
    return 1;
}

int fe_dyno_solver_transfer(float torque, float load, float engine_inertia,
                            float wheel_acceleration, float drive_bias, float gear_ratio,
                            float front_factor, float rear_factor, float axle_split,
                            float front_inertia, float rear_inertia, float *out) {
    if (!out || !isfinite(torque) || !isfinite(load) || !isfinite(engine_inertia) ||
        engine_inertia <= 0 || !isfinite(wheel_acceleration) || !isfinite(drive_bias) ||
        !isfinite(gear_ratio) || !isfinite(front_factor) || !isfinite(rear_factor) ||
        !isfinite(axle_split) || axle_split < 0 || axle_split > 1 ||
        !isfinite(front_inertia) || front_inertia <= 0 ||
        !isfinite(rear_inertia) || rear_inertia <= 0) return 0;
    float engine_acceleration;
    if (!dyno_float_store(((long double)torque + load) / engine_inertia,
                          &engine_acceleration)) return 0;
    long double denominator = 1.0L / engine_inertia;
    if (drive_bias <= 0.9990000128746033f) {
        long double ratio = (long double)gear_ratio * front_factor;
        denominator += ratio * ratio * (1 - (long double)axle_split) / front_inertia * 0.5f;
    }
    if (drive_bias >= 0.0010000000474974513f) {
        long double ratio = (long double)gear_ratio * rear_factor;
        denominator += ratio * ratio * axle_split / rear_inertia * 0.5f;
    }
    if (!isfinite(denominator) || denominator <= 0) return 0;
    return dyno_float_store(((long double)engine_acceleration - wheel_acceleration) / denominator, out);
}

int fe_dyno_drivetrain_acceleration(const float wheel_torque[4], const float wheel_state[4],
                                    const float wheel_coefficient[4], const float wheel_inertia[4],
                                    float front_factor, float rear_factor, float drive_bias,
                                    float gear_ratio, float *out) {
    if (!wheel_torque || !wheel_state || !wheel_coefficient || !wheel_inertia || !out ||
        !isfinite(front_factor) || !isfinite(rear_factor) || !isfinite(drive_bias) ||
        !isfinite(gear_ratio)) return 0;
    long double wheel[4];
    for (int i=0; i<4; ++i) {
        if (!isfinite(wheel_torque[i]) || !isfinite(wheel_state[i]) ||
            !isfinite(wheel_coefficient[i]) || !isfinite(wheel_inertia[i]) ||
            wheel_inertia[i] <= 0) return 0;
        wheel[i] = ((long double)wheel_torque[i] -
                    (long double)wheel_coefficient[i] * wheel_state[i]) / wheel_inertia[i];
    }
    long double acceleration = 0;
    if (drive_bias >= 0.0010000000474974513f)
        acceleration = (wheel[2] + wheel[3]) * 0.5f * rear_factor;
    if (drive_bias <= 0.9990000128746033f) {
        acceleration += (wheel[0] + wheel[1]) * 0.5f * front_factor;
        if (drive_bias >= 0.0010000000474974513f) acceleration *= 0.5f;
    }
    return dyno_float_store(acceleration * gear_ratio, out);
}

int fe_dyno_wheel_force_cap(float *longitudinal, float *lateral, float wheel_torque,
                            int locked, float limit, float temporary_multiplier) {
    if (!longitudinal || !lateral || longitudinal == lateral || !isfinite(*longitudinal) ||
        !isfinite(*lateral) || !isfinite(wheel_torque) || !isfinite(limit) || limit < 0 ||
        !isfinite(temporary_multiplier) || temporary_multiplier <= 0) return 0;
    float x = *longitudinal, y = *lateral;
    int scaled = wheel_torque > 0 && !locked;
    if (scaled && !dyno_float_store((long double)x * temporary_multiplier, &x)) return 0;
    float magnitude;
    if (!dyno_float_store(sqrtl((long double)x * x + (long double)y * y), &magnitude)) return 0;
    if (magnitude > limit && magnitude > 0.0010000000474974513f) {
        long double ratio = (long double)limit / magnitude;
        if (!dyno_float_store((long double)x * ratio, &x) ||
            !dyno_float_store((long double)y * ratio, &y)) return 0;
    } else if (scaled && !dyno_float_store((long double)x / temporary_multiplier, &x)) return 0;
    *longitudinal = x;
    *lateral = y;
    return 1;
}

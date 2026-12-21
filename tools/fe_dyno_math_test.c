#include "../src/fe_dyno_math.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static int near(float a, float b) { return fabsf(a-b) < 0.01f; }
/* cap-dyno.trace frame 2070: submitted line endpoints, rounded to 1e-4.
 * The nine inputs are a least-squares fit to the captured torque line; this
 * checks chart interpolation and power conversion, not vehicle composition. */
static void capture_runs(void) {
    static const float lbft[9] = {85.362306f,110.981783f,128.057567f,145.122870f,
        163.907598f,153.668380f,145.142827f,134.887601f,115.236221f};
    static const float cx[32] = {-.6316f,-.5988f,-.5660f,-.5332f,-.5003f,-.4675f,-.4347f,-.4019f,
        -.3690f,-.3362f,-.3034f,-.2706f,-.2377f,-.2049f,-.1721f,-.1393f,
        -.1064f,-.0736f,-.0408f,-.0080f,.0249f,.0577f,.0905f,.1233f,
        .1562f,.1890f,.2218f,.2546f,.2875f,.3203f,.3531f,.3859f};
    static const float ty[32] = {-.4192f,-.4049f,-.3906f,-.3762f,-.3625f,-.3530f,-.3434f,-.3339f,
        -.3243f,-.3148f,-.3052f,-.2957f,-.2858f,-.2753f,-.2648f,-.2543f,
        -.2519f,-.2576f,-.2633f,-.2691f,-.2742f,-.2790f,-.2837f,-.2885f,
        -.2940f,-.2997f,-.3055f,-.3112f,-.3215f,-.3325f,-.3435f,-.3545f};
    static const float py[32] = {-.5760f,-.5656f,-.5541f,-.5413f,-.5276f,-.5142f,-.5001f,-.4851f,
        -.4694f,-.4529f,-.4356f,-.4176f,-.3985f,-.3781f,-.3570f,-.3349f,
        -.3186f,-.3090f,-.2998f,-.2911f,-.2824f,-.2736f,-.2653f,-.2574f,
        -.2506f,-.2446f,-.2391f,-.2341f,-.2355f,-.2386f,-.2427f,-.2476f};
    /* Frame 2520: the opaque lines are run 2; the faded lines repeat run 1. */
    static const float lbft2[9] = {107.372182f,116.380889f,133.441332f,139.562171f,
        158.247247f,148.310584f,139.888277f,129.234563f,109.980351f};
    static const float ty2[32] = {-.3715f,-.3665f,-.3615f,-.3564f,-.3508f,-.3413f,-.3317f,-.3222f,
        -.3142f,-.3108f,-.3073f,-.3039f,-.2979f,-.2874f,-.2770f,-.2665f,
        -.2641f,-.2696f,-.2752f,-.2807f,-.2858f,-.2905f,-.2952f,-.2999f,
        -.3055f,-.3115f,-.3175f,-.3234f,-.3336f,-.3443f,-.3551f,-.3659f};
    static const float py2[32] = {-.5687f,-.5582f,-.5472f,-.5358f,-.5239f,-.5100f,-.4954f,-.4800f,
        -.4645f,-.4508f,-.4368f,-.4226f,-.4063f,-.3865f,-.3659f,-.3443f,
        -.3285f,-.3192f,-.3104f,-.3021f,-.2936f,-.2853f,-.2774f,-.2699f,
        -.2638f,-.2585f,-.2538f,-.2495f,-.2512f,-.2546f,-.2588f,-.2639f};
    float curve[9]; FeDynoPoint points[32];
    for (int i=0; i<9; i++) curve[i]=lbft[i]/737.5621199607849f;
    char tt[64], tr[64], pt[64], pr[64];
    assert(fe_dyno_readout(curve,800,7500,1,tt,sizeof tt,tr,sizeof tr,pt,sizeof pt,pr,sizeof pr));
    assert(!strcmp(tt,"163.9 ft-lbs") && !strcmp(tr,"@ 4,150 rpm"));
    assert(!strcmp(pt,"171.0 bhp") && !strcmp(pr,"@ 6,650 rpm"));
    assert(fe_dyno_chart_points(curve,800,7500,1,points,32)==32);
    for (int i=0; i<32; i++) {
        float x=-.753125f+1.51875f*points[i].rpm/10000;
        assert(fabsf(x-cx[i])<.00012f);
        float y=-.6041666667f+1.3f*points[i].torque/600;
        float power_y=-.6041666667f+1.3f*points[i].power/600;
        assert(fabsf(y-ty[i])<.00012f);
        assert(fabsf(power_y-py[i])<.00012f);
    }
    uint8_t ecu[9] = {200,100,100,100,100,100,100,100,100};
    fe_dyno_apply_ecu(curve, ecu, curve);
    for (int i=0; i<9; i++) assert(fabsf(curve[i]*737.5621199607849f-lbft2[i]) < .001f);
    assert(fe_dyno_readout(curve,800,7500,1,tt,sizeof tt,tr,sizeof tr,pt,sizeof pt,pr,sizeof pr));
    assert(!strcmp(tt,"158.2 ft-lbs") && !strcmp(tr,"@ 4,150 rpm"));
    assert(!strcmp(pt,"163.8 bhp") && !strcmp(pr,"@ 6,650 rpm"));
    assert(fe_dyno_chart_points(curve,800,7500,1,points,32)==32);
    for (int i=0; i<32; i++) {
        float x=-.753125f+1.51875f*points[i].rpm/10000;
        float y=-.6041666667f+1.3f*points[i].torque/600;
        float power_y=-.6041666667f+1.3f*points[i].power/600;
        assert(fabsf(x-cx[i])<.00012f);
        assert(fabsf(y-ty2[i])<.00012f);
        assert(fabsf(power_y-py2[i])<.00016f);
    }
}
static void control_run(void) {
    FeDynoControl control;
    FeDynoControlAction action;
    FeDynoControlInput input = {1, 2999, 1, 7200, 100};
    assert(fe_dyno_control_begin(&control, &action));
    assert(control.state == 1 && control.target_gear == 2 && action.gear_set && action.gear == 2);
    assert(fe_dyno_control_tick(&control, &input, &action));
    assert(action.brake_set && action.brake == 0 && action.gear_set && action.gear == 2 &&
           action.throttle_set && action.throttle == 0 && control.count == 0);
    input.gear = 2;
    assert(fe_dyno_control_tick(&control, &input, &action));
    assert(action.throttle == 1 && control.target_gear == 2 && control.count == 1);
    input.rpm = 3000;
    assert(fe_dyno_control_tick(&control, &input, &action));
    assert(control.target_gear == 3 && control.count == 2);
    assert(fe_dyno_control_tick(&control, &input, &action));
    assert(action.gear_set && action.gear == 3 && action.throttle == 0 && control.count == 2);
    input.gear = 3;
    assert(fe_dyno_control_tick(&control, &input, &action));
    assert(control.target_gear == 4 && control.count == 3);
    input.gear = 4;
    assert(fe_dyno_control_tick(&control, &input, &action));
    assert(control.state == 2 && control.count == 3);
    input.rpm = 7000;
    for (int i = 0; i < 19; ++i) {
        assert(fe_dyno_control_tick(&control, &input, &action));
        assert(control.state == 2 && action.progress < 1 && !action.gear_set);
    }
    assert(fe_dyno_control_tick(&control, &input, &action));
    assert(control.state == 3 && action.progress == 1 && action.gear_set && action.gear == -1);
    assert(fe_dyno_control_tick(&control, &input, &action));
    assert(control.state == 3 && action.brake_set && action.brake == 1 && action.throttle == 0);
    input.gear = 2; input.speed = 0;
    assert(fe_dyno_control_tick(&control, &input, &action));
    assert(control.state == 4 && action.brake == 0 && !action.restore_vehicle);
    assert(fe_dyno_control_tick(&control, &input, &action));
    assert(control.state == 0 && action.restore_vehicle);

    assert(fe_dyno_control_begin(&control, &action));
    control.state = 2;
    input.gear = 4; input.rpm = 7000; input.override_rpm = 50;
    assert(fe_dyno_control_tick(&control, &input, &action));
    assert(control.state == 2 && near(control.average, 50) && action.progress < 0.01f);
    input.gear = 3;
    assert(fe_dyno_control_tick(&control, &input, &action) && action.progress == 0);
    /* Controller presentation must use the same progress calculation even
     * on finite inputs where rounding the denominator changes the result. */
    control.state = 0; control.average = 412479968.0f;
    input.max_rpm = 6294630912.0f;
    assert(fe_dyno_control_tick(&control, &input, &action));
    assert(action.progress == fe_dyno_progress(0, input.gear, control.average, input.max_rpm));
    FeDynoControl before = control;
    FeDynoControlAction prior = action;
    input.max_rpm = 200;
    assert(!fe_dyno_control_tick(&control, &input, &action));
    assert(memcmp(&control, &before, sizeof control) == 0 && memcmp(&action, &prior, sizeof action) == 0);
}

int main(void) {
    control_run();
    capture_runs();
    float step = fe_dyno_slider_step(-3, 9), v = 0, left, right, offset;
    assert(fabsf(step - 0.4f) < 0.00001f);
    for (int i = 0; i < 3; ++i) v = fe_dyno_slider_move(v, step, -1, 2, 1);
    assert(fabsf(v - 1.2f) < 0.00001f);
    assert(fe_dyno_slider_move(0.5f, step, -1, 2, 0) == 0.5f);
    assert(fe_dyno_slider_move(1.9f, step, -1, 2, 1) == 2);
    assert(fe_dyno_slider_move(-0.9f, step, -1, 2, -1) == -1);
    /* A value outside the opposite endpoint moves back one step at a time. */
    assert(fe_dyno_slider_move(4.0f, 0.5f, -1, 2, -1) == 3.5f);
    assert(fe_dyno_slider_move(-3.0f, 0.5f, -1, 2, 1) == -2.5f);
    assert(fe_dyno_slider_fill(0, -1, 2, -3, 9, &left, &right, &offset));
    /* A subtraction rounded before division gives 0x1.5bf3f4p-1 here;
     * the executable keeps both subtractions in extended precision. */
    assert(fe_dyno_slider_fill(251.44061279296875f, -868.9422607421875f,
                               300.0f, -973.6640014648438f, 674.9381713867188f,
                               &left, &right, &offset));
    assert(left == 0x1.5bf3f6p-1f);
    assert(fe_dyno_slider_fill(0, -1, 2, -3, 9, &left, &right, &offset));
    assert(fabsf(left - 1.0f/12) < 0.00001f && fabsf(right - 2.0f/12) < 0.00001f && fabsf(offset - 2.0f/12) < 0.00001f);
    assert(fe_dyno_slider_fill(2, -1, 2, -3, 9, &left, &right, &offset) && right == 0 && left == .25f);
    assert(!fe_dyno_slider_fill(0, -1, 2, 1, 1, &left, &right, &offset));
    assert(left == 0 && right == 0 && offset == 0);
    left = right = offset = 1;
    assert(!fe_dyno_slider_fill(0, -1, 2, 0, NAN, &left, &right, &offset));
    assert(left == 0 && right == 0 && offset == 0);
    float mapped;
    assert(fe_dyno_axis_map(5000,0,10000,-1,1,&mapped) && near(mapped,0));
    assert(fe_dyno_axis_map(-1,0,600,1,-1,&mapped) && near(mapped,1));
    assert(fe_dyno_axis_map(900,0,600,1,-1,&mapped) && near(mapped,-1));
    assert(fe_dyno_axis_map(150,0,600,1,-1,&mapped) && near(mapped,0.5f));
    assert(!fe_dyno_axis_map(1,0,0,0,1,&mapped));
    const float flat[9] = {0.2f,0.2f,0.2f,0.2f,0.2f,0.2f,0.2f,0.2f,0.2f};
    char tt[64], tr[64], pt[64], pr[64];
    float torque_max, power_max;
    fe_dyno_chart_bounds(0, &torque_max, &power_max);
    assert(near(torque_max,813.49077f) && near(power_max,447.4199232f));
    { /* Non-positive results use the placeholder, without RPM text. */
        float zero[9] = {0};
        assert(fe_dyno_readout(zero,1000,4100,0,tt,sizeof tt,tr,sizeof tr,pt,sizeof pt,pr,sizeof pr));
        assert(!tt[0] && !tr[0] && !pt[0] && !pr[0]);
    }
    assert(fe_dyno_readout(flat,1000,4100,0,tt,sizeof tt,tr,sizeof tr,pt,sizeof pt,pr,sizeof pr));
    assert(!strcmp(tt,"200.0 Nm") && !strcmp(tr,"@ 1,000 rpm"));
    assert(!strcmp(pt,"85.9 kW") && !strcmp(pr,"@ 4,100 rpm"));
    assert(fe_dyno_readout(flat,1000.6f,4100.6f,0,tt,sizeof tt,tr,sizeof tr,pt,sizeof pt,pr,sizeof pr));
    assert(!strcmp(tr,"@ 1,001 rpm") && !strcmp(pr,"@ 4,101 rpm"));
    fe_dyno_chart_bounds(1, &torque_max, &power_max);
    assert(torque_max == 600 && power_max == 600);
    const float ramp[9] = {0,0.1f,0.2f,0.3f,0.4f,0.5f,0.6f,0.7f,0.8f};
    FeDynoPeaks peaks;
    assert(fe_dyno_peaks(flat,1000,4100,&peaks));
    assert(near(peaks.torque,0.2f) && peaks.torque_rpm == 1000);
    assert(near(peaks.power,85.864f) && peaks.power_rpm == 4100);
    assert(fe_dyno_peaks(ramp,1000,4075,&peaks));
    assert(peaks.torque_rpm == 4050 && peaks.power_rpm == 4050);
    assert(!fe_dyno_peaks(flat,1000,1000,&peaks));
    FeDynoPoint p[33], q[33];
    size_t n=fe_dyno_chart_points(flat,1000,4100,0,p,33);
    assert(n==32 && near(p[0].rpm,1000) && near(p[31].rpm,4100));
    assert(near(p[0].torque,200) && near(p[0].power,20.9424077f));
    assert(fe_dyno_chart_points(flat,1000,4100,1,q,33)==n);
    assert(near(q[0].torque,147.51242f) && near(q[0].power,28.0843f));
    for (size_t i=0; i<n; ++i) {
        assert(fabsf(p[i].torque/813.49077f-q[i].torque/600.0f)<0.00001f);
        assert(fabsf(p[i].power/447.4199232f-q[i].power/600.0f)<0.00001f);
    }
    assert(fe_dyno_chart_points(ramp,1000,4100,0,p,33)==32);
    assert(near(p[0].torque,0) && near(p[15].torque, 800.0f*15.0f/31.0f) && near(p[31].torque,800));
    /* Position is rounded to binary32, but the interpolated torque remains
     * extended until each metric series is stored (0x5764d8-0x57654b,
     * 0x53d3d9-0x53d3e7, 0x53d477-0x53d48e). */
    float x = (float)(((long double)p[13].rpm - 1000) * (float)(8.0L / 3100));
    int index = (int)x;
    long double part = (long double)x - index;
    long double sample = (1 - part) * ramp[index] + part * ramp[index + 1];
    assert(p[13].torque == (float)(sample * 1000.0f));
    assert(p[13].power == (float)(sample * 1000.0f * p[13].rpm * 0.00010471203859196976f));
    assert(fe_dyno_chart_points(flat,1000,8000,0,p,33)==31);
    assert(fe_dyno_chart_points(flat,1000,1000,0,p,33)==0);
    assert(fe_dyno_chart_points(flat,1000,4100,0,p,1)==0);
    FeDynoRpmWindow window;
    fe_dyno_rpm_reset(&window);
    for (int i = 1; i <= 20; ++i)
        assert(near(fe_dyno_rpm_push(&window, (float)i * 100), (i + 1) * 50.0f));
    assert(near(fe_dyno_rpm_push(&window, 2100), 1150));
    assert(near(fe_dyno_progress(2, 4, window.average, 2500), 0.5f));
    /* The add is retained at extended precision until the subtraction. */
    fe_dyno_rpm_reset(&window);
    window.count = 20; window.sum = 16777216.0f; window.samples[0] = 16777216.0f;
    assert(near(fe_dyno_rpm_push(&window, 1.0f), 0.05f));
    fe_dyno_rpm_reset(&window);
    assert(near(fe_dyno_rpm_push(&window, 3000), 3000));
    assert(fe_dyno_progress(2, 3, 4000, 8200) == 0);
    assert(near(fe_dyno_progress(2, 4, 4000, 8200), .5f));
    assert(near(fe_dyno_progress(1, 0, 4000, 8200), .5f));
    assert(fe_dyno_progress(2, 4, -1, 8200) == 0);
    assert(fe_dyno_progress(2, 4, 9000, 8200) == 1);
    assert(fe_dyno_progress(2, 4, 1, 200) == 0);
    /* A large finite input makes the intermediate rounding observable. */
    assert(fe_dyno_progress(2, 4, 412479968.0f, 6294630912.0f) ==
           (float)(412479968.0L / (6294630912.0L - 200.0L)));
    int complete;
    assert(near(fe_dyno_reveal(0,0,&complete),-.6316f) && !complete);
    assert(near(fe_dyno_reveal(100.0f/25.3f,0,&complete),-.2698f) && !complete);
    fe_dyno_reveal(208.0f/25.3f-.01f,0,&complete); assert(!complete);
    fe_dyno_reveal(208.0f/25.3f+.01f,0,&complete); assert(complete);
    assert(near(fe_dyno_reveal(100.0f/25.3f,1,&complete),-.2444f) && !complete);
    fe_dyno_reveal(209.0f/25.3f-.01f,1,&complete); assert(!complete);
    fe_dyno_reveal(209.0f/25.3f+.01f,1,&complete); assert(complete);
    int substeps = 0;
    float substep = -1;
    assert(fe_dyno_substeps(0, &substeps, &substep) && substeps == 1 && substep == 0);
    assert(fe_dyno_substeps(nextafterf(0.0044f, 0), &substeps, &substep) && substeps == 1);
    assert(fe_dyno_substeps(0.0044f, &substeps, &substep) && substeps == 2 && fabsf(substep - 0.0022f) < 1e-7f);
    assert(fe_dyno_substeps(nextafterf(0.0044f, INFINITY), &substeps, &substep) && substeps == 2);
    assert(fe_dyno_substeps(0.0088f, &substeps, &substep) && substeps == 3 && fabsf(substep - 0.0088f / 3) < 1e-7f);
    assert(fe_dyno_substeps(0.016f, &substeps, &substep) && substeps == 4 && fabsf(substep - 0.004f) < 1e-7f);
    substeps = 7; substep = 8;
    assert(!fe_dyno_substeps(-1, &substeps, &substep) && substeps == 7 && substep == 8);
    assert(!fe_dyno_substeps(INFINITY, &substeps, &substep) && substeps == 7 && substep == 8);
    int limiter = 0;
    float engine_speed = -1;
    assert(fe_dyno_engine_limit(100, 1000, 8000, &limiter, &engine_speed));
    assert(limiter == 0 && near(engine_speed, 104.71967f));
    assert(fe_dyno_engine_limit(900, 1000, 8000, &limiter, &engine_speed));
    assert(limiter == 1 && near(engine_speed, 837.75735f));
    assert(fe_dyno_engine_limit(7901 * 0.10471966862678528f, 1000, 8000, &limiter, &engine_speed));
    assert(limiter == 1);
    assert(fe_dyno_engine_limit(7899 * 0.10471966862678528f, 1000, 8000, &limiter, &engine_speed));
    assert(limiter == 0);
    assert(fe_dyno_engine_limit(7974 * 0.10471966862678528f, 1000, 8000, &limiter, &engine_speed));
    assert(limiter == 0);
    assert(fe_dyno_engine_limit(7976 * 0.10471966862678528f, 1000, 8000, &limiter, &engine_speed));
    assert(limiter == 1);
    limiter = 0;
    engine_speed = 42;
    assert(!fe_dyno_engine_limit(INFINITY, 1000, 8000, &limiter, &engine_speed));
    assert(limiter == 0 && engine_speed == 42);
    float exported = -1;
    assert(fe_dyno_rpm_export(500, 5000, 1, 1, 100, 0, 0, &exported));
    assert(fabsf(exported - 4998.625f) < 0.001f);
    assert(fe_dyno_rpm_export(500, 5000, 1, 1, 100, 3, 1, &exported));
    assert(fabsf(exported - 4991.75f) < 0.001f);
    assert(fe_dyno_rpm_export(500, 5000, 0, 1, 100, 0, 0, &exported));
    assert(fabsf(exported - (500 * 9.549304008483887f * 0.55f + 5000 * 0.45f)) < 0.001f);
    assert(fe_dyno_rpm_export(500, 5000, 1, 1, 50, 0, 0, &exported));
    assert(fabsf(exported - (500 * 9.549304008483887f * 0.55f + 50 * 0.45f)) < 0.001f);
    exported = 42;
    assert(!fe_dyno_rpm_export(500, 5000, 1, 0, 100, 0, 0, &exported) && exported == 42);
    assert(!fe_dyno_rpm_export(500, 5000, 1, 1, 100, 4, 0, &exported) && exported == 42);
    float condition = -1;
    assert(fe_dyno_engine_condition(&condition, 7000, 6000, 1, 3, 0) && condition == -1);
    condition = 0;
    assert(fe_dyno_engine_condition(&condition, 7000, 6000, 1, 2, 1) && condition == 0);
    assert(fe_dyno_engine_condition(&condition, 7000, 6000, 1, 3, 0) && fabsf(condition - 0.45f) < 1e-6f);
    assert(fe_dyno_engine_condition(&condition, 6000, 6000, 1, 3, 0) && fabsf(condition - 0.35f) < 1e-6f);
    assert(fe_dyno_engine_condition(&condition, 6000, 6000, 10, 3, 0) && condition == 0);
    condition = 1;
    assert(fe_dyno_engine_condition(&condition, 7000, 6000, 1, 3, 0) && condition == 2);
    assert(fe_dyno_engine_condition(&condition, 0, 6000, 1, 3, 0) && condition == 2);
    condition = nextafterf(1.2f, 0);
    assert(fe_dyno_engine_condition(&condition, 7000, 6000, 0, 3, 0) && condition < 1.2f);
    condition = 1.2f;
    assert(fe_dyno_engine_condition(&condition, 7000, 6000, 0, 3, 0) && condition == 2);
    assert(!fe_dyno_engine_condition(&condition, NAN, 6000, 1, 3, 0) && condition == 2);
    const float primary_torque[9] = {.4f,.4f,.4f,.4f,.4f,.4f,.4f,.4f,.4f};
    const float engine_braking[3] = {.1f,.1f,.1f};
    const float boost_torque[9] = {.5f,.5f,.5f,.5f,.5f,.5f,.5f,.5f,.5f};
    FeDynoTorqueInput ti = {.primary=primary_torque, .braking=engine_braking, .boost=boost_torque,
        .min_rpm=1000, .max_rpm=8000, .boost_max_rpm=7000, .speed=400,
        .throttle=1, .coupling=1, .scale=1, .boost_strength=.2f, .condition=-1, .gear=1};
    float engine_torque = 0;
    assert(fe_dyno_engine_torque(&ti, &engine_torque) && fabsf(engine_torque-.4f) < 1e-6f);
    ti.boost_level=2;
    assert(fe_dyno_engine_torque(&ti, &engine_torque) && fabsf(engine_torque-.54f) < 1e-6f);
    ti.boost_level=0;ti.condition=1;
    assert(fe_dyno_engine_torque(&ti, &engine_torque) && fabsf(engine_torque-.1f) < 1e-6f);
    ti.condition=-1;ti.throttle=0;
    assert(fe_dyno_engine_torque(&ti, &engine_torque) && fabsf(engine_torque+.065f) < 1e-6f);
    ti.gear=2;
    assert(fe_dyno_engine_torque(&ti, &engine_torque) && fabsf(engine_torque+.085f) < 1e-6f);
    ti.throttle=1;ti.limiter=1;
    assert(fe_dyno_engine_torque(&ti, &engine_torque) && fabsf(engine_torque+.2f) < 1e-6f);
    ti.limiter=0;ti.multiplier_flag=1;
    assert(fe_dyno_engine_torque(&ti, &engine_torque) && fabsf(engine_torque-.42f) < 1e-6f);
    ti.multiplier_flag=0;ti.primary=ramp;ti.speed=0;
    assert(fe_dyno_engine_torque(&ti, &engine_torque) && engine_torque == 0);
    ti.speed=9000 / 9.549304008483887f;
    assert(fe_dyno_engine_torque(&ti, &engine_torque) && fabsf(engine_torque-.8f) < 1e-6f);
    engine_torque=42;ti.max_rpm=ti.min_rpm;
    assert(!fe_dyno_engine_torque(&ti, &engine_torque) && engine_torque == 42);
    const float catchup_curve[8] = {-600, 1.08f, -250, 1.03f, -120, 1.015f, -50, 1};
    float factor = 7;
    assert(fe_dyno_catchup_factor(&factor, 1, 0, 0, 2, 0, .6f, 1000, catchup_curve) && factor == 7);
    assert(fe_dyno_catchup_factor(&factor, 0, 0, 1, 2, 0, .6f, 1000, catchup_curve) && factor == 7);
    assert(fe_dyno_catchup_factor(&factor, 1, 1, 1, 2, 0, .6f, 1000, catchup_curve) && factor == 7);
    assert(fe_dyno_catchup_factor(&factor, 1, 0, 1, 1, 0, .6f, 1000, catchup_curve) && factor == 7);
    assert(fe_dyno_catchup_factor(&factor, 1, 0, 1, 2, 0, .6f, 1000, catchup_curve) && fabsf(factor - 1.08f) < 1e-6f);
    assert(fe_dyno_catchup_factor(&factor, 1, 0, 1, 2, 0, .425f, 1000, catchup_curve) && fabsf(factor - 1.055f) < 1e-6f);
    assert(fe_dyno_catchup_factor(&factor, 1, 0, 1, 2, .5f, 0, 1000, catchup_curve) && factor == 1);
    assert(!fe_dyno_catchup_factor(&factor, 1, 0, 1, 2, 0, 0, 1, NULL) && factor == 1);
    const float narrow_curve[8] = {0, 0, 0.0000005f, 2, 1, 2, 2, 3};
    assert(fe_dyno_catchup_factor(&factor, 1, 0, 1, 2, 0.00000025f, 0, 1, narrow_curve) && factor == 1);
    const float invalid_curve[8] = {0, 0, 2, 2, 1, 2, 3, 3};
    assert(!fe_dyno_catchup_factor(&factor, 1, 0, 1, 2, 1, 0, 1, invalid_curve) && factor == 1);
    float base_factor = 0, engine_factor = 0;
    assert(fe_dyno_vehicle_factor(.8f, .6f, 0, 0, 1, &base_factor, &engine_factor));
    assert(base_factor == .6f && engine_factor == .6f);
    assert(fe_dyno_vehicle_factor(.8f, 0, 0, 1, 1, &base_factor, &engine_factor));
    assert(base_factor == .8f && engine_factor == .8f);
    assert(fe_dyno_vehicle_factor(.8f, -.6f, 0, 0, 1, &base_factor, &engine_factor));
    assert(base_factor == -.6f && engine_factor == -.6f);
    assert(fe_dyno_vehicle_factor(.8f, .6f, 1, 1, 1, &base_factor, &engine_factor));
    assert(base_factor == .8f && fabsf(engine_factor - .32f) < 1e-6f);
    assert(fe_dyno_vehicle_factor(.8f, .6f, 1, 1, 0, &base_factor, &engine_factor));
    assert(base_factor == 1 && fabsf(engine_factor - .4f) < 1e-6f);
    assert(!fe_dyno_vehicle_factor(.8f, .6f, 0, 0, 1, &base_factor, &base_factor));
    float derivative = 0;
    assert(fe_dyno_engine_derivative(2, -1, 2, 1, 4, &derivative) && derivative == .5f);
    assert(fe_dyno_engine_derivative(2, -1, 2, 0, 4, &derivative) && derivative == .125f);
    assert(fe_dyno_engine_derivative(2, -1, 2, 2, 4, &derivative) && derivative == .125f);
    assert(!fe_dyno_engine_derivative(2, -1, 0, 1, 4, &derivative) && derivative == .125f);
    float load=2, transfer_total=3;
    assert(fe_dyno_drivetrain_transfer(&load, &transfer_total, 1, 4, 8));
    assert(load == 2 && transfer_total == 3);
    assert(fe_dyno_drivetrain_transfer(&load, &transfer_total, 2, 0, 8));
    assert(load == 0 && transfer_total == 11);
    assert(fe_dyno_drivetrain_transfer(&load, &transfer_total, 2, 4, 8));
    assert(load == -8 && transfer_total == 19);
    assert(!fe_dyno_drivetrain_transfer(&load, &transfer_total, 2, 5, 8));
    assert(load == -8 && transfer_total == 19);
    float wheel_load[4]={0}, axle_wheels[4]={10,10,10,10};
    const int axle_contact[4]={1,1,1,1}, unlocked[4]={0,0,0,0}, locked[4]={1,0,0,0};
    assert(fe_dyno_drivetrain_distribute(wheel_load, axle_wheels, axle_contact, unlocked,
                                         4, 2, 1, 1, .5f, .35f, 2, 0));
    for (int i=0; i<4; ++i) assert(wheel_load[i] == 2);
    memset(wheel_load, 0, sizeof wheel_load);
    axle_wheels[0]=0;axle_wheels[1]=10;axle_wheels[2]=10;axle_wheels[3]=0;
    assert(fe_dyno_drivetrain_distribute(wheel_load, axle_wheels, axle_contact, locked,
                                         4, 2, 1, 1, .5f, .35f, 2, 0));
    assert(wheel_load[0] == 0 && fabsf(wheel_load[1]-.7f)<1e-6f &&
           fabsf(wheel_load[2]-.7f)<1e-6f && fabsf(wheel_load[3]-3.3f)<1e-6f);
    memset(wheel_load, 0, sizeof wheel_load);
    assert(fe_dyno_drivetrain_distribute(wheel_load, axle_wheels, axle_contact, unlocked,
                                         4, 2, 1, 1, .5f, .35f, 2, 1));
    assert(fabsf(wheel_load[0]-1.4f)<1e-6f && fabsf(wheel_load[1]-2.6f)<1e-6f &&
           fabsf(wheel_load[2]-2.6f)<1e-6f && fabsf(wheel_load[3]-1.4f)<1e-6f);
    assert(!fe_dyno_drivetrain_distribute(wheel_load, axle_wheels, axle_contact, unlocked,
                                          4, 2, 1, 1, 1.5f, .35f, 2, 1));
    assert(fabsf(wheel_load[1]-2.6f)<1e-6f);
    load=-2;
    assert(fe_dyno_gear2_load(&load, 1, 2, 3) && fabsf(load - -1.37984375f) < 1e-6f);
    load=-12;
    assert(fe_dyno_gear2_load(&load, 1, 2, 3) && fabsf(load - -4.3f) < 1e-6f);
    load=1;
    assert(fe_dyno_gear2_load(&load, -2, 2, 3) && load == 1);
    load=-2;
    assert(fe_dyno_gear2_load(&load, 1, 3, 3) && load == -2);
    assert(!fe_dyno_gear2_load(&load, 1, 2, 5) && load == -2);
    const float wheel_speed[4]={10, 20, 30, 50};
    float driven_speed = -1;
    assert(fe_dyno_drivetrain_speed(wheel_speed, 2, 3, 0, 4, &driven_speed) && driven_speed == 120);
    assert(fe_dyno_drivetrain_speed(wheel_speed, 2, 3, 1, 4, &driven_speed) && driven_speed == 480);
    assert(fe_dyno_drivetrain_speed(wheel_speed, 2, 3, .5f, 4, &driven_speed) && driven_speed == 300);
    assert(fe_dyno_drivetrain_speed(wheel_speed, 2, 3, .001f, 4, &driven_speed) && driven_speed == 300);
    assert(fe_dyno_drivetrain_speed(wheel_speed, 2, 3, .999f, 4, &driven_speed) && driven_speed == 300);
    assert(!fe_dyno_drivetrain_speed(wheel_speed, 2, NAN, 0, 4, &driven_speed) && driven_speed == 300);
    float driven_metric = -1;
    assert(fe_dyno_driven_metric(wheel_speed, 0, &driven_metric) && driven_metric == 15);
    assert(fe_dyno_driven_metric(wheel_speed, 1, &driven_metric) && driven_metric == 40);
    assert(fe_dyno_driven_metric(wheel_speed, .5f, &driven_metric) && driven_metric == 27.5f);
    assert(!fe_dyno_driven_metric(wheel_speed, NAN, &driven_metric) && driven_metric == 27.5f);
    int synchronize = -1; load = 0;
    assert(fe_dyno_drivetrain_coupling(&load, 100, 105, 2, 4, 0, 0, 2, 3, 4, &synchronize));
    assert(load == -4 && synchronize == 0);
    load = 0;
    assert(fe_dyno_drivetrain_coupling(&load, 100, 99, 2, 4, .2f, .2f, 2, 3, 4, &synchronize));
    assert(load == 2 && synchronize == 0);
    assert(fe_dyno_drivetrain_coupling(&load, 100, 99, 2, 4, .3f, .2f, 2, 3, 4, &synchronize));
    assert(load == 2 && synchronize == 1);
    assert(fe_dyno_drivetrain_coupling(&load, 100, 99, 2, 4, .3f, .2f, 1, 3, 4, &synchronize));
    assert(load == 2 && synchronize == 0);
    assert(!fe_dyno_drivetrain_coupling(&load, 100, 99, 2, NAN, 0, 0, 2, 3, 4, &synchronize));
    assert(load == 2 && synchronize == 0);
    float synchronized[4]={10,20,30,50};
    const int contact[4]={1,1,1,1}, no_rear_contact[4]={1,1,0,0};
    assert(fe_dyno_drivetrain_sync(synchronized, contact, 0, 300, 312, .5f, 4, 2, 3));
    assert(synchronized[0] == 16.5f && synchronized[1] == 16.5f &&
           synchronized[2] == 41 && synchronized[3] == 41);
    memcpy(synchronized, wheel_speed, sizeof synchronized);
    assert(fe_dyno_drivetrain_sync(synchronized, contact, 30, 300, 312, .5f, 4, 2, 3));
    assert(synchronized[0] == 11.5f && synchronized[1] == 21.5f &&
           synchronized[2] == 31 && synchronized[3] == 51);
    memcpy(synchronized, wheel_speed, sizeof synchronized);
    assert(fe_dyno_drivetrain_sync(synchronized, no_rear_contact, 30, 300, 312, .5f, 4, 2, 3));
    assert(synchronized[2] == 41 && synchronized[3] == 41);
    assert(!fe_dyno_drivetrain_sync(synchronized, contact, 0, 300, 312, .5f, 0, 2, 3));
    assert(synchronized[2] == 41 && synchronized[3] == 41);
    float candidate = 0;
    assert(fe_dyno_solver_transfer(10, 0, 2, 1, 0, 2, 1, 2, 0, 2, 4, &candidate));
    assert(fabsf(candidate - 4.0f/1.5f) < 1e-6f);
    assert(fe_dyno_solver_transfer(10, 0, 2, 1, 1, 2, 1, 2, 1, 2, 4, &candidate));
    assert(fabsf(candidate - 1.6f) < 1e-6f);
    assert(fe_dyno_solver_transfer(10, 0, 2, 1, .5f, 2, 1, 2, .5f, 2, 4, &candidate));
    assert(fabsf(candidate - 2) < 1e-6f);
    assert(!fe_dyno_solver_transfer(10, 0, 0, 1, .5f, 2, 1, 2, .5f, 2, 4, &candidate));
    assert(candidate == 2);
    const float wheel_torque[4]={10,14,22,30}, wheel_state[4]={2,2,2,2};
    const float coefficient[4]={1,1,1,1}, wheel_inertia[4]={2,2,2,2};
    float acceleration = 0;
    assert(fe_dyno_drivetrain_acceleration(wheel_torque, wheel_state, coefficient, wheel_inertia,
                                          2, 3, 0, 4, &acceleration) && acceleration == 40);
    assert(fe_dyno_drivetrain_acceleration(wheel_torque, wheel_state, coefficient, wheel_inertia,
                                          2, 3, 1, 4, &acceleration) && acceleration == 144);
    assert(fe_dyno_drivetrain_acceleration(wheel_torque, wheel_state, coefficient, wheel_inertia,
                                          2, 3, .5f, 4, &acceleration) && acceleration == 92);
    assert(!fe_dyno_drivetrain_acceleration(wheel_torque, wheel_state, coefficient, wheel_inertia,
                                           2, 3, NAN, 4, &acceleration) && acceleration == 92);
    float force_x=6, force_y=8;
    assert(fe_dyno_wheel_force_cap(&force_x, &force_y, 0, 0, 5, 1.5f));
    assert(force_x == 3 && force_y == 4);
    force_x=4;force_y=0;
    assert(fe_dyno_wheel_force_cap(&force_x, &force_y, 1, 0, 3, 1.5f));
    assert(force_x == 3 && force_y == 0);
    force_x=4;force_y=0;
    assert(fe_dyno_wheel_force_cap(&force_x, &force_y, 1, 0, 10, 1.5f));
    assert(force_x == 4 && force_y == 0);
    assert(!fe_dyno_wheel_force_cap(&force_x, &force_y, 1, 0, -1, 1.5f));
    assert(force_x == 4 && force_y == 0);
    puts("dyno chart math: ok");
    return 0;
}

#include "fe_showroom.h"
#include "fe_showroom_car.h"
#include <SDL.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>

static void check(const char *name, float actual, float expected) {
    if (fabsf(actual - expected) <= .00001f + fabsf(expected) * .0000002f) return;
    fprintf(stderr, "%s expected %.8f, got %.8f\n", name, expected, actual);
    exit(1);
}

static const FeShowroomLotInput neutral;

/* GarageMain seeds the mover directly on construction (0x4eaec8–0x4eaf13). */
static void check_lot_entry(void) {
    FeShowroomCamera c = {0};
    const float dt = 1.f / 60.f;
    fe_showroom_camera_update(&c, 1, 0, dt, neutral);
    c.current.eye[0] = 3;
    c.current.fov = 17;
    fe_showroom_camera_update(&c, 0, 1, dt, neutral);
    check("entry eye x", c.current.eye[0], 0);
    check("entry eye y", c.current.eye[1], -4);
    check("entry target z", c.current.target[2], 1.3f);
    check("entry fov", c.current.fov, 32);
    check("entry has no blend", c.duration, 0);
    fe_showroom_camera_update(&c, 1, 1, dt, neutral);
    check("class change starts blend", c.current.target[2], 1.3f);
    if (c.duration <= 0) { fprintf(stderr, "class change must blend\n"); exit(1); }

    /* A fresh SUV uses the adjacent record at 0x7f60b8, copied by
     * 0x4eaee3–0x4eaf1b, without blending from the previous scene. */
    FeShowroomCamera suv = {0};
    fe_showroom_camera_update(&suv, 1, 1, dt, neutral);
    check("SUV entry eye y", suv.current.eye[1], -4);
    check("SUV entry eye z", suv.current.eye[2], 1.3997f);
    check("SUV entry target z", suv.current.target[2], 1.4996f);
    check("SUV entry fov", suv.current.fov, 37);
    check("SUV entry yaw", suv.lot_yaw, 305.772888f);
    check("SUV entry has no blend", suv.duration, 0);
}

static void check_zoom(void) {
    FeShowroomCamera c = {0};
    const float dt = 1.0f / 60.0f;
    fe_showroom_camera_update(&c, 0, 1, dt, neutral);
    FeShowroomLotInput z = {.zoom_input = 1};
    fe_showroom_camera_update(&c, 0, 1, dt, z);
    check("disabled zoom", c.current.eye[1], -4);
    z.zoom_gate = 1;
    fe_showroom_camera_update(&c, 0, 1, dt, z);
    check("out speed", c.current.eye[1], -4.5f);
    check("zoom resets idle", (float)c.idle_seconds, 0);
    z.zoom_input = -1;
    fe_showroom_camera_update(&c, 0, 1, dt * 2, z);
    check("in speed scales with time", c.current.eye[1], -3.5f);
    c.current.eye[1] = c.end.eye[1] = -7;
    z.zoom_input = 0;
    c.idle_seconds = 301;
    c.step_ticks = 1260;
    c.lot_yaw = 123;
    c.lot_steer = -12;
    fe_showroom_camera_update(&c, 0, 1, dt, z);
    check("enabled skips clamp", c.current.eye[1], -7);
    check("gate allows idle arm", c.idle_armed, 1);
    check("gate blocks idle dispatch", c.idle_row, 0);
    check("arming preserves manual yaw", c.lot_yaw, 123);
    check("arming preserves steering", c.lot_steer, -12);
    z.zoom_gate = 0;
    c.idle_seconds = 0;
    c.idle_armed = 0;
    fe_showroom_camera_update(&c, 0, 1, dt, z);
    check("disabled clamps eye", c.current.eye[1], -6.5f);
    /* Eye Z occupies mover +0xa8 (0x445565–0x44557c); the same gate
     * bypasses its bounds at 0x44ce63–0x44cea1. */
    c.current.eye[2] = c.end.eye[2] = 6;
    z.zoom_gate = 1;
    fe_showroom_camera_update(&c, 0, 1, dt, z);
    check("enabled skips vertical clamp", c.current.eye[2], 6);
    z.zoom_gate = 0;
    fe_showroom_camera_update(&c, 0, 1, dt, z);
    check("disabled clamps vertical eye", c.current.eye[2], 5.2f);
}

/* Analog vertical input reaches mover +0x144 (0x4a5807–0x4a5822,
 * 0x4454e0) and advances eye Z by input * 0.1 * 60 * dt (0x44ce49). */
static void check_vertical_orbit(void) {
    FeShowroomCamera c = {0};
    fe_showroom_camera_update(&c, 0, 1, 1.f / 60.f, neutral);
    FeShowroomLotInput up = {.orbit_vertical = 1};
    fe_showroom_camera_update(&c, 0, 1, 1.f / 60.f, up);
    check("vertical orbit up", c.current.eye[2], 1.4997f);
    up.orbit_vertical = -.5f;
    fe_showroom_camera_update(&c, 0, 1, 1.f / 30.f, up);
    check("vertical orbit down scales with time", c.current.eye[2], 1.3997f);
    up.orbit_vertical = -1;
    fe_showroom_camera_update(&c, 0, 1, 1, up);
    check("vertical orbit clamps", c.current.eye[2], 1.2f);

    /* 0x4454e0 ignores callbacks in blend mode 0, even on the final frame. */
    FeShowroomCamera blend = {0};
    const float dt = 1.f / 60.f;
    fe_showroom_camera_update(&blend, 0, 1, dt, neutral);
    fe_showroom_camera_update(&blend, 1, 1, dt, neutral);
    up.orbit_vertical = 1;
    fe_showroom_camera_update(&blend, 1, 1, blend.duration, up);
    check("orbit ignored on blend completion", blend.current.eye[2], 1.3997f);
    fe_showroom_camera_update(&blend, 1, 1, dt, up);
    check("orbit resumes after blend", blend.current.eye[2], 1.4997f);
}

static void check_idle_cycle(void) {
    FeShowroomCamera camera = {0};
    fe_showroom_camera_update(&camera, 0, 1, 0, neutral);
    for (int i = 0; i < 2400; i++)
        fe_showroom_camera_update(&camera, 0, 1, .125f, neutral);
    check("300 seconds still waiting", camera.idle_armed, 0);

    const float dt = 1.0f / 60.0f;
    fe_showroom_camera_update(&camera, 0, 1, dt, neutral);
    check("first row on arm", camera.idle_row, 1);
    check("first row FOV", camera.end.fov, 30);
    check("first row target X", camera.end.target[0], .19976f);
    check("first row eye X", camera.end.eye[0], -.3001f);
    check("raw yaw drives duration", camera.duration,
          .0055f * (305.772888f - 125.2885f));
    check("yaw crosses zero by shortest arc", camera.yaw_arc,
          179.51561f);

    /* Camera uses half-cosine easing (0x44cf0b–0x44cf86), while the
     * car yaw and front steer use linear progress (0x4d8a85–0x4d8b09). */
    camera.elapsed = camera.duration * .25f - dt;
    camera.yaw_elapsed = camera.yaw_duration * .25f - dt;
    fe_showroom_camera_update(&camera, 0, 1, dt, neutral);
    check("quarter blend camera eye", camera.current.eye[0], -.3001f * .14644661f);
    check("quarter blend camera fov", camera.current.fov, 32.f - 2.f * .14644661f);
    check("quarter blend yaw", camera.lot_yaw, 305.772888f + 179.51561f * .25f);
    check("quarter blend steer", camera.lot_steer, 28.5f);

    fe_showroom_camera_update(&camera, 0, 1, camera.duration, neutral);
    check("arrived at row yaw", camera.lot_yaw, 125.2885f);
    check("arrived at row steer", camera.lot_steer, 24);
    for (int i = 0; i < 160; i++)
        fe_showroom_camera_update(&camera, 0, 1, .125f, neutral);
    check("20 seconds settled still holding first row", camera.idle_row, 1);
    fe_showroom_camera_update(&camera, 0, 1, dt, neutral);
    check("second row", camera.end.fov, 20);

    const float yaw = camera.lot_yaw;
    fe_showroom_camera_update(&camera, 0, 1, dt, (FeShowroomLotInput){.middle_held = 1, .middle_dx = -4});
    check("cancel disarms", camera.idle_armed, 0);
    check("cancel resets timer", (float)camera.idle_seconds, 0);
    check("middle drag leaves camera destination", camera.end.fov, 20);
    check("manual yaw resumes on the cancel frame", camera.lot_yaw, yaw - 2);

    FeShowroomCamera cycle = {0};
    fe_showroom_camera_update(&cycle, 0, 1, 0, neutral);
    for (int i = 0; i <= 2400; i++)
        fe_showroom_camera_update(&cycle, 0, 1, .125f, neutral);
    /* Enabled view-0 records 0x7f4fe0–0x7f5183, dispatched by
     * 0x4d895f–0x4d89cf. Check every camera and car destination. */
    static const struct { float yaw, steer, fov, target_x, target_z, eye_x, eye_z; } next[] = {
        {115.8436f, 33, 20, .09904f, 1.1585f, -.201f, 1.3216f},
        {63.8488f, -20, 30, -.0004f, 1.3996f, 0, 3.1688f},
        {248.8915f, -28, 17, -.3004f, .99888f, -.4007f, 1.27f},
        {359, 25, 33, -.1001f, 1.83836f, -.2003f, 3.5981f},
        {233.1009f, -35, 20, -.1004f, .99888f, .19932f, 1.27f},
        {307, 20, 30, .09996f, 1.2f, 0, 1.27f},
        {125.2885f, 24, 30, .19976f, 1.3596f, -.3001f, 1.23f},
    };
    for (unsigned row = 0; row < sizeof next / sizeof next[0]; row++) {
        unsigned previous = cycle.idle_row;
        for (int frame = 0; frame < 185 && cycle.idle_row == previous; frame++)
            fe_showroom_camera_update(&cycle, 0, 1, .125f, neutral);
        check("advance to next enabled row", cycle.idle_row, (row + 2) % 7);
        check("preset order and wrap", cycle.end.fov, next[row].fov);
        check("preset target x", cycle.end.target[0], next[row].target_x);
        check("preset target y", cycle.end.target[1], 4);
        check("preset target z", cycle.end.target[2], next[row].target_z);
        check("preset eye x", cycle.end.eye[0], next[row].eye_x);
        check("preset eye y", cycle.end.eye[1], -4);
        check("preset eye z", cycle.end.eye[2], next[row].eye_z);
        check("preset yaw destination", cycle.yaw_start + cycle.yaw_arc,
              next[row].yaw + 360.f * roundf((cycle.yaw_start + cycle.yaw_arc - next[row].yaw) / 360.f));
        check("preset steer destination", cycle.steer_target, next[row].steer);
    }

    fe_showroom_camera_update(&camera, 0, 0, dt, neutral);
    fe_showroom_camera_update(&camera, 0, 1, dt, neutral);
    check("reentry preserves the global preset index", camera.idle_row, 2);
    for (int i = 0; i < 2401; i++)
        fe_showroom_camera_update(&camera, 0, 1, .125f, neutral);
    check("reentry resumes with the next preset", camera.idle_row, 3);
    check("reentry selects the third preset", camera.end.eye[2], 3.1688f);

    /* Scripted yaw takes the same single correction as manual yaw
     * (0x4d8adb–0x4d8b6e), even after an unusually large input. */
    FeShowroomCamera wrap = {0};
    fe_showroom_camera_update(&wrap, 0, 1, dt, neutral);
    wrap.idle_armed = 1;
    wrap.yaw_start = 900;
    fe_showroom_camera_update(&wrap, 0, 1, dt, neutral);
    check("scripted yaw uses one wrap", wrap.lot_yaw, 540);
}

/* A class change restarts the mover (0x4d855b) without restarting the
 * GarageMain yaw and steering clock (0x4d8a85–0x4d8b09). */
static void check_class_change_during_preset(void) {
    FeShowroomCamera c = {0};
    const float dt = 1.f / 60.f;
    fe_showroom_camera_update(&c, 0, 1, dt, neutral);
    c.idle_armed = 1;
    c.step_ticks = 1201;
    fe_showroom_camera_update(&c, 0, 1, dt, neutral);
    float before = c.yaw_elapsed;
    float start = c.yaw_start, arc = c.yaw_arc, duration = c.yaw_duration;
    fe_showroom_camera_update(&c, 1, 1, dt, neutral);
    check("class change preserves preset yaw start", c.yaw_start, start);
    check("class change preserves preset yaw arc", c.yaw_arc, arc);
    check("class change preserves preset yaw duration", c.yaw_duration, duration);
    check("class change advances preset yaw clock", c.yaw_elapsed, before + dt);
    check("class change continues preset yaw", c.lot_yaw,
          start + arc * c.yaw_elapsed / duration);
    check("class change continues preset steering", c.lot_steer,
          30.f - 6.f * c.yaw_elapsed / duration);
}

/* Equal-length arcs choose decreasing yaw at 0x4a5d0e–0x4a5d3a;
 * row 46 has an exactly representable target of 359 degrees (0x7f50d0). */
static void check_idle_half_turn(void) {
    FeShowroomCamera c = {0};
    const float dt = 1.f / 60.f;
    fe_showroom_camera_update(&c, 0, 1, dt, neutral);
    c.lot_yaw = 179;
    c.idle_row = 4;
    c.idle_armed = 1;
    c.step_ticks = 1201;
    fe_showroom_camera_update(&c, 0, 1, dt, neutral);
    check("half turn takes decreasing arc", c.yaw_arc, -180);
    fe_showroom_camera_update(&c, 0, 1, c.duration, neutral);
    check("half turn reaches preset", c.lot_yaw, 359);
}

/* Enabled view-0 rows at 0x7f4fe0–0x7f5183, dispatched by 0x4d8964–0x4d89cf. */
static void check_preset_path(void) {
    static const struct { float yaw, steer, fov, target[3], eye[3]; } rows[] = {
        {125.2885f, 24, 30, {.19976f, 4, 1.3596f}, {-.3001f, -4, 1.23f}},
        {115.8436f, 33, 20, {.09904f, 4, 1.1585f}, {-.201f, -4, 1.3216f}},
        {63.8488f, -20, 30, {-.0004f, 4, 1.3996f}, {0, -4, 3.1688f}},
        {248.8915f, -28, 17, {-.3004f, 4, .99888f}, {-.4007f, -4, 1.27f}},
        {359, 25, 33, {-.1001f, 4, 1.83836f}, {-.2003f, -4, 3.5981f}},
        {233.1009f, -35, 20, {-.1004f, 4, .99888f}, {.19932f, -4, 1.27f}},
        {307, 20, 30, {.09996f, 4, 1.2f}, {0, -4, 1.27f}},
    };
    FeShowroomCamera c = {0};
    const float dt = 1.f / 60.f;
    fe_showroom_camera_update(&c, 0, 1, dt, neutral);
    check("initial eye Y", c.current.eye[1], -4);
    check("initial target Z", c.current.target[2], 1.3f);
    check("initial yaw", c.lot_yaw, 305.772888f);
    for (unsigned row = 0; row < sizeof rows / sizeof rows[0]; row++) {
        c.idle_seconds = 301;
        c.step_ticks = 1260;
        c.elapsed = c.duration;
        fe_showroom_camera_update(&c, 0, 1, dt, neutral);
        check("preset FOV", c.end.fov, rows[row].fov);
        for (int axis = 0; axis < 3; axis++) {
            check("preset target", c.end.target[axis], rows[row].target[axis]);
            check("preset eye", c.end.eye[axis], rows[row].eye[axis]);
        }
        fe_showroom_camera_update(&c, 0, 1, c.duration + dt, neutral);
        check("preset settled yaw", c.lot_yaw, rows[row].yaw);
        check("preset settled steer", c.lot_steer, rows[row].steer);
    }
}

/* 0x4d8946–0x4d895a requires strictly more than 1200 counter ticks. */
static void check_step_boundary(void) {
    FeShowroomCamera c = {0};
    const float dt = 1.f / 60.f;
    fe_showroom_camera_update(&c, 0, 1, dt, neutral);
    c.idle_armed = 1;
    for (int i = 0; i < 1200; i++)
        fe_showroom_camera_update(&c, 0, 1, dt, neutral);
    check("1200 ticks hold preset", c.idle_row, 0);
    fe_showroom_camera_update(&c, 0, 1, dt, neutral);
    check("1201 ticks start preset", c.idle_row, 1);
}

/* 0x4d8919–0x4d8941 bypasses the blend clock refresh when gated. */
static void check_gated_blend_clock(void) {
    FeShowroomCamera c = {0};
    const float dt = 1.f / 60.f;
    fe_showroom_camera_update(&c, 0, 1, dt, neutral);
    c.idle_armed = 1;
    c.step_ticks = 100;
    c.duration = 2;
    c.elapsed = 0;
    fe_showroom_camera_update(&c, 0, 1, dt, (FeShowroomLotInput){.zoom_gate = 1});
    check("gated blend leaves step clock running", c.step_ticks, 101);
    fe_showroom_camera_update(&c, 0, 1, dt, neutral);
    check("eligible blend refreshes step clock", c.step_ticks, 0);
    c.idle_armed = 0;
    c.idle_seconds = 301;
    c.step_ticks = 1201;
    fe_showroom_camera_update(&c, 0, 1, dt, neutral);
    check("arming during blend refreshes before dispatch", c.step_ticks, 0);
    check("arming during blend does not dispatch", c.idle_row, 0);
}

static void check_sim_clock(void) {
    FeShowroomCamera camera = {0};
    fe_showroom_camera_update_sim(&camera, 0, 1, .1f, 0, neutral);
    fe_showroom_camera_update_sim(&camera, 0, 1, .1f, 0, neutral);
    check("idle holds when simulation does not advance", (float)camera.idle_seconds, 0);
    fe_showroom_camera_update_sim(&camera, 0, 1, .001f, .05f, neutral);
    check("idle follows simulation, not render time", (float)camera.idle_seconds, .05f);
    check("preset clock retains fractional ticks", (float)camera.step_ticks, 4);
    fe_showroom_camera_update_sim(&camera, 0, 1, .001f, 0, neutral);
    check("zero delta advances minimum preset tick", (float)camera.step_ticks, 5);
    fe_showroom_camera_update_sim(&camera, 0, 1, .001f, .00013f, neutral);
    check("input clock rounds to 1/4000 second", (float)camera.idle_seconds, .05025f);
    /* Manual yaw uses the frame delta at 0x4d8a60–0x4d8a7a, not
     * the separately quantized idle clock at 0x57a050–0x57a0c9. */
    float yaw = camera.lot_yaw;
    FeShowroomLotInput drag = {.middle_held = 1, .middle_dx = 4};
    fe_showroom_camera_update_sim(&camera, 0, 1, 1.f / 30.f, 0, drag);
    check("spin follows frame time with stopped simulation", camera.lot_yaw, yaw + 4);
    yaw = camera.lot_yaw;
    fe_showroom_camera_update_sim(&camera, 0, 1, 0, .1f, drag);
    check("simulation time alone does not spin", camera.lot_yaw, yaw);
}

static void check_idle_input(void) {
    FeShowroomCamera camera = {0};
    FeShowroomLotInput input = {0};
    const float dt = .125f;
    fe_showroom_camera_update(&camera, 0, 1, dt, neutral);

    SDL_Event event = {.motion = {.type = SDL_MOUSEMOTION, .xrel = 20, .yrel = 2}};
    fe_showroom_lot_mouse_event(&input, &event);
    event.motion.state = SDL_BUTTON_RMASK;
    fe_showroom_lot_mouse_event(&input, &event);
    event.motion.which = SDL_TOUCH_MOUSEID;
    fe_showroom_lot_mouse_event(&input, &event);
    event = (SDL_Event){.wheel = {.type = SDL_MOUSEWHEEL, .x = 1}};
    fe_showroom_lot_mouse_event(&input, &event);
    event.wheel.which = SDL_TOUCH_MOUSEID;
    event.wheel.y = 1;
    fe_showroom_lot_mouse_event(&input, &event);
    event = (SDL_Event){.type = SDL_KEYDOWN};
    fe_showroom_lot_mouse_event(&input, &event);
    event.type = SDL_CONTROLLERBUTTONDOWN;
    fe_showroom_lot_mouse_event(&input, &event);
    check("motion counts accumulated before held-state gate", input.middle_dx, 40);
    check("vertical counts accumulated before held-state gate", input.middle_dy, 4);
    check("horizontal and touch wheel ignored", input.wheel_delta, 0);
    fe_showroom_camera_update(&camera, 0, 1, dt, input);
    check("non-camera events leave timer running", (float)camera.idle_seconds, dt);
    check("motion without middle held does not spin", camera.lot_yaw, 305.772888f);
    check("motion without middle held does not move camera", camera.current.eye[2], 1.3997f);

    /* 0x5bf88a–0x5bf935 samples relative motion and the held state together,
     * so motion before a middle press in the same sample still contributes. */
    FeShowroomCamera sample = {0};
    fe_showroom_camera_update(&sample, 0, 1, 1.f / 60.f, neutral);
    input.middle_held = 1;
    fe_showroom_camera_update(&sample, 0, 1, 1.f / 60.f, input);
    check("final middle state gates whole sample", sample.lot_yaw, 325.772888f);
    check("middle Y reaches vertical mover", sample.current.eye[2], 1.5997f);
    fe_showroom_camera_update(&sample, 0, 1, 1.f / 60.f,
                              (FeShowroomLotInput){.middle_held = 1, .orbit_vertical = 1});
    check("stationary middle Y holds camera", sample.current.eye[2], 1.5997f);
    input = (FeShowroomLotInput){0};

    event = (SDL_Event){.wheel = {.type = SDL_MOUSEWHEEL, .y = 1}};
    fe_showroom_lot_mouse_event(&input, &event);
    input.dialog_open = 1;
    fe_showroom_camera_update(&camera, 0, 1, dt, input);
    check("dialog suppresses wheel", (float)camera.idle_seconds, 2 * dt);
    input.dialog_open = 0;
    fe_showroom_camera_update(&camera, 0, 1, dt, input);
    check("vertical wheel pulse resets", (float)camera.idle_seconds, 0);
    fe_showroom_camera_update(&camera, 0, 1, dt, neutral);
    check("first neutral wheel frame resets", (float)camera.idle_seconds, 0);
    fe_showroom_camera_update(&camera, 0, 1, dt, neutral);
    check("second neutral wheel frame counts", (float)camera.idle_seconds, dt);

    input = (FeShowroomLotInput){.middle_held = 1, .dialog_open = 1};
    fe_showroom_camera_update(&camera, 0, 1, dt, input);
    check("stationary middle hold resets even over dialog", (float)camera.idle_seconds, 0);
    const float yaw = camera.lot_yaw;
    event = (SDL_Event){.motion = {.type = SDL_MOUSEMOTION, .state = SDL_BUTTON_MMASK, .xrel = 4}};
    fe_showroom_lot_mouse_event(&input, &event);
    fe_showroom_camera_update(&camera, 0, 1, 1.0f / 60.0f, input);
    check("middle drag spins", camera.lot_yaw, yaw + 2);

    /* Mouse counts are accumulated before the 0x4a5e16 and 0x4d8a60
     * scaling; a stationary held frame must retain the resulting yaw. */
    input = (FeShowroomLotInput){.middle_held = 1};
    event.motion.xrel = 7;
    fe_showroom_lot_mouse_event(&input, &event);
    event.motion.xrel = -3;
    fe_showroom_lot_mouse_event(&input, &event);
    fe_showroom_camera_update(&camera, 0, 1, 1.0f / 30.0f, input);
    check("accumulated drag uses frame delta", camera.lot_yaw, yaw + 6);
    input.middle_dx = 0;
    fe_showroom_camera_update(&camera, 0, 1, dt, input);
    check("stationary hold preserves yaw", camera.lot_yaw, yaw + 6);
    /* Releasing the middle button stops integrating counts while retaining
     * the camera pose (0x4a5e0e–0x4a5e34, 0x4d8a60–0x4d8a7a). */
    const FeShowroomPose pose = camera.current;
    fe_showroom_camera_update(&camera, 0, 1, dt,
                              (FeShowroomLotInput){.middle_dx = 12});
    check("released middle ignores motion", camera.lot_yaw, yaw + 6);
    check("horizontal drag preserves camera eye", camera.current.eye[1], pose.eye[1]);
    check("horizontal drag preserves camera target", camera.current.target[2], pose.target[2]);
    camera.lot_yaw = 540;
    fe_showroom_camera_update(&camera, 0, 1, dt, neutral);
    check("neutral frame finishes yaw wrap", camera.lot_yaw, 180);

    fe_showroom_camera_update(&camera, 0, 1, dt, neutral);
    fe_showroom_camera_update(&camera, 1, 1, dt, neutral);
    check("class change preserves timer", (float)camera.idle_seconds, 4 * dt);
    camera.idle_seconds = 301;
    camera.step_ticks = 1260;
    camera.elapsed = camera.duration;
    fe_showroom_camera_update(&camera, 1, 1, dt, neutral);
    check("preset refreshes timestamp", (float)camera.idle_seconds, 0);
    fe_showroom_camera_update(&camera, 1, 1, dt, (FeShowroomLotInput){.orbit_active = 1});
    check("orbit disarms", camera.idle_armed, 0);
    check("orbit restores base", camera.end.fov, 37);
    fe_showroom_camera_update(&camera, 1, 1, dt, (FeShowroomLotInput){.orbit_active = 1});
    check("held orbit keeps clock reset", (float)camera.idle_seconds, 0);
}

/* Horizontal orbit's mover callback ignores the value (0x4a56a5–0x4a56b0,
 * 0x4454a0–0x4454ae). Activity alone must not rotate a settled car. */
static void check_orbit_activity(void) {
    FeShowroomCamera c = {0};
    const float dt = 1.f / 60.f;
    fe_showroom_camera_update(&c, 0, 1, dt, neutral);
    const float yaw = c.lot_yaw, eye_z = c.current.eye[2];
    c.idle_seconds = 42;
    fe_showroom_camera_update(&c, 0, 1, dt, (FeShowroomLotInput){.orbit_active = 1});
    check("orbit activity resets idle", (float)c.idle_seconds, 0);
    check("orbit activity alone holds yaw", c.lot_yaw, yaw);
    check("orbit activity alone holds eye", c.current.eye[2], eye_z);

    /* Mouse clears the idle arm at 0x4a5e40 before orbit's restore
     * check at 0x4d8a05–0x4d8a25. */
    c.idle_armed = 1;
    c.current.fov = c.end.fov = 20;
    fe_showroom_camera_update(&c, 0, 1, dt,
        (FeShowroomLotInput){.middle_held = 1, .middle_dx = 4, .orbit_active = 1});
    check("combined input disarms", c.idle_armed, 0);
    check("combined input spins", c.lot_yaw, yaw + 2);
    check("mouse suppresses orbit restore", c.end.fov, 20);
}

static void require(const char *name, int ok) {
    if (ok) return;
    fprintf(stderr, "%s\n", name);
    exit(1);
}

/* World azimuth in degrees of a body direction on a car at this yaw. */
static float facing(float yaw, float x, float y) {
    const float a = yaw * 3.14159265f / 180;
    return atan2f(sinf(a) * x + cosf(a) * y, cosf(a) * x - sinf(a) * y) * 180 / 3.14159265f;
}

/* The turn convention of upstream's shop camera: the camera is on -y. */
static void check_view_turns(void) {
    check("270 shows the front", facing(270, 1, 0), -90);
    check("90 shows the rear", facing(90, -1, 0), -90);
    check("0 shows the right side", facing(0, 0, -1), -90);
    check("180 shows the left side", facing(180, 0, 1), -90);
}

static void check_view_slots(void) {
    static const int legacy[][2] = {
        {N2_PART_FRONT, 1}, {N2_PART_REAR, 2}, {N2_PART_SKIRT, 11}, {N2_PART_HOOD, 9},
        {N2_PART_SPOILER, 12}, {N2_PART_EXHAUST, 16}, {GARAGE_RIM, 29}, {GARAGE_KIT, 6}
    };
    for (unsigned i = 0; i < sizeof legacy / sizeof *legacy; i++)
        check("part slot", shop_view_slot(CR_VIS_LEGACY + legacy[i][0]), legacy[i][1]);
    check("category page is the whole car", shop_view_slot(-1), 0);
    check("submenu is the whole car", shop_view_slot(CR_VIS_NEON), 0);
    check("first audio slot", shop_view_slot(34), 34);
    check("last audio slot", shop_view_slot(46), 34);
    check("hood decals", shop_view_slot(104), 52);
    check("windshield decal", shop_view_slot(105), 53);
    check("last quarter decal", shop_view_slot(152), 58);
    check("paint slot", shop_view_slot(63), 63);
    check("vinyl hoods", shop_view_vinyl(CR_VINYL_CAT_HOODS), 0);
    check("vinyl contest", shop_view_vinyl(CR_VINYL_CAT_CONTEST), 6);
    check("other vinyls", shop_view_vinyl(CR_VINYL_CAT_FLAMES), -1);
}

/* A made-up table with every field in range: the lookup and its refusals. */
static void put(unsigned char *p, float value) { memcpy(p, &value, 4); }
static void check_view_table(void) {
    static unsigned char bytes[SHOP_VIEW_BYTES];
    static ShopViews views;
    static const int slots[] = {1, 13, 34, 64, 68};
    memset(bytes, 0, sizeof bytes);
    for (int i = 0; i < 2 * SHOP_VIEW_ROWS + 1 + 2 * SHOP_VIEW_VINYLS + 2; i++) {
        const int row = i < 99 ? i * 60 : i < 113 ? 0x1738 + (i - 99) * 60 : 0x1a80 + (i - 113) * 48 - 8;
        put(bytes + row + 12, (float)i);
        put(bytes + row + 20, 20);
        put(bytes + row + 28, 3);
        put(bytes + row + 40, -3);
        if (i < 98) bytes[row + 8] = (unsigned char)(i % 49 < 5 ? slots[i % 49] : 200);
    }
    require("table accepted", shop_view_load(NULL, 0, bytes, sizeof bytes, &views));
    check("car row", shop_view_find(&views, 1, 0, 0, -1)->yaw, 0);
    check("SUV row", shop_view_find(&views, 1, 1, 0, -1)->yaw, 49);
    check("Hummer engine row", shop_view_find(&views, 13, 1, 1, -1)->yaw, 98);
    check("Hummer engine paint", shop_view_find(&views, 68, 1, 1, -1)->yaw, 98);
    check("other SUV engine", shop_view_find(&views, 13, 1, 0, -1)->yaw, 50);
    check("common vinyl row", shop_view_find(&views, 64, 0, 0, -1)->yaw, 3);
    check("vinyl group row", shop_view_find(&views, 64, 1, 0, 2)->yaw, 108);
    check("whole SUV", views.whole[1].yaw, 114);
    require("slot without a row", !shop_view_find(&views, 163, 0, 0, -1) && !shop_view_find(&views, 0, 0, 0, -1));
    require("short side file refused", !shop_view_load(NULL, 0, bytes, sizeof bytes - 1, &views) && !views.ready);
    put(bytes + 5 * 60 + 20, 900);
    require("bad lens refused", !shop_view_load(NULL, 0, bytes, sizeof bytes, &views));
    require("no view without a table", !shop_view_find(&views, 1, 0, 0, -1));
}

static void check_shop_moves(void) {
    const float dt = 1.f / 60.f;
    FeShowroomCamera c = {0};
    /* A far view, so that the cap decides. */
    const ShopView part = {.yaw = 60, .steer = -20, .fov = 20, .target = {.5f, 5, 1}, .eye = {.2f, -4, 3}};
    FeShowroomLotInput drag = {.middle_held = 1, .middle_dx = 4};
    fe_showroom_camera_update_shop(&c, 0, 30, 0, NULL, dt, neutral);
    check("shop starts on the whole car", c.current.fov, 32);
    check("shop starts at the stock yaw", c.lot_yaw, 305.772888f);
    check("shop starts steered", c.lot_steer, 30);
    fe_showroom_camera_update_shop(&c, 0, 30, 0, NULL, dt, drag);
    check("whole car takes the manual spin", c.lot_yaw, 307.772888f);

    c.lot_yaw = 350;
    fe_showroom_camera_update_shop(&c, 0, 30, 1, &part, 0, neutral);
    check("part view cap", c.duration, .3f);
    check("turn shares the time", c.yaw_duration, .3f);
    check("turn takes the short way", c.yaw_arc, 70);
    fe_showroom_camera_update_shop(&c, 0, 30, 1, &part, .075f, drag);
    check("camera eases", c.current.fov, 32 - 12 * .14644661f);
    check("yaw is linear", c.lot_yaw, 350 + 17.5f - 360);
    check("steer is linear", c.lot_steer, 30 - 12.5f);
    fe_showroom_camera_update_shop(&c, 0, 30, 1, &part, .3f, drag);
    check("part lens", c.current.fov, 20);
    check("part yaw", c.lot_yaw, 60);
    check("part steer", c.lot_steer, -20);
    fe_showroom_camera_update_shop(&c, 0, 30, 1, &part, dt, drag);
    check("spin locked in a part view", c.lot_yaw, 60);

    /* the eye's travel is the longest term, and the yaw takes no part */
    fe_showroom_camera_update_shop(&c, 0, 30, 0, NULL, 0, neutral);
    check("return time has no part cap", c.duration,
          .0055f * fe_showroom_vector_distance(part.eye, c.end.eye) / (2.2f / 60));
    fe_showroom_camera_update_shop(&c, 0, 30, 0, NULL, 3, neutral);
    check("return lens", c.current.fov, 32);
    check("yaw kept on return", c.lot_yaw, 60);
    check("steer kept on return", c.lot_steer, -20);
    c.current.eye[1] = -60;
    fe_showroom_camera_update_shop(&c, 1, 30, 0, NULL, 0, neutral);
    check("return cap", c.duration, 2.5f);

    /* The next view starts from wherever the last one had got to. */
    fe_showroom_camera_update_shop(&c, 1, 30, 0, NULL, 3, neutral);
    fe_showroom_camera_update_shop(&c, 1, 30, 1, &part, .1f, neutral);
    const FeShowroomPose at = c.current;
    fe_showroom_camera_update_shop(&c, 1, 30, 2, &(ShopView){.yaw = 1, .fov = 30, .target = {0, 5, 1}, .eye = {0, -4, 1}}, 0, neutral);
    check("next part starts in place", c.current.fov, at.fov);

    c.idle_row = 3;
    fe_showroom_camera_update(&c, 0, 0, dt, neutral);
    check("other rooms drop the part view", c.current.fov, 32);
    check("idle row survives", c.idle_row, 3);
    check("other rooms leave the shop", c.shop, 0);
    float offset[2];
    fe_showroom_arrival(0, 5.4f, offset);
    require("car arrives from the right, behind the eye", offset[0] > 4.6f && offset[1] < -8);
    fe_showroom_arrival(.5f, 5.4f, offset);
    check("car arrived x", offset[0], 0);
    check("car arrived y", offset[1], 0);
}

/* Every corner of a box must be in what the menus leave free: below the top
 * bar (151 of the menu's 480 lines) and above the buttons (430). */
static int in_free_area(const ShopView *v, const float box[6], float z, float aspect) {
    const float a = v->yaw * 3.14159265f / 180, forward[3] = {
        v->target[0] - v->eye[0], v->target[1] - v->eye[1], v->target[2] - v->eye[2]};
    const float flat = hypotf(forward[0], forward[1]), length = hypotf(flat, forward[2]);
    /* fe_showroom_draw's lens */
    const float across = tanf(atanf(1 / 3.1534307f) * v->fov / 32) * aspect * .75f;
    const float up = tanf(atanf(1 / 3.8433506f) * v->fov / 32);
    for (int i = 0; i < 8; i++) {
        float p[3], w[3];
        for (int k = 0; k < 3; k++) p[k] = box[(i >> k & 1) ? k + 3 : k];
        w[0] = cosf(a) * p[0] - sinf(a) * p[1] - v->eye[0];
        w[1] = 5.4f + sinf(a) * p[0] + cosf(a) * p[1] - v->eye[1];
        w[2] = z + p[2] - v->eye[2];
        const float depth = (w[0] * forward[0] + w[1] * forward[1] + w[2] * forward[2]) / length;
        const float x = (w[0] * forward[1] - w[1] * forward[0]) / flat / depth / across;
        const float y = (w[2] * flat - (w[0] * forward[0] + w[1] * forward[1]) / flat * forward[2]) / length / depth / up;
        const float line = 240 - 240 * y;
        if (depth <= 0 || fabsf(x) > 1 || line < 151 || line > 430) return 0;
    }
    return 1;
}

static void check_car_frames(const char *root) {
    static const int slots[] = {1, 2, 6, 7, 9, 11, 12, 13, 14, 15, 16, 27, 29, 32, 34, 52, 53, 54, 55, 56, 57, 58,
                                63, 64, 68, 69, 70, 71, 73, 93, 94, 95, 96, 153, 154, 155, 156, 157, 159, 160, 161, 162};
    static const float aspects[] = {4 / 3.f, 1.43f, 16 / 9.f};   /* 4:3 and wide iPads, 16:9 */
    int cars = 0, parts = 0, wholes = 0, lids = 0, roofs = 0;
    char path[1024];
    long glen = 0;
    snprintf(path, sizeof path, "%s/GLOBAL/GLOBALB.BUN", root);
    unsigned char *global = n2_read_file(path, &glen);
    require("GLOBALB", global != NULL);
    snprintf(path, sizeof path, "%s/CARS", root);
    DIR *dir = opendir(path);
    require("CARS", dir != NULL);
    for (struct dirent *e; (e = readdir(dir));) {
        if (e->d_name[0] == '.' || strlen(e->d_name) > 31) continue;
        const long record = n2_global_car_record(global, glen, e->d_name);
        if (record < 0) continue;
        long len = 0;
        snprintf(path, sizeof path, "%s/CARS/%s/GEOMETRY.BIN", root, e->d_name);
        unsigned char *data = n2_read_file(path, &len);
        if (!data) continue;
        long bytes = 0;
        snprintf(path, sizeof path, "%s/CARS/%s/PARTS_ANIMATIONS.bin", root, e->d_name);
        unsigned char *animations = n2_read_file(path, &bytes);
        static CarPanelAnimation panels;
        car_panel_load(&panels, animations, animations ? (size_t)bytes : 0, e->d_name, 0, 0, 0, !strcmp(e->d_name, "HUMMER"));
        free(animations);
        N2Scene car;
        n2_load_car(data, len, &car, NULL, 0, NULL);
        float all[6] = {1e30f, 1e30f, 1e30f, -1e30f, -1e30f, -1e30f}, box[6];
        int front = 0;
        for (int i = 0; i < car.count; i++) {
            front |= car.meshes[i].car_part == N2_PART_FRONT + 1;
            for (int v = 0; v < car.meshes[i].nverts; v++)
                for (int a = 0; a < 3; a++) {
                    all[a] = fminf(all[a], car.meshes[i].verts[v * 5 + a]);
                    all[a + 3] = fmaxf(all[a + 3], car.meshes[i].verts[v * 5 + a]);
                }
        }
        if (front) {   /* player cars; traffic has no parts */
            const int suv = fe_showroom_camera_class(global, glen, e->d_name);
            float wheel[4][16] = {{0}}, radius = 0;
            for (int k = 0; k < 4; k++) memcpy(wheel[k] + 12, global + record + 0x120 + 0x30 * k, 12);
            memcpy(&radius, global + record + 0x130 + 0x30, 4);
            require("right front wheel", wheel[1][12] > 0 && wheel[1][13] < 0 && radius > .2f && radius < .6f);
            const float z = .15f + radius - wheel[1][14];
            const ShopView whole = fe_showroom_whole_view(suv);
            cars++;
            for (unsigned s = 0; s < sizeof slots / sizeof *slots; s++)
                for (int vinyl = -1; vinyl < (slots[s] == 64 ? SHOP_VIEW_VINYLS : 0); vinyl++) {
                    const int boxed = fe_showroom_part_box(&car, data, len, slots[s] == 64 && !vinyl ? 52 : slots[s],
                                                           (const float (*)[16])wheel, radius, box);
                    float open[6];
                    memcpy(open, box, sizeof open);
                    const int upright = boxed && box[3] - box[0] < .6f * (box[5] - box[2]);
                    const int opens = boxed && (showroom_open_panels((unsigned)slots[s]) & 1u << CAR_TRUNK) &&
                        fe_showroom_open_box(&car, data, len, &panels.clip[CAR_TRUNK], open);
                    const ShopView fit = shop_view_fit(&whole, slots[s], vinyl, boxed ? box : NULL, opens ? open : NULL, all,
                                                       (const float[2]){0, 5.4f}, z);
                    float size;
                    shop_view_side(slots[s], vinyl, &size);
                    const int close = boxed && size >= 1.5f;
                    if (opens) {
                        const int roof = open[0] < all[0] - .5f;
                        if (roof) memcpy(box, open, sizeof box);
                        lids++;
                        roofs += roof;
                        require("SUV tailgates make a roof, other lids do not", roof == suv);
                        /* an upright tailgate stands level over the trunk */
                        require("view under a tailgate", !upright ||
                                fit.eye[2] - fit.target[2] < .2f * (fit.target[1] - fit.eye[1]));
                    }
                    for (int a = 0; a < 3; a++) {
                        if (in_free_area(&fit, close ? box : all, z, aspects[a])) continue;
                        fprintf(stderr, "%s slot %d vinyl %d: the %s leaves the free area at %.2f\n",
                                e->d_name, slots[s], vinyl, close ? "part" : "car", aspects[a]);
                        exit(1);
                    }
                    if (close) parts++;
                    else wholes++;
                }
        }
        n2_free_scene(&car);
        free(data);
    }
    closedir(dir);
    free(global);
    require("cars found", cars > 20);
    require("trunks open", lids > cars);
    require("tailgates open", roofs > 0);
    printf("own views: %d cars, %d with the whole car and %d with the part in the free area\n", cars, wholes, parts);
}

/* Left decals: the door is seen from behind, the quarter from the front. */
static void check_left_views(void) {
    const ShopView whole = fe_showroom_whole_view(0);
    const float car[6] = {-2.1f, -.95f, -.2f, 2.1f, .95f, 1.2f}, centre[2] = {0, 5.4f};
    const ShopView door = shop_view_fit(&whole, 55, -1, NULL, NULL, car, centre, .3f);
    const ShopView quarter = shop_view_fit(&whole, 57, -1, NULL, NULL, car, centre, .3f);
    require("left door from behind", door.yaw > 90 && door.yaw < 180);
    require("left quarter from the front", quarter.yaw > 180 && quarter.yaw < 270);
}

int main(void) {
    const float dt = 1.0f / 60.0f;
    const float origin[3] = {0}, end[3] = {3, 4, 0}, tiny[3] = {.001f, -.001f, .001f};
    check("vector tolerance", fe_showroom_vector_distance(origin, tiny), 0);
    check("Euclidean travel", fe_showroom_vector_distance(origin, end), 5);
    check("no travel", fe_showroom_duration(0, 0, 0, 0, dt, FE_SHOWROOM_MOVE_CAP), 0);
    check("requested duration", fe_showroom_duration(-10, 0, 0, 0, dt, FE_SHOWROOM_MOVE_CAP), .055f);
    check("FOV travel", fe_showroom_duration(0, -5, 0, .1996f, dt, FE_SHOWROOM_MOVE_CAP), .033f);
    check("frame delta", fe_showroom_duration(0, -5, 0, .1996f, dt * 2, FE_SHOWROOM_MOVE_CAP), .0165f);
    check("target travel", fe_showroom_duration(0, 0, 0, 5, dt, FE_SHOWROOM_MOVE_CAP), .75f);
    check("eye travel", fe_showroom_duration(0, 0, 5, 0, dt, FE_SHOWROOM_MOVE_CAP), .75f);
    check("duration cap", fe_showroom_duration(0, 0, 20, 0, dt, FE_SHOWROOM_MOVE_CAP), 2.5f);
    /* Scalar and vector travel take different zero-delta paths at
     * 0x44d1e0 and 0x4455f4 respectively. */
    check("zero delta scalar travel caps", fe_showroom_duration(0, 5, 0, 0, 0, FE_SHOWROOM_MOVE_CAP), 2.5f);
    check("zero delta vector travel is ignored", fe_showroom_duration(0, 0, 20, 20, 0, FE_SHOWROOM_MOVE_CAP), 0);
    check("instant move", fe_showroom_ease(0, 0), 1);
    check("before start", fe_showroom_ease(-1, 2), 0);
    check("start", fe_showroom_ease(0, 2), 0);
    check("quarter", fe_showroom_ease(.5f, 2), .14644661f);
    check("midpoint", fe_showroom_ease(1, 2), .5f);
    check("three quarters", fe_showroom_ease(1.5f, 2), .85355339f);
    check("end", fe_showroom_ease(2, 2), 1);
    check("after end", fe_showroom_ease(3, 2), 1);
    check("right drag", fe_showroom_spin_yaw(305.772888f, 4, dt), 307.772888f);
    check("left drag", fe_showroom_spin_yaw(305.772888f, -4, dt), 303.772888f);
    check("frame-scaled drag", fe_showroom_spin_yaw(100, 4, dt * 2), 104);
    check("idle holds turned pose", fe_showroom_spin_yaw(104, 0, 5), 104);
    /* 0x4a5e16–0x4a5e34 and 0x4d8a60–0x4d8a7a: signed
     * counts and frame time both affect the manual spin. */
    check("half-frame negative drag", fe_showroom_spin_yaw(100, -8, dt * .5f), 98);
    check("wrap above 360", fe_showroom_spin_yaw(359, 4, dt), 1);
    check("wrap below zero", fe_showroom_spin_yaw(1, -4, dt), 359);
    /* 0x4d8b2a–0x4d8b6e includes 360 in the upper correction and
     * leaves zero at the lower boundary. */
    check("wrap exactly 360", fe_showroom_spin_yaw(359, 2, dt), 0);
    check("keep exactly zero", fe_showroom_spin_yaw(1, -2, dt), 0);
    /* Retail makes one correction, even for unusually large input (0x4d8b2a–0x4d8b6e). */
    check("single positive wrap", fe_showroom_spin_yaw(100, 1600, dt), 540);
    check("single negative wrap", fe_showroom_spin_yaw(100, -1600, dt), -340);
    check("stationary frame finishes wrap", fe_showroom_spin_yaw(540, 0, dt), 180);
    check_step_boundary();
    check_gated_blend_clock();
    check_sim_clock();
    check_lot_entry();
    check_zoom();
    check_idle_cycle();
    check_class_change_during_preset();
    check_idle_half_turn();
    check_preset_path();
    check_idle_input();
    check_orbit_activity();
    check_vertical_orbit();
    check_view_turns();
    check_view_slots();
    check_view_table();
    check_shop_moves();
    const char *root = getenv("OPENUG2_DATA");
    check_left_views();
    if (root) check_car_frames(root);
    else puts("fe_showroom_camera_test: OPENUG2_DATA not set, car frames skipped");
    puts("fe_showroom_camera_test: PASS");
    return 0;
}

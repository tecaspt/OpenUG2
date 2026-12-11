#include "fe_showroom.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>

static void check(const char *name, float actual, float expected) {
    if (fabsf(actual - expected) <= .00001f) return;
    fprintf(stderr, "%s expected %.8f, got %.8f\n", name, expected, actual);
    exit(1);
}

static const FeShowroomLotInput neutral;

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

    fe_showroom_camera_update(&camera, 0, 1, camera.duration - dt, neutral);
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
    const float next_fov[] = {20, 30, 17, 33, 20, 30, 30};
    for (unsigned row = 0; row < sizeof next_fov / sizeof next_fov[0]; row++) {
        unsigned previous = cycle.idle_row;
        for (int frame = 0; frame < 185 && cycle.idle_row == previous; frame++)
            fe_showroom_camera_update(&cycle, 0, 1, .125f, neutral);
        check("advance to next enabled row", cycle.idle_row, (row + 2) % 7);
        check("preset order and wrap", cycle.end.fov, next_fov[row]);
    }

    fe_showroom_camera_update(&camera, 0, 0, dt, neutral);
    fe_showroom_camera_update(&camera, 0, 1, dt, neutral);
    check("reenter starts from first row", camera.idle_row, 0);
}

static void check_idle_input(void) {
    FeShowroomCamera camera = {0};
    FeShowroomLotInput input = {0};
    const float dt = .125f;
    fe_showroom_camera_update(&camera, 0, 1, dt, neutral);

    SDL_Event event = {.motion = {.type = SDL_MOUSEMOTION, .xrel = 20}};
    fe_showroom_lot_mouse_event(&input, &event);
    event.motion.state = SDL_BUTTON_RMASK;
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
    check("ordinary motion and right drag ignored", input.middle_dx, 0);
    check("horizontal and touch wheel ignored", input.wheel_delta, 0);
    fe_showroom_camera_update(&camera, 0, 1, dt, input);
    check("non-camera events leave timer running", (float)camera.idle_seconds, dt);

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

    fe_showroom_camera_update(&camera, 0, 1, dt, neutral);
    fe_showroom_camera_update(&camera, 1, 1, dt, neutral);
    check("class change preserves timer", (float)camera.idle_seconds, 2 * dt);
    camera.idle_seconds = 301;
    camera.step_seconds = 21;
    camera.elapsed = camera.duration;
    fe_showroom_camera_update(&camera, 1, 1, dt, neutral);
    check("preset refreshes timestamp", (float)camera.idle_seconds, 0);
    fe_showroom_camera_update(&camera, 1, 1, dt, (FeShowroomLotInput){.orbit_active = 1});
    check("orbit disarms", camera.idle_armed, 0);
    check("orbit restores base", camera.end.fov, 37);
    fe_showroom_camera_update(&camera, 1, 1, dt, (FeShowroomLotInput){.orbit_active = 1});
    check("held orbit keeps clock reset", (float)camera.idle_seconds, 0);
}

int main(void) {
    const float dt = 1.0f / 60.0f;
    const float origin[3] = {0}, end[3] = {3, 4, 0}, tiny[3] = {.001f, -.001f, .001f};
    check("vector tolerance", fe_showroom_vector_distance(origin, tiny), 0);
    check("Euclidean travel", fe_showroom_vector_distance(origin, end), 5);
    check("no travel", fe_showroom_duration(0, 0, 0, 0, dt), 0);
    check("requested duration", fe_showroom_duration(-10, 0, 0, 0, dt), .055f);
    check("FOV travel", fe_showroom_duration(0, -5, 0, .1996f, dt), .033f);
    check("frame delta", fe_showroom_duration(0, -5, 0, .1996f, dt * 2), .0165f);
    check("target travel", fe_showroom_duration(0, 0, 0, 5, dt), .75f);
    check("eye travel", fe_showroom_duration(0, 0, 5, 0, dt), .75f);
    check("duration cap", fe_showroom_duration(0, 0, 20, 0, dt), 2.5f);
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
    check("wrap above 360", fe_showroom_spin_yaw(359, 4, dt), 1);
    check("wrap below zero", fe_showroom_spin_yaw(1, -4, dt), 359);
    check_idle_cycle();
    check_idle_input();
    puts("fe_showroom_camera_test: PASS");
    return 0;
}

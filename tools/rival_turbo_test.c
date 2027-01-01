#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <string.h>
#include "rival_turbo.h"
#define NEAR(a,b) assert(fabsf((a)-(b)) < .0001f)
int main(void) {
    RivalTurboInput input = {0}; float torque = -1;
    assert(rival_turbo_input_step(&input, 1, &torque)); NEAR(torque, 50.f/3);
    assert(rival_turbo_input_step(&input, 1, &torque)); NEAR(torque, 50);
    assert(rival_turbo_input_step(&input, 1, &torque)); NEAR(torque, 250.f/3);
    assert(rival_turbo_input_step(&input, 0, &torque)); NEAR(torque, 250.f/3);
    RivalTurboInput saved = input; torque = -1;
    assert(!rival_turbo_input_step(&input, 2, &torque)); assert(!memcmp(&input, &saved, sizeof input) && torque == -1);
    assert(!rival_turbo_input_override(&input, NAN, &torque)); assert(torque == -1);
    input = (RivalTurboInput){0};
    assert(rival_turbo_input_step(&input, 1, &torque));
    assert(rival_turbo_input_override(&input, input.raw, &torque)); NEAR(torque, 50);
    assert(rival_turbo_input_step(&input, 1, &torque));
    assert(rival_turbo_input_override(&input, input.raw, &torque)); NEAR(torque, 100);
    assert(rival_turbo_input_step(&input, 0, &torque)); NEAR(torque, 250.f/3);
    assert(rival_turbo_input_step(&input, 0, &torque)); NEAR(torque, 50);
    assert(rival_turbo_input_step(&input, 0, &torque)); NEAR(torque, 50.f/3);
    assert(rival_turbo_input_override(&input, 40, &torque)); NEAR(torque, 40); NEAR(input.raw, 0);
    assert(rival_turbo_input_step(&input, 0, &torque)); NEAR(torque, 80.f/3);
    RivalTurbo s = {0}; RivalTurboFrame f = {0};
    for (int i = 0; i < 80; i++) assert(rival_turbo_step(&s, 100, 1000, 100, 0, 0, .016f, &f));
    NEAR(f.share, .4f); assert(s.state == 1);
    for (int i = 0; i < 80; i++) assert(rival_turbo_step(&s, 100, 1100, 100, 0, 0, .016f, &f));
    NEAR(f.share, 1); assert(rival_turbo_step(&s, 20, 1100, 20, 0, 0, .016f, &f));
    assert(!f.release_start && s.state == 1); NEAR(f.share, 39.5f/40);
    assert(rival_turbo_step(&s, 19, 6100, 0, 0, 0, .016f, &f));
    assert(f.release_start && f.high_release && f.held_rpm == 6100 && s.state == 2);
    NEAR(f.held_share, 39.f/40); NEAR(f.share, 0); NEAR(f.envelope, 1);
    assert(rival_turbo_step(&s, 100, 1100, 100, 1, 0, .1f, &f)); NEAR(f.envelope, 1); assert(!f.release_start);
    assert(rival_turbo_step(&s, 100, 1100, 100, 0, 0, .03f, &f)); NEAR(f.envelope, 1); assert(s.fading);
    assert(rival_turbo_step(&s, 100, 1100, 100, 0, 0, .05f, &f)); NEAR(f.envelope, 2.f/3);
    assert(rival_turbo_step(&s, 100, 1100, 0, 0, 0, .1f, &f)); assert(s.state == 0); NEAR(f.envelope, 0);
    assert(rival_turbo_step(&s, 100, 1100, 0, 0, 0, 0, &f) && s.state == 1);
    assert(rival_turbo_step(&s, 0, 1100, 0, 0, 0, 0, &f) && !f.high_release);
    assert(rival_turbo_step(&s, 0, 1100, 0, 0, 1, 0, &f) && s.state == 0);
    RivalTurbo before = s; RivalTurboFrame frame = f;
    assert(!rival_turbo_step(&s, NAN, 1000, 0, 0, 0, 0, &f));
    assert(!memcmp(&s, &before, sizeof s) && !memcmp(&f, &frame, sizeof f));
    assert(!rival_turbo_step(&s, 0, -1, 0, 0, 0, 0, &f));
    assert(!rival_turbo_step(&s, 0, 1000, INFINITY, 0, 0, 0, &f));
    s = (RivalTurbo){0}; assert(rival_turbo_step(&s, 0, 0, 0, 0, 0, 0, &f)); NEAR(f.share, 0);
    return 0;
}

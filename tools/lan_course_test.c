#include "lan_course.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static WRace course(int kind, int laps) {
    WRace r = {0};
    r.kind = kind;
    r.active = 1;
    r.maxlaps = laps;
    r.ngate = 3;
    for (int i = 0; i < r.ngate; i++) {
        r.gate[i] = (WGate){.x = 10.0f * i, .dx = 1, .dy = 0, .half = 4};
    }
    return r;
}

static LanCrossing cross(unsigned number, unsigned tick, float x0, float x1) {
    return (LanCrossing){.number = number, .tick = tick,
                         .from = {x0, 0}, .to = {x1, 0}};
}

static void circuit_and_finish_tick(void) {
    WRace src = course(N2_RACE_CIRCUIT, 2);
    LanCourse c;
    assert(lan_course_begin(&c, &src, 1, 5, 0));
    assert(c.race.lap == 1 && c.race.next == 1 && c.number == 0 && c.tick == 0);

    LanCrossing e = cross(1, 10, 9, 11);
    assert(lan_course_cross(&c, &e, 10) == 1);
    assert(c.race.next == 2 && !c.race.finished && c.tick == 10 && c.number == 1);

    e = cross(2, 20, 19, 21);
    assert(lan_course_cross(&c, &e, 20) == 1);
    assert(c.race.next == 0 && !c.race.finished);

    e = cross(3, 30, -1, 1);
    assert(lan_course_cross(&c, &e, 30) == 1);
    assert(c.race.lap == 2 && c.race.next == 1 && !c.race.finished);

    LanCourse previous = c;
    assert(lan_course_cross(&c, &e, 30) == 0);
    assert(memcmp(&c, &previous, sizeof c) == 0);
    e = cross(4, 40, 9, 11);
    assert(lan_course_cross(&c, &e, 40) == 1);
    e = cross(5, 50, 19, 21);
    assert(lan_course_cross(&c, &e, 50) == 1);
    e = cross(6, 60, -1, 1);
    assert(lan_course_cross(&c, &e, 60) == 2);
    assert(c.race.finished && c.race.lap == 2 && c.race.next == 1);
    assert(c.tick == 60 && c.number == 6);
    LanCourse frozen = c;
    e = cross(7, 70, 9, 11);
    assert(lan_course_cross(&c, &e, 70) == -1);
    assert(memcmp(&c, &frozen, sizeof c) == 0);
}

static void point_to_point_and_reverse(void) {
    WRace src = course(N2_RACE_SPRINT, 1);
    LanCourse c;
    assert(lan_course_begin(&c, &src, 0, 5, 0));
    LanCrossing e = cross(1, 10, 9, 11);
    assert(lan_course_cross(&c, &e, 10) == 1 && c.race.next == 2);
    e = cross(2, 20, 19, 21);
    assert(lan_course_cross(&c, &e, 20) == 2);
    assert(c.race.finished && c.race.lap == 1 && c.tick == 20);

    src = course(N2_RACE_DRAG, 1);
    assert(lan_course_begin(&c, &src, 0, 5, 0));
    e = cross(1, 15, 9, 11);
    assert(lan_course_cross(&c, &e, 15) == 1 && c.race.next == 2);
    e = cross(2, 25, 19, 21);
    assert(lan_course_cross(&c, &e, 25) == 2 && c.race.finished);

    src = course(N2_RACE_URL, 1);
    for (int i = 0; i < src.ngate; i++) {
        src.gate[i].x = -10.0f * i;
        src.gate[i].dx = -1;
    }
    assert(lan_course_begin(&c, &src, 1, -5, 0));
    e = cross(1, 10, -9, -11);
    assert(lan_course_cross(&c, &e, 10) == 1 && c.race.next == 2);
    e = cross(2, 20, -19, -21);
    assert(lan_course_cross(&c, &e, 20) == 1 && c.race.next == 0);
    e = cross(3, 30, 1, -1);
    assert(lan_course_cross(&c, &e, 30) == 2 && c.race.finished);
}

static void delay_and_invalid_reports(void) {
    WRace src = course(N2_RACE_STREETX, 1);
    LanCourse c;
    assert(lan_course_begin(&c, &src, 1, 5, 0));
    LanCrossing e = cross(1, 10, 9, 11);
    LanCourse frozen = c;
    assert(lan_course_cross(&c, &e, 9) == 0);
    assert(memcmp(&c, &frozen, sizeof c) == 0);
    LanCrossing wrong_gate = cross(1, 11, 19, 21);
    assert(lan_course_cross(&c, &wrong_gate, 20) == -1);
    assert(memcmp(&c, &frozen, sizeof c) == 0);
    assert(lan_course_cross(&c, &e, 10) == 1);

    frozen = c;
    assert(lan_course_cross(&c, &e, 11) == 0);
    assert(memcmp(&c, &frozen, sizeof c) == 0);
    LanCrossing gap = cross(3, 12, 19, 21);
    assert(lan_course_cross(&c, &gap, 20) == 0);
    assert(memcmp(&c, &frozen, sizeof c) == 0);

    LanCrossing backwards = cross(2, 11, 21, 19);
    assert(lan_course_cross(&c, &backwards, 20) == -1);
    assert(memcmp(&c, &frozen, sizeof c) == 0);
    LanCrossing correct = cross(2, 11, 19, 21);
    assert(lan_course_cross(&c, &correct, 20) == 1);

    frozen = c;
    LanCrossing bad = cross(3, 21, -1, 1);
    bad.to[1] = NAN;
    assert(lan_course_cross(&c, &bad, 21) == -1);
    assert(memcmp(&c, &frozen, sizeof c) == 0);
    bad = cross(3, 21, -1, 1);
    bad.tick = 11;
    assert(lan_course_cross(&c, &bad, 21) == -1);
    assert(memcmp(&c, &frozen, sizeof c) == 0);
}

static void invalid_courses(void) {
    LanCourse out;
    memset(&out, 0xa5, sizeof out);
    LanCourse frozen = out;
    WRace src = course(-1, 2);
    assert(!lan_course_begin(&out, &src, 1, 5, 0));
    assert(memcmp(&out, &frozen, sizeof out) == 0);
    src = course(N2_RACE_CIRCUIT, 2);
    src.active = 0;
    assert(!lan_course_begin(&out, &src, 1, 5, 0));
    assert(memcmp(&out, &frozen, sizeof out) == 0);
    src = course(N2_RACE_CIRCUIT, 2);
    src.ngate = 0;
    assert(!lan_course_begin(&out, &src, 1, 5, 0));
    assert(memcmp(&out, &frozen, sizeof out) == 0);
    src = course(N2_RACE_CIRCUIT, 2);
    src.gate[1].half = 0;
    assert(!lan_course_begin(&out, &src, 1, 5, 0));
    assert(memcmp(&out, &frozen, sizeof out) == 0);
    src = course(N2_RACE_DRAG, 2);
    src.gate[1].dx = NAN;
    assert(!lan_course_begin(&out, &src, 1, 5, 0));
    assert(memcmp(&out, &frozen, sizeof out) == 0);
    src = course(N2_RACE_CIRCUIT, 0);
    assert(!lan_course_begin(&out, &src, 1, 5, 0));
    assert(memcmp(&out, &frozen, sizeof out) == 0);
    src = course(N2_RACE_CIRCUIT, 2);
    assert(!lan_course_begin(&out, &src, 2, 5, 0));
    assert(memcmp(&out, &frozen, sizeof out) == 0);
    src = course(N2_RACE_SPRINT, 2);
    assert(!lan_course_begin(&out, &src, 0, 5, 0));
    src = course(N2_RACE_CIRCUIT, LAN_COURSE_LAPS + 1);
    assert(!lan_course_begin(&out, &src, 1, 5, 0));
    assert(memcmp(&out, &frozen, sizeof out) == 0);
}

static void longest_race(void) {
    WRace src = course(N2_RACE_CIRCUIT, LAN_COURSE_LAPS);
    src.ngate = WORLD_MAXGATE;
    for (int k = 0; k < WORLD_MAXGATE; k++)
        src.gate[k] = (WGate){.x = k * 10.f, .dx = 1, .half = 4};
    LanCourse c;
    assert(lan_course_begin(&c, &src, 1, 0, 0));
    unsigned last = WORLD_MAXGATE * LAN_COURSE_LAPS;
    for (unsigned number = 1; number <= last; number++) {
        float x = 10.f * (number % WORLD_MAXGATE);
        LanCrossing e = cross(number, number * 60, x - 1, x + 1);
        assert(lan_course_cross(&c, &e, e.tick) == (number == last ? 2 : 1));
        assert(c.number == number && c.tick == e.tick);
    }
    LanCourse frozen = c;
    LanCrossing e = cross(LAN_CROSSING_LIMIT + 1, c.tick + 1, 9, 11);
    assert(lan_course_cross(&c, &e, e.tick) == -1);
    assert(memcmp(&c, &frozen, sizeof c) == 0);
}

int main(void) {
    circuit_and_finish_tick();
    point_to_point_and_reverse();
    delay_and_invalid_reports();
    invalid_courses();
    longest_race();
    puts("lan-course-test: PASS");
    return 0;
}

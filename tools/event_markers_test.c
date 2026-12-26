#include <assert.h>
#include <stdio.h>
#include "event_markers.h"
int main(void) {
    assert(event_family(1, 2, N2_RACE_DRAG) == EVENT_SUV);
    assert(event_family(0, 2, N2_RACE_DRAG) == EVENT_URL);
    assert(event_family(0, 3, N2_RACE_CIRCUIT) == EVENT_CIRCUIT);
    assert(event_family(0, 3, N2_RACE_DRAG) == EVENT_DRAG);
    assert(event_family(0, 3, N2_RACE_STREETX) == EVENT_STREET);
    assert(event_family(0, 3, N2_RACE_DRIFT) == EVENT_DRIFT);
    assert(event_family(0, 3, N2_RACE_SPRINT) == EVENT_SPRINT);
    assert(event_family(0, 3, N2_RACE_UNKNOWN) == -1);
    EventChoice c[EVENT_FAMILIES]; const float car[3] = { 10, 20, 900 };
    event_choices_init(c);
    event_choose(c, EVENT_DRAG, 1, 210, 20, car);
    assert(c[EVENT_DRAG].index == -1);
    event_choose(c, EVENT_DRAG, 2, 209, 20, car);
    event_choose(c, EVENT_DRAG, 3, 110, 20, car);
    event_choose(c, EVENT_DRAG, 4, 160, 20, car);
    event_choose(c, EVENT_DRIFT, 5, 10, 21, car);
    assert(c[EVENT_DRAG].index == 3 && c[EVENT_DRIFT].index == 5);
    puts("event_markers_test: passed");
    return 0;
}

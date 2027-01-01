#include "lan_progress.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

static void record_ok(LanProgress *q, uint32_t tick, float x) {
    assert(lan_progress_record(q, tick, x, 0.0f, x + 1.0f, 0.0f));
}

int main(void) {
    LanProgress q = {0};
    assert(lan_progress_next(&q) == NULL);
    assert(!lan_progress_ack(&q, 1));

    record_ok(&q, 10, 0.0f);
    const LanCrossing *first = lan_progress_next(&q);
    assert(first && first->number == 1 && first->tick == 10);
    assert(lan_progress_next(&q) == first); /* retransmit until ACK */
    record_ok(&q, 11, 2.0f);               /* queue while one is pending */
    assert(lan_progress_next(&q)->number == 1);
    assert(!lan_progress_ack(&q, 0));      /* stale */
    assert(!lan_progress_ack(&q, 2));      /* future, not oldest */
    assert(lan_progress_next(&q)->number == 1);
    assert(lan_progress_ack(&q, 1));
    assert(lan_progress_next(&q)->number == 2);
    assert(lan_progress_ack(&q, 2));
    assert(lan_progress_next(&q) == NULL);

    /* Invalid records leave count, ack and the next event unchanged. */
    record_ok(&q, 20, 4.0f);
    LanProgress before = q;
    assert(!lan_progress_record(&q, 20, 0, 0, 1, 0));
    assert(!lan_progress_record(&q, 19, 0, 0, 1, 0));
    assert(!lan_progress_record(&q, 0, 0, 0, 1, 0));
    assert(!lan_progress_record(&q, 21, NAN, 0, 1, 0));
    assert(!lan_progress_record(&q, 21, 0, 0, INFINITY, 0));
    assert(!lan_progress_record(&q, 21, 100001.0f, 0, 1, 0));
    assert(!lan_progress_record(&q, 21, 0, 0, -100001.0f, 0));
    assert(q.count == before.count && q.ack == before.ack);
    assert(lan_progress_next(&q)->number == before.ack + 1);

    /* Fill all slots, drain them in order, then ensure reset starts at 1. */
    LanProgress full = {0};
    for (uint32_t i = 1; i <= LAN_CROSSING_LIMIT; ++i)
        record_ok(&full, i, (float)i);
    assert(full.count == LAN_CROSSING_LIMIT && full.ack == 0);
    LanProgress full_before = full;
    assert(!lan_progress_record(&full, LAN_CROSSING_LIMIT + 1, 0, 0, 1, 0));
    assert(full.count == full_before.count && full.ack == full_before.ack);
    for (uint32_t i = 1; i <= LAN_CROSSING_LIMIT; ++i) {
        const LanCrossing *event = lan_progress_next(&full);
        assert(event && event->number == i && event->tick == i);
        assert(lan_progress_ack(&full, i));
    }
    assert(lan_progress_next(&full) == NULL);
    full = (LanProgress){0};
    record_ok(&full, 1, 0.0f);
    assert(lan_progress_next(&full)->number == 1);

    puts("lan_progress_test: PASS");
    return 0;
}

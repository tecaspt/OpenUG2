#include "lan_drift.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static LanDriftSample sample(uint32_t tick) {
    LanDriftSample s={0};
    s.speed=(float)tick*.125f;
    s.angle=(tick&1)?-.25f:.25f;
    s.impulse=(float)(tick%17)*.0625f;
    s.wheels=(uint8_t)(tick%5);
    s.negative=(uint8_t)(tick&1);
    s.recovery=(uint8_t)(tick%19==0);
    s.crossed=(uint8_t)(tick%11==0);
    if(s.crossed) {
        s.from[0]=(float)tick*.25f;s.from[1]=-0.0f;
        s.to[0]=s.from[0]+.5f;s.to[1]=1.25f;
    }
    return s;
}

static void check_sample(const LanDriftSample *actual,uint32_t tick) {
    LanDriftSample expected=sample(tick);
    assert(actual);
    assert(!memcmp(&actual->speed,&expected.speed,sizeof expected.speed));
    assert(!memcmp(&actual->angle,&expected.angle,sizeof expected.angle));
    assert(!memcmp(&actual->impulse,&expected.impulse,sizeof expected.impulse));
    assert(!memcmp(actual->from,expected.from,sizeof expected.from));
    assert(!memcmp(actual->to,expected.to,sizeof expected.to));
    assert(actual->wheels==expected.wheels && actual->negative==expected.negative);
    assert(actual->recovery==expected.recovery && actual->crossed==expected.crossed);
}

static void validity(void) {
    const float pi=0x1.921fb6p+1f;
    LanDriftProfile p={100,0};
    assert(!lan_drift_profile_valid(NULL) && lan_drift_profile_valid(&p));
    p.vehicle_class=3;assert(lan_drift_profile_valid(&p));
    p.vehicle_class=4;assert(!lan_drift_profile_valid(&p));
    p.vehicle_class=-1;assert(!lan_drift_profile_valid(&p));
    p.vehicle_class=0;p.reference_speed=0;assert(!lan_drift_profile_valid(&p));
    p.reference_speed=NAN;assert(!lan_drift_profile_valid(&p));
    p.reference_speed=INFINITY;assert(!lan_drift_profile_valid(&p));

    LanDriftSample s=sample(1);
    assert(!lan_drift_sample_valid(NULL));
    s.angle=pi;assert(lan_drift_sample_valid(&s));
    s.angle=-pi;assert(lan_drift_sample_valid(&s));
    s.angle=nextafterf(pi,INFINITY);assert(!lan_drift_sample_valid(&s));
    s.angle=NAN;assert(!lan_drift_sample_valid(&s));
    s=sample(1);s.speed=-1;assert(!lan_drift_sample_valid(&s));
    s.speed=INFINITY;assert(!lan_drift_sample_valid(&s));
    s=sample(1);s.impulse=-1;assert(!lan_drift_sample_valid(&s));
    s.impulse=NAN;assert(!lan_drift_sample_valid(&s));
    s=sample(1);s.wheels=5;assert(!lan_drift_sample_valid(&s));
    s=sample(1);s.negative=2;assert(!lan_drift_sample_valid(&s));
    s=sample(1);s.recovery=2;assert(!lan_drift_sample_valid(&s));
    s=sample(1);s.crossed=2;assert(!lan_drift_sample_valid(&s));
    s=sample(11);s.from[1]=NAN;assert(!lan_drift_sample_valid(&s));
    s=sample(11);s.to[0]=100001;assert(!lan_drift_sample_valid(&s));
    s.crossed=0;assert(lan_drift_sample_valid(&s));
}

static void full_and_wrap(void) {
    LanDriftQueue q={0},before;
    LanDriftSample s=sample(1);
    assert(!lan_drift_record(NULL,1,&s));
    assert(!lan_drift_pending(NULL,1) && !lan_drift_ack(NULL,1));
    assert(!lan_drift_record(&q,0,&s) && !lan_drift_record(&q,2,&s));
    assert(!lan_drift_ack(&q,1));
    memcpy(&before,&q,sizeof q);
    s.speed=NAN;assert(!lan_drift_record(&q,1,&s));
    assert(!memcmp(&before,&q,sizeof q));
    for(uint32_t tick=1;tick<=LAN_DRIFT_PENDING;tick++) {
        s=sample(tick);assert(lan_drift_record(&q,tick,&s));
    }
    memcpy(&before,&q,sizeof q);
    s=sample(LAN_DRIFT_PENDING+1);
    assert(!lan_drift_record(&q,LAN_DRIFT_PENDING+1,&s));
    assert(!memcmp(&before,&q,sizeof q));
    assert(!lan_drift_ack(&q,0) && !lan_drift_ack(&q,LAN_DRIFT_PENDING+1));
    for(uint32_t tick=1;tick<=LAN_DRIFT_PENDING;tick++)
        check_sample(lan_drift_pending(&q,tick),tick);
    assert(lan_drift_ack(&q,256));
    assert(!lan_drift_pending(&q,256));
    for(uint32_t tick=LAN_DRIFT_PENDING+1;tick<=LAN_DRIFT_PENDING+256;tick++) {
        s=sample(tick);assert(lan_drift_record(&q,tick,&s));
    }
    for(uint32_t tick=257;tick<=LAN_DRIFT_PENDING+256;tick++)
        check_sample(lan_drift_pending(&q,tick),tick);
    assert(lan_drift_ack(&q,q.count));
    assert(!lan_drift_pending(&q,q.count) && !lan_drift_ack(&q,q.count));
    q.count=q.ack=UINT32_MAX;
    memcpy(&before,&q,sizeof q);
    assert(!lan_drift_record(&q,0,&s));
    assert(!memcmp(&before,&q,sizeof q));
    q.count=10;q.ack=11;
    assert(!lan_drift_record(&q,11,&s) && !lan_drift_pending(&q,11));
    assert(!lan_drift_ack(&q,11));
}

static void batches(void) {
    LanDriftQueue q={0};
    uint32_t host=0,delivered_ack=0;
    /* Two observations per update. Hold acknowledgements while the host
     * receives overlapping batches, then let the sender catch up. */
    for(uint32_t update=1;update<=600;update++) {
        for(int i=0;i<2;i++) {
            uint32_t tick=q.count+1;LanDriftSample s=sample(tick);
            assert(lan_drift_record(&q,tick,&s));
        }
        if(update<=20 || update>50) {
            uint32_t end=q.ack+LAN_DRIFT_BATCH;
            if(end>q.count)end=q.count;
            for(uint32_t tick=q.ack+1;tick<=end;tick++) {
                check_sample(lan_drift_pending(&q,tick),tick);
                if(tick==host+1)host=tick;
                else assert(tick<=host); /* retransmitted observation */
            }
        }
        if(update%7==0 && update>50) {
            if(delivered_ack>q.ack)assert(lan_drift_ack(&q,delivered_ack));
            delivered_ack=host;
        }
    }
    while(q.ack<q.count) {
        uint32_t end=q.ack+LAN_DRIFT_BATCH;
        if(end>q.count)end=q.count;
        for(uint32_t tick=q.ack+1;tick<=end;tick++) {
            check_sample(lan_drift_pending(&q,tick),tick);
            if(tick==host+1)host=tick;
            else assert(tick<=host);
        }
        assert(lan_drift_ack(&q,host));
    }
    assert(host==1200 && q.count==q.ack);
}

int main(void) {
    validity();full_and_wrap();batches();
    puts("lan_drift_test: PASS");return 0;
}

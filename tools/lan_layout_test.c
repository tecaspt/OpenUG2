#include "lan_course.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static WRace course(int kind,int laps,int count) {
    WRace r={0};
    r.kind=kind;r.active=1;r.maxlaps=laps;r.ngate=count;
    for(int i=0;i<count;i++) {
        r.gate[i]=(WGate){.x=10.f*i,.y=-3.f*i,.dx=0.6f,.dy=0.8f,
                          .half=4.f+i,.node=100+i,.course_segment=200+i};
    }
    r.grid[0][0]=42;r.next=2;r.lap=1;r.ev=17;
    return r;
}

static void copy_and_preserve(void) {
    WRace host=course(N2_RACE_CIRCUIT,3,WORLD_MAXGATE);
    WRace guest=course(N2_RACE_CIRCUIT,3,WORLD_MAXGATE);
    for(int i=0;i<guest.ngate;i++) {
        guest.gate[i].x+=20;guest.gate[i].half+=2;
        guest.gate[i].node+=1000;guest.gate[i].course_segment+=2000;
    }
    guest.grid[0][0]=-12;guest.next=7;guest.ev=23;
    WRace expected=guest;
    for(int i=0;i<expected.ngate;i++) {
        WGate *d=&expected.gate[i];const WGate *s=&host.gate[i];
        d->x=s->x;d->y=s->y;d->dx=s->dx;d->dy=s->dy;d->half=s->half;
    }
    LanLayout wire;
    assert(lan_course_export(&wire,&host,1));
    assert(wire.count==WORLD_MAXGATE && wire.circuit==1 && lan_layout_valid(&wire));
    assert(lan_course_apply(&guest,1,&wire));
    assert(!memcmp(&guest,&expected,sizeof guest));
    LanLayout roundtrip;
    assert(lan_course_export(&roundtrip,&guest,1));
    assert(lan_layout_matches(&wire,&roundtrip));
    roundtrip.gate[WORLD_MAXGATE-1].half+=1;
    assert(!lan_layout_matches(&wire,&roundtrip));
}

static void rejected_layouts(void) {
    WRace race=course(N2_RACE_SPRINT,1,3),before=race;
    LanLayout good;
    assert(lan_course_export(&good,&race,0));
    assert(!lan_layout_valid(NULL));
    assert(!lan_course_apply(NULL,0,&good));
    assert(!lan_course_apply(&race,0,NULL));
#define REJECT(change) do { \
    LanLayout bad=good; change; \
    assert(!lan_layout_valid(&bad)); \
    assert(!lan_course_apply(&race,0,&bad)); \
    assert(!memcmp(&race,&before,sizeof race)); \
} while(0)
    REJECT(bad.count=0);
    REJECT(bad.count=LAN_LAYOUT_GATES+1);
    REJECT(bad.circuit=2);
    REJECT(bad.gate[1].x=NAN);
    REJECT(bad.gate[1].y=INFINITY);
    REJECT(bad.gate[1].x=100001.f);
    REJECT(bad.gate[1].dx=NAN);
    REJECT(bad.gate[1].dy=INFINITY);
    REJECT(bad.gate[1].dx=0;bad.gate[1].dy=0);
    REJECT(bad.gate[1].half=0);
    REJECT(bad.gate[1].dx=2.f);
    REJECT(bad.gate[1].dx=0.f;bad.gate[1].dy=FLT_MIN);
    REJECT(bad.gate[1].half=-1);
    REJECT(bad.gate[1].half=INFINITY);
    REJECT(bad.gate[1].half=100001.f);
#undef REJECT
    LanLayout other=good;other.count=2;
    assert(!lan_layout_matches(&good,&other));
    assert(lan_layout_valid(&other) && !lan_course_apply(&race,0,&other));
    other=good;other.circuit=1;
    assert(!lan_layout_matches(&good,&other));
    assert(lan_layout_valid(&other) && !lan_course_apply(&race,0,&other));
    assert(!lan_course_apply(&race,1,&good));
    assert(!memcmp(&race,&before,sizeof race));
    other=good;other.gate[good.count].x=123;
    assert(lan_layout_matches(&good,&other));
    /* Existing transport position bounds are inclusive. */
    other=good;other.gate[0]=(LanGate){100000.f,-100000.f,1,0,100000.f};
    assert(lan_layout_valid(&other));
    assert(lan_course_apply(&race,0,&other));
}

static void rejected_races(void) {
    WRace good=course(N2_RACE_URL,1,3);
    LanLayout out;memset(&out,0xa5,sizeof out);LanLayout before=out;
    assert(!lan_course_export(NULL,&good,0));
    assert(!lan_course_export(&out,NULL,0));
#define REJECT(change,mode) do { \
    WRace bad=good; change; \
    assert(!lan_course_export(&out,&bad,mode)); \
    assert(!memcmp(&out,&before,sizeof out)); \
} while(0)
    REJECT(bad.active=0,0);
    REJECT(bad.ngate=0,0);
    REJECT(bad.ngate=WORLD_MAXGATE+1,0);
    REJECT(bad.maxlaps=0,0);
    REJECT(bad.maxlaps=LAN_COURSE_LAPS+1,1);
    REJECT(bad.maxlaps=2,0);
    REJECT(bad.kind=-1,0);
    REJECT(bad.kind=N2_RACE_URL,2);
    REJECT(bad.gate[2].half=NAN,0);
#undef REJECT
    const int modes[]={N2_RACE_CIRCUIT,N2_RACE_SPRINT,N2_RACE_DRAG,N2_RACE_URL,N2_RACE_STREETX,N2_RACE_DRIFT};
    for(unsigned i=0;i<sizeof modes/sizeof modes[0];i++) {
        good.kind=modes[i];assert(lan_course_export(&out,&good,0));
    }
}

int main(void) {
    copy_and_preserve();rejected_layouts();rejected_races();
    puts("lan_layout_test: PASS");return 0;
}

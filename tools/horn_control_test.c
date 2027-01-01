#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "horn_control.h"

static float radians(float degrees) { return degrees*(3.14159265358979323846f/180.f); }

static TrafficLocal local(float x, float y, float z, float speed, float angle) {
    TrafficLocal p = {.pos={x,y,z},.forward={cosf(angle),sinf(angle),0},.speed=speed};
    return p;
}

static TrafficCar car(float x, float y, float angle) {
    TrafficCar c = {{x,y,0},{cosf(angle),sinf(angle)}};
    return c;
}

static void eligibility_checks(void) {
    TrafficLocal p = local(0,0,0,20,0);
    TrafficCar c = car(-10,0,radians(30));
    assert(horn_eligible(&c,&p,1,0));

    p.speed = 15.f;
    assert(!horn_eligible(&c,&p,1,0));
    p.speed = -40.f;
    assert(!horn_eligible(&c,&p,1,0));
    p.speed = nextafterf(15.f,INFINITY);
    assert(horn_eligible(&c,&p,1,0));

    p.speed = 20.f;
    c.pos[0] = -20.f;
    assert(horn_eligible(&c,&p,1,0));
    c.pos[0] = -20.01f;
    assert(!horn_eligible(&c,&p,1,0));
    c.pos[0] = -1.f;
    c.pos[2] = 19.9f;
    assert(horn_eligible(&c,&p,1,0));
    c.pos[2] = 20.1f;
    assert(!horn_eligible(&c,&p,1,0));

    c.pos[0] = -10.f;
    c.pos[2] = 0.f;
    c.velocity[0] = 1.f;
    c.velocity[1] = 0.f;
    p.forward[0] = 1.f;
    p.forward[1] = 0.f;
    p.forward[2] = 0.f;
    assert(!horn_eligible(&c,&p,1,0)); /* Fails the player-forward angle. */
    c.velocity[0] = cosf(radians(45));
    c.velocity[1] = sinf(radians(45));
    assert(!horn_eligible(&c,&p,1,0)); /* Fails the motion-toward-player angle. */

    p.forward[0] = p.forward[1] = 0.f;
    p.forward[2] = 1.f;
    c = car(-10,0,0);
    assert(horn_eligible(&c,&p,1,0)); /* The player direction keeps its vertical component. */
    p.forward[0] = 1.f;
    p.forward[2] = 0.f;

    /* A stopped car uses +X for its motion direction. */
    c = car(-10,0,radians(30));
    c.velocity[0] = c.velocity[1] = 0;
    assert(!horn_eligible(&c,&p,1,0));

    p.forward[0]=-1;
    assert(horn_eligible(&c,&p,1,0));
    c.pos[0]=10;
    assert(!horn_eligible(&c,&p,1,0));

    /* The closest local determines angle and distance, while the first local owns speed. */
    TrafficLocal locals[2] = {local(0,0,0,20,0),local(100,0,0,100,0)};
    c = car(-10,0,radians(30));
    assert(horn_eligible(&c,locals,2,0));
    locals[1] = local(-9,0,0,100,radians(30));
    assert(!horn_eligible(&c,locals,2,0));
    locals[1] = local(-9,0,0,0,0);
    assert(horn_eligible(&c,locals,2,0));
    locals[0].speed = 15.f;
    assert(!horn_eligible(&c,locals,2,0));
    assert(!horn_eligible(&c,NULL,1,0));
    assert(!horn_eligible(NULL,locals,1,0));
    assert(!horn_eligible(&c,locals,3,0));
    assert(!horn_eligible(&c,locals,0,0));
}

static void angles(void) {
    TrafficLocal p=local(0,0,0,20,0);
    TrafficCar c=car(-10,0,radians(39.99f));
    assert(horn_eligible(&c,&p,1,0));
    c=car(-10,0,radians(40));
    assert(!horn_eligible(&c,&p,1,0));
    c=car(-10,0,radians(19.99f));
    assert(!horn_eligible(&c,&p,1,0));
    c=car(-10,0,radians(20));
    assert(horn_eligible(&c,&p,1,0));
    c=car(-10,0,radians(114.99f));
    assert(horn_eligible(&c,&p,1,1));
    c=car(-10,0,radians(115.01f));
    assert(!horn_eligible(&c,&p,1,1));
    c.velocity[1]=NAN;
    assert(!horn_eligible(&c,&p,1,1));
}

static void started_slot(const HornSlot *v) {
    assert(v->patch >= 5 && v->patch <= 7);
    assert(v->duration >= 1.2f && v->duration <= 4.f);
    assert(v->gain == 1.f && v->release == 0.f && !v->fading);
}

static void sequence_checks(void) {
    HornSequence initial={.random=11,.last_start=0};
    HornSlot initial_slot={0};
    horn_tick(&initial,&initial_slot,1,.01f,1);
    assert(initial.random==11 && initial_slot.patch==0);

    HornSequence paused={.random=11,.last_start=0};
    HornSlot waiting={0};
    horn_tick(&paused,&waiting,4,0,1);
    assert(paused.random==11 && waiting.patch==0 && waiting.started==0);

    HornSequence s = {.random=1,.last_start=0};
    HornSlot v = {0};
    horn_tick(&s,&v,5.0001,.01f,1);
    started_slot(&v); /* More than five seconds bypasses a refusal roll. */
    double start=v.started;
    float duration=v.duration;
    horn_tick(&s,&v,start+duration,.01f,0);
    assert(v.fading && v.gain==1.f && v.release==0.f);
    horn_tick(&s,&v,start+duration+.10,.10f,1);
    assert(v.fading && fabsf(v.gain-(1.f-.10f/.15f))<.0001f);
    horn_tick(&s,&v,start+duration+.15,.05f,1);
    assert(v.gain==0.f && v.patch>=5 && v.fading);
    horn_tick(&s,&v,start+duration+.151,.001f,1);
    assert(v.patch==0 && !v.fading && v.ended>start);

    v=(HornSlot){.ended=10,.refused=8};
    s.last_start=0;
    horn_tick(&s,&v,13,.01f,1);
    assert(v.started==0); /* The end cooldown is strict. */
    horn_tick(&s,&v,13.0001,.01f,1);
    started_slot(&v);

    v=(HornSlot){0};
    s.last_start=0;
    v.refused=4;
    horn_detach(&v,9.5);
    assert(v.ended==9.5 && v.refused==4);
    horn_tick(&s,&v,12.5,.01f,1);
    assert(v.started==0);
    horn_tick(&s,&v,12.5001,.01f,1);
    started_slot(&v);

    /* Invalid elapsed steps do not change a live release. */
    horn_tick(&s,&v,v.started+v.duration,.01f,0);
    float before=v.release;
    horn_tick(&s,&v,v.started+v.duration+.01f,NAN,0);
    assert(v.release==before && v.gain==1.f);
}

static void chance_and_range_checks(void) {
    HornSlot idle={0};
    HornSequence initial={0};
    horn_tick(&initial,&idle,3,.1f,1);
    assert(!idle.patch && !initial.random && !idle.refused);
    horn_tick(&initial,&idle,10,.1f,0);
    assert(!idle.patch && !initial.random && !idle.refused);
    unsigned tested=0;
    for (unsigned seed=1;seed<4096 && tested<2;seed++) {
        HornSequence s={.random=seed,.last_start=0};
        HornSlot v={0};
        horn_tick(&s,&v,4,.01f,1);
        if (v.refused==4) {
            assert(v.started==0 && v.patch==0);
            uint32_t saved=s.random;
            horn_tick(&s,&v,7,.01f,1);
            assert(!v.patch && s.random==saved);
            horn_tick(&s,&v,7.001,.01f,1);
            started_slot(&v);
            HornSequence blocked={.random=seed,.last_start=0};
            HornSlot b={0};
            horn_tick(&blocked,&b,5,.01f,1);
            assert(b.refused==5 && b.started==0);
            HornSequence forced={.random=seed,.last_start=0};
            HornSlot f={0};
            horn_tick(&forced,&f,5.0001,.01f,1);
            started_slot(&f);
            /* A successful horn on a different slot resets the five-second timer. */
            HornSlot other={0};
            forced.random=seed;
            horn_tick(&forced,&other,10,.01f,1);
            assert(other.refused==10 && !other.patch);
            assert(forced.last_start==f.started);
            tested++;
        } else if (v.started==4) {
            assert(v.patch>=5 && v.patch<=7 && v.duration>=1.2f && v.duration<=4.f);
        } else assert(0);
    }
    assert(tested==2);

    HornSequence s={.random=7,.last_start=0};
    HornSlot v={0};
    uint32_t previous=0;
    unsigned seen=0;
    for (int i=0;i<10000;i++) {
        memset(&v,0,sizeof v);
        s.last_start=-10;
        horn_tick(&s,&v,10,.01f,1);
        started_slot(&v);
        seen|=1u<<(v.patch-5);
        assert(v.started==10 && s.last_start==10 && s.random!=previous);
        previous=s.random;
    }
    assert(seen==7);
}

int main(void) {
    eligibility_checks();
    angles();
    sequence_checks();
    chance_and_range_checks();
    puts("horn control tests passed");
    return 0;
}

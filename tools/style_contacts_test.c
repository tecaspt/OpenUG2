#include "ai.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static AiCar make_car(float x,float speed,float mass) {
    AiCar car={0};car.pos[0]=x;car.vel[0]=speed/PHYS_TICKRATE;car.spd=car.vel[0];
    car.half_length=2.2f;car.half_width=1;car.height=1.6f;car.mass=mass;return car;
}
int main(void) {
    AiCar player=make_car(-40,0,1.4f),second=make_car(0,10,1.2f),other=make_car(4.3f,0,2.1f);
    AiCar unobserved_player=player,unobserved_second=second,unobserved_other=other;
    AiCar *cars[]={&player,&second,&other};
    AiCar *without_audio[]={&unobserved_player,&unobserved_second,&unobserved_other};
    AiCarContact audio[3];int count=-1;
    assert(!ai_car_contacts_observed(cars,3,NULL,&player,audio,3,&count));
    assert(count==0 && player.contact_impulse==0);
    assert(second.contact_impulse>0 && fabsf(second.contact_impulse-other.contact_impulse)<1e-5f);
    float reported=second.contact_impulse;
    assert(!ai_car_contacts(without_audio,3,NULL,&unobserved_player));
    assert(fabsf(reported-unobserved_second.contact_impulse)<1e-5f);
    assert(second.pos[0]==unobserved_second.pos[0] && second.vel[0]==unobserved_second.vel[0]);
    assert(other.pos[0]==unobserved_other.pos[0] && other.vel[0]==unobserved_other.vel[0]);
    ai_car_contacts_observed(cars,3,NULL,&player,audio,3,&count);
    assert(!count && !player.contact_impulse && !second.contact_impulse && !other.contact_impulse);
    second=make_car(0,0,1.2f);other=make_car(4.3f,0,2.1f);
    ai_car_contacts_observed(cars,3,NULL,&player,audio,3,&count);
    assert(!count && !second.contact_impulse && !other.contact_impulse);
    puts("style_contacts_test: PASS");return 0;
}

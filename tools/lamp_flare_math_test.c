#include "lamp_flare_math.h"
#include <assert.h>
#include <math.h>

static int near(float a, float b) { return fabsf(a-b)<0.00001f; }
int main(void) {
    assert(near(lamp_flare_mode0_fade(0),1));
    assert(near(lamp_flare_mode0_fade(32000),1));
    assert(near(lamp_flare_mode0_fade(36000),.5f));
    assert(near(lamp_flare_mode0_fade(40000),0));
    /* The squared-distance ramp is monotonic within the captured interval. */
    assert(lamp_flare_mode0_fade(198.92f*198.92f) < lamp_flare_mode0_fade(187.0f*187.0f));
    assert(near(lamp_flare_half_size(0,64,.5f,20,1000,.01f,.048f),.64f));
    assert(near(lamp_flare_half_size(28,28,1,100,1000,.01f,.015f),.42f));
    assert(near(lamp_flare_half_size(28,28,1,0,1000,.01f,.015f),.28f));
    assert(near(lamp_flare_alpha(80,.5f,.5f),40.f/255.f));
    assert(near(lamp_flare_alpha(255,1,1),1));
    LampGains g=lamp_flare_gains(0,0,0);
    assert(near(g.front,1)&&near(g.rear,.85f)&&near(g.centre,0)&&!g.front_present);
    g=lamp_flare_gains(0,1,1);
    assert(near(g.front,2)&&near(g.rear,16.85f)&&near(g.centre,8.425f)&&g.front_present);
    g=lamp_flare_gains(1,1,0);
    assert(near(g.front,1)&&near(g.rear,.85f));
    assert(!lamp_player_braking(0,0));
    assert(!lamp_player_braking(.05f,0));
    assert(lamp_player_braking(nextafterf(.05f,1),0));
    assert(lamp_player_braking(0,1));
    assert(!lamp_player_braking(0,0)); /* grid released */
    float last=-1;
    assert(!lamp_flare_brake_on(.05f,0,&last,1) && last<0);

    assert(lamp_flare_brake_on(.06f,1,&last,0)&&near(last,1));
    assert(!lamp_flare_brake_on(0,1.2f,&last,0));
    assert(lamp_flare_brake_on(0,1.4f,&last,1));
    assert(!lamp_flare_brake_on(0,1.6f,&last,1));
    assert(!lamp_flare_brake_on(.05f,2,&last,0));
    return 0;
}

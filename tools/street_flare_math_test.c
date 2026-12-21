#include <assert.h>
#include <math.h>
#include "street_flare_math.h"

static int near(float a, float b) { return fabsf(a-b) < 0.0001f; }
int main(void) {
    assert(street_flare_mode(0, 9) == 0);
    assert(street_flare_mode(1, 9) == 1);
    assert(street_flare_mode(0, 13) == -1);
    assert(street_flare_mode(1, 13) == -1);
    StreetFlareLayer head = street_flare_layer(32000.0f, 0.0f, 0.1f, 4.0f, 0, 0);
    assert(near(head.width, 6.0f) && near(head.height, 6.0f));
    assert(near(head.alpha, 220.0f / 255.0f));
    head = street_flare_layer(36000.0f, 0.0f, 0.1f, 4.0f, 0, 0);
    assert(near(head.alpha, 110.0f / 255.0f));
    StreetFlareLayer pole = street_flare_layer(36000.0f, 0.0f, 0.1f, 4.0f, 2, 0);
    assert(near(pole.width, 6.0f) && near(pole.height, 24.0f) && near(pole.alpha, 1.0f));
    pole = street_flare_layer(0.0f, 0.0f, 0.1f, 4.0f, 2, 1);
    assert(near(pole.height, 12.0f));
    head = street_flare_layer(40000.0f, 0.0f, 0.1f, 4.0f, 0, 0);
    pole = street_flare_layer(40000.0f, 0.0f, 0.1f, 4.0f, 2, 0);
    assert(head.alpha == 0.0f && pole.alpha == 0.0f);
    head = street_flare_layer(0.0f, 1.0f, 0.1f, 4.0f, 0, 0);
    assert(near(head.width, 0.06f));
    head = street_flare_layer(3900.0f, 0, .1f, 0, 1, 0);
    assert(near(head.width, 6) && near(head.height, 6) && near(head.alpha, 220.f/255.f));
    head = street_flare_layer(3950.0f, 0, .1f, 0, 1, 0);
    assert(near(head.alpha, 110.f/255.f));
    head = street_flare_layer(4000.0f, 0, .1f, 0, 1, 0);
    assert(head.alpha == 0);
    return 0;
}

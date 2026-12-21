#include "sky_morph.h"
#include <assert.h>
#include <stdio.h>
int main(int argc, char **argv) {
    assert(sky_morph_initial_profile(1)==N2_SKY_SUNRISE);
    assert(sky_morph_initial_profile(0)==N2_SKY_NIGHT);
    assert(n2_sky_remap_key(sky_morph_initial_profile(1),0x2414a01eu)==0x2414a01eu);
    assert(n2_sky_remap_key(sky_morph_initial_profile(1),0x5fb8bcd1u)==0x5fb8bcd1u);
    assert(n2_sky_remap_key(sky_morph_initial_profile(0),0x2414a01eu)==0x8a9a05cfu);
    SkyClock clock; sky_clock_reset(&clock);
    for (int i=0;i<5400;i++) sky_clock_step(&clock,1.0f/60.0f);
    assert(sky_morph_profile(clock.ring_index)==N2_SKY_NIGHT && !clock.transition_active);
    sky_clock_reset(&clock);
    for (int i=0;i<1050;i++) sky_clock_step(&clock,1.0f/60.0f);
    assert(sky_morph_profile(clock.ring_index)==N2_SKY_SUNRISE && !clock.transition_active);
    const int ring[]={N2_SKY_SUNRISE,N2_SKY_NIGHT,N2_SKY_SUNSET,N2_SKY_NIGHT};
    for(unsigned i=0;i<4;i++) {
        assert(sky_morph_profile(i*2)==ring[i]);
        assert(sky_morph_previous(i*2)==ring[(i+3)%4]);
        assert(sky_morph_profile(i*2+1)==ring[i]);
    }
    if(argc>1) {
        long n=0; unsigned char *data=n2_read_file(argv[1],&n); assert(data);
        const uint32_t source[2]={0x2414a01eu,0x5fb8bcd1u};
        for(int p=0;p<3;p++) for(int part=0;part<2;part++) {
            N2Tex tex={0};
            assert(n2_load_car_tex_by_key(data,n,n2_sky_remap_key(p,source[part]),&tex));
            assert(tex.w>0 && tex.h>0 && tex.rgb);
            free(tex.rgb); free(tex.alpha); free(tex.dxt);
        }
        free(data);
    }
    puts("sky morph ring: ok");
    return 0;
}

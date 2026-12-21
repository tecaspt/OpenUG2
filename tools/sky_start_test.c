#include "sky_morph.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    assert(n2_sky_profile_parse("sunrise")==N2_SKY_SUNRISE);
    assert(n2_sky_profile_parse("sunset")==N2_SKY_SUNSET);
    assert(n2_sky_profile_parse("night")==N2_SKY_NIGHT);
    assert(n2_sky_profile_parse("Night")==-1 && n2_sky_profile_parse("")==-1 && n2_sky_profile_parse(NULL)==-1);
    /* morph on starts at sunrise, off starts at night */
    assert(sky_morph_initial_profile(1)==N2_SKY_SUNRISE && sky_morph_initial_profile(0)==N2_SKY_NIGHT);
    /* clock starts at tick 4000 (1 s), ring 0, day side */
    SkyClock c; sky_clock_reset(&c);
    assert(c.ticks==4000 && c.ring_index==0 && !c.transition_active && !c.night_phase);
    assert(sky_clock_step(&c,0.0f)==1.0f);
    /* every profile remaps dome and cap; other keys pass through; bad profile is identity */
    const uint32_t dome[]={0x2414a01eu,0x27f186b7u,0x8a9a05cfu},cap[]={0x5fb8bcd1u,0x3e6947eau,0xb0eb9302u};
    for(int p=0;p<3;p++){
        assert(n2_sky_remap_key(p,0x2414a01eu)==dome[p]);
        assert(n2_sky_remap_key(p,0x5fb8bcd1u)==cap[p]);
        assert(n2_sky_remap_key(p,0x12345678u)==0x12345678u);
    }
    assert(n2_sky_remap_key(-1,0x2414a01eu)==0x2414a01eu && n2_sky_remap_key(3,0x5fb8bcd1u)==0x5fb8bcd1u);
    /* first transition starts 59 s after reset (tick-second 60) (ring advances by 2) */
    sky_clock_reset(&c);
    for(int i=0;i<55*60;i++) sky_clock_step(&c,1.0f/60);
    assert(!c.transition_active && c.ring_index==0);
    for(int i=0;i<600;i++) sky_clock_step(&c,1.0f/60);
    assert(c.ring_index==2);
    puts("sky_start_test: ok");
    return 0;
}

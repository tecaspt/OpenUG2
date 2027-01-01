#include "replay.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    Replay r; ReplayFrame f, out; double a,b;
    assert(sizeof(ReplayWheelFx) == 32 && sizeof(ReplayFx) == 168 && sizeof(ReplayCar) == 224);
    assert(replay_init_effects(&r, REPLAY_FIVE_MINUTES, REPLAY_MAX_CARS, 1u << 1));
    printf("car %zu bytes; full-field five-minute allocation %zu bytes\n", sizeof(ReplayCar), replay_bytes(&r));
    assert(replay_bytes(&r) <= 32u * 1024u * 1024u); replay_free(&r);
    assert(!replay_init_effects(&r,4,2,4));
    assert(replay_init_effects(&r,2,3,5));memset(&f,0,sizeof f);
    for(int tick=0;tick<4;tick++) {
        f.time=tick;
        for(int car=0;car<3;car++) { f.cars[car].pos[0]=tick*3+car;f.cars[car].fx.flame=(float)(car*10+tick); }
        assert(replay_push(&r,&f));
    }
    assert(replay_tick(&r,1,&out));
    assert(out.cars[0].fx.flame==3 && out.cars[1].fx.flame==0 && out.cars[2].fx.flame==23);
    assert(out.cars[1].pos[0]==10);replay_free(&r);
    assert(replay_init(&r, 4, 1)); memset(&f, 0, sizeof f); f.cars[0].flags = REPLAY_PRESENT;
    for (int i = 0; i < 6; i++) {
        ReplayFx *fx = &f.cars[0].fx;
        memset(fx, 0, sizeof *fx);
        fx->purge = 0x12345678u; fx->flame = i*.25f; fx->impact = i*.01f;
        fx->pop = (uint8_t)(i*30); fx->flags = REPLAY_FX_MARKS; fx->throttle = -4000+i; fx->skid = 3200; fx->tyre[1] = 9000; fx->scrape = 401;
        for (int w=0;w<4;w++) {
            fx->wheel[w]=(ReplayWheelFx){.point={100,-200,300},.centre={120,-210,320},.velocity={-3400,200,30},
                .slip=(int16_t)(i+w),.lateral=-123,.load=350,.axis={0,127,-2},.surface=(uint8_t)(w+1),
                .flags=(uint8_t)(w+3),.utilisation=255,.width=57};
            fx->origin[w%3]=(int16_t)(-500*w);fx->velocity[w%3]=(int16_t)(60*w);
        }
        for(int w=0;w<4;w++) f.spinner_phase[w]=(w%2?-1.f:1.f)*(w+1)*i*8.f;
        f.time = i; f.nitro_glow = i * .1f; f.cars[0].pos[0] = (float)i; assert(replay_push(&r, &f)); }
    assert(replay_tick(&r,0,&out));
    for(int w=0;w<4;w++) assert(out.spinner_phase[w]==(w%2?-1.f:1.f)*(w+1)*16.f);
    assert(replay_tick(&r,3,&out)); assert(!memcmp(&out.cars[0].fx,&f.cars[0].fx,sizeof(ReplayFx)));
    for(int w=0;w<4;w++) assert(out.spinner_phase[w]==f.spinner_phase[w]);
    assert(!replay_tick(&r,4,&out));
    assert(replay_count(&r) == 4 && replay_range(&r,&a,&b) && a == 2 && b == 5);
    assert(replay_seek(&r, 3)); assert(replay_sample(&r, .5f, &out)); assert(fabsf(out.cars[0].pos[0] - 3.5f) < .001f);
    for(int w=0;w<4;w++) assert(out.spinner_phase[w]==(w%2?-1.f:1.f)*(w+1)*28.f);
    assert(out.cars[0].fx.flame == .75f && out.cars[0].fx.wheel[2].slip == 5);
    assert(fabsf(out.nitro_glow - .35f) < .00001f);
    assert(replay_tick(&r, 3, &out) && fabsf(out.nitro_glow-.5f)<.00001f);
    assert(replay_seek(&r, 4) && replay_sample(&r, 0, &out) && fabsf(out.nitro_glow-.4f)<.00001f);
    for(int w=0;w<4;w++) assert(out.spinner_phase[w]==(w%2?-1.f:1.f)*(w+1)*32.f);
    replay_play(&r, 0); assert(replay_sample(&r, replay_fraction(&r, .8f), &out) && fabsf(out.nitro_glow-.4f)<.00001f);
    replay_tail_flame(&r,0,.9f);assert(replay_tick(&r,3,&out) && out.cars[0].fx.flame==.9f);
    replay_clear(&r); f.time = 0; f.cars[0].pos[0] = 0; f.cars[0].heading = 3.1f; assert(replay_push(&r, &f)); f.time = 1; f.cars[0].pos[0] = 10; f.cars[0].heading = -3.1f; assert(replay_push(&r, &f));
    assert(replay_sample(&r, .5f, &out)); assert(fabsf(out.cars[0].heading - 3.14159265f) < .01f);
    replay_clear(&r); f.time = 0; f.cars[0].pos[0] = 0; assert(replay_push(&r, &f)); f.time = 1; f.cars[0].pos[0] = 16; assert(replay_push(&r, &f)); assert(replay_sample(&r, .5f, &out) && out.cars[0].pos[0] == 0);
    replay_play(&r, 1); replay_slow(&r, 1); replay_advance(&r,3); assert(r.cursor == 0 && r.playing); replay_advance(&r, 1); assert(r.cursor == 1 && !r.playing); replay_play(&r,1); assert(!r.playing);
    replay_free(&r); assert(replay_init(&r, 1000, 1)); memset(&f,0,sizeof f);
    for (int i=0;i<901;i++) { f.time=i/60.0; f.lap_marker = i == 420; assert(replay_push(&r,&f)); }
    { double marks[5]; assert(replay_markers(&r, marks, 5) == 5); assert(marks[0] == 0 && marks[1] == 5 && marks[2] == 7 && marks[3] == 10 && marks[4] == 15); }
    { double marks[3]; assert(replay_timeline(&r, marks, 3) == 3); assert(marks[0] == 0 && marks[1] == 7 && marks[2] == 15);
      assert(replay_timeline(&r, marks, 0) == 0); assert(replay_timeline(&r, NULL, 3) == 0); }
    assert(replay_seek(&r, 8)); assert(replay_skip_back(&r)); assert(replay_sample(&r,0,&out) && out.time == 7); assert(replay_skip_back(&r)); assert(replay_sample(&r,0,&out) && out.time == 5);
    assert(replay_skip_forward(&r)); assert(replay_sample(&r,0,&out) && out.time == 7); assert(replay_skip_forward(&r)); assert(replay_sample(&r,0,&out) && out.time == 10);
    replay_free(&r); puts("replay-test: ok"); return 0;
}

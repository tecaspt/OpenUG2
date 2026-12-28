#include "car_aux_paint.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t hash(const char *s) {
    uint32_t h=0xffffffffu;
    while(*s) h=h*33u+(unsigned char)*s++;
    return h;
}
int main(void) {
    CdPaint cal={.key=1,.material=11,.group=CD_PAINT_CALIPER,.rgb={12,34,56},.gloss=78};
    CdPaint muf={.key=2,.material=22,.group=CD_PAINT_MUFFLER};
    CdPaint hose={.key=3,.material=33,.group=CD_PAINT_HOSE};
    CarAuxPaint p={&cal,&muf,&hose}, empty={0};
    assert(car_aux_paint_select(&p,hash("CALIPER"),1,0)==&cal);
    assert(car_aux_paint_select(&p,hash("CALLIPER"),1,0)==&cal);
    assert(!car_aux_paint_select(&p,hash("CALIPER"),0,0));
    assert(car_aux_paint_select(&p,hash("EXHAUST_TIP"),0,0)==&muf);
    assert(!car_aux_paint_select(&p,hash("CHROME"),0,0));
    assert(car_aux_paint_select(&p,hash("HOSES"),0,1)==&hose);
    assert(!car_aux_paint_select(&p,hash("HOSES"),0,0));
    assert(!car_aux_paint_select(&empty,hash("CALIPER"),1,0));
    assert(!car_aux_paint_select(NULL,hash("CALIPER"),1,0));
    p.caliper=&muf;
    assert(!car_aux_paint_select(&p,hash("CALIPER"),1,0));
    UG2Params state, before;
    memset(&state,0x5a,sizeof state); before=state;
    car_aux_paint_apply(&state,NULL);
    assert(!memcmp(&state,&before,sizeof state));
    state.uUseTex=1; car_aux_paint_apply(&state,&cal);
    assert(state.uColor[0]==12/255.f && state.uColor[1]==34/255.f && state.uColor[2]==56/255.f);
    assert(state.uAlpha==78/255.f && state.uDecal==0 && state.uRimTint==1);
    assert(car_aux_paint_material(99,NULL)==99);
    assert(car_aux_paint_material(99,&cal)==11);
    cal.material=0; assert(car_aux_paint_material(99,&cal)==99);
    puts("car_aux_paint_test: PASS");
    return 0;
}

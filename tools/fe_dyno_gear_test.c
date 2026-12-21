#include "fe_dyno_gear.h"
#include <math.h>
#include <stdio.h>
static int checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); } } while (0)
int main(void) {
    FeDynoGear g; float base[6]={3,2.97f,2,1.5f,1.1f,.8f};
    float value[6]={3,2.97f,2,1.5f,1.1f,.8f};
    float low[6]={-1,-1,-1,-1,-1,-.5f}, high[6]={1,1,1,1,1,1};
    uint8_t bytes[6]={100,100,100,100,100,100};
    CHECK(fe_dyno_gear_configure(&g,6,10,base,value,low,high));
    float speed, il, ih, dl, dh;
    CHECK(!fe_dyno_gear_slider(&g,0,100,&speed,&il,&ih,&dl,&dh));
    g.final_drive=1;
    CHECK(fe_dyno_gear_slider(&g,0,100,&speed,&il,&ih,&dl,&dh));
    CHECK(fabsf(speed-10.f/3.f)<1e-5f && fabsf(il-2.5f)<1e-5f && fabsf(ih-5.f)<1e-5f);
    CHECK(fabsf(dl-1.1175681f)<1e-6f && fabsf(dh-111.75682f)<1e-5f);
    CHECK(fe_dyno_gear_slider(&g,0,150,&speed,&il,&ih,&dl,&dh) && fabsf(speed-il)<1e-5f);
    CHECK(fe_dyno_gear_slider(&g,0,50,&speed,&il,&ih,&dl,&dh) && fabsf(speed-ih)<1e-5f);
    CHECK(!fe_dyno_gear_slider(&g,6,100,&speed,&il,&ih,&dl,&dh));
    g.final_drive=1; float readout;
    CHECK(fe_dyno_gear_display(&g,0,100,0,&readout) && fabsf(readout-12.f)<1e-5f);
    CHECK(fe_dyno_gear_display(&g,0,100,1,&readout) && fabsf(readout-(10.f/3.f)*2.237f)<1e-5f);
    CHECK(fe_dyno_gear_display(&g,0,96,0,&readout) && fabsf(readout-36.f/2.92f)<1e-5f);
    CHECK(fe_dyno_gear_display(&g,0,255,0,&readout) && fabsf(readout-9.f)<1e-5f);
    CHECK(fe_dyno_gear_step(&g,1,0,1,bytes));
    float target=1.f/(1.f/3.f+(1.f/2.f-1.f/4.f)/30.f);
    CHECK(fabsf(g.value[0]-target)<1e-5f);
    CHECK(fabsf(g.value[1]-(target-.05f))<1e-5f);
    CHECK(bytes[0]==96 && bytes[1]==95);
    float previous=g.value[0];
    CHECK(fe_dyno_gear_step(&g,1,0,1,bytes));
    float displayed=3.f+((float)96-100.f)*.01f*2.f;
    CHECK(fabsf(g.value[0]-1.f/(1.f/displayed+(1.f/2.f-1.f/4.f)/30.f))<1e-5f);
    CHECK(g.value[0]<previous);
    CHECK(fe_dyno_gear_configure(&g,6,10,base,value,low,high));
    for (int i=0;i<6;i++) bytes[i]=100;
    CHECK(fe_dyno_gear_step(&g,2.5f,0,1,bytes));
    float hi=4.f/1.1175681f;
    CHECK(fabsf(g.value[0]-1.f/(1.f/3.f+(1.f/2.f-1.f/hi)/30.f))<1e-5f);
    CHECK(!fe_dyno_gear_step(&g,0,0,1,bytes));
    CHECK(!fe_dyno_gear_step(&g,1,6,1,bytes));
    CHECK(!fe_dyno_gear_configure(&g,7,10,base,value,low,high));
    printf("fe_dyno_gear_test: %d checks, %d failures\n",checks,failures);
    return failures!=0;
}

#include "fe_dyno_scalar.h"
#include <math.h>
#include <stdio.h>
static int checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); } } while (0)
int main(void) {
    FeDynoScalar s; uint8_t byte=100; float p;
    CHECK(fe_dyno_scalar_configure(&s,2,1,3));
    float display;
    CHECK(fe_dyno_scalar_display_configure(&s,0,4,0,10,0));
    float il, ih, dl, dh;
    CHECK(fe_dyno_scalar_slider_bounds(&s,&il,&ih,&dl,&dh));
    CHECK(il==50 && ih==150 && dl==0 && dh==200);
    /* The editable interval occupies the middle half of the full slider. */
    CHECK(fabsf((il-dl)/(dh-dl)-.25f)<.0001f &&
          fabsf((ih-dl)/(dh-dl)-.75f)<.0001f);
    float left, right, offset;
    CHECK(fe_dyno_scalar_fill(&s,100,&left,&right,&offset) &&
          fabsf(left-.25f)<.001f && fabsf(right-.25f)<.001f && fabsf(offset-.25f)<.001f);
    CHECK(fe_dyno_scalar_fill(&s,150,&left,&right,&offset) &&
          fabsf(left-.5f)<.001f && fabsf(right)<.001f && fabsf(offset-.25f)<.001f);
    CHECK(fe_dyno_scalar_display(&s,0,0,100,&display) && fabsf(display-5.f)<.001f);
    CHECK(fe_dyno_scalar_display(&s,0,1,150,&display) && fabsf(display-7.5f)<.001f);
    CHECK(fe_dyno_scalar_display_configure(&s,0,4,0,0,1));
    CHECK(fe_dyno_scalar_display(&s,3,0,100,&display) && fabsf(display-200.f)<.001f);
    CHECK(fe_dyno_scalar_display(&s,3,1,100,&display) && fabsf(display-78.74f)<.001f);
    CHECK(fe_dyno_scalar_display(&s,0,0,255,&display) && fabsf(display-3.f)<.001f);
    CHECK(!fe_dyno_scalar_display_configure(&s,0,4,10,0,0));
    CHECK(!fe_dyno_scalar_display(&s,0,0,100,&display));
    CHECK(!fe_dyno_scalar_slider_bounds(&s,&il,&ih,&dl,&dh));
    p=fe_dyno_scalar_position(&s,byte);
    CHECK(fe_dyno_scalar_step(&s,&p,&byte,1) && byte==103);
    CHECK(fe_dyno_scalar_step(&s,&p,&byte,1) && byte==106 && p==106);
    for(int i=0;i<20;i++) fe_dyno_scalar_step(&s,&p,&byte,1);
    CHECK(byte==150 && !fe_dyno_scalar_step(&s,&p,&byte,1));
    CHECK(fe_dyno_scalar_step(&s,&p,&byte,-1) && byte==147);
    CHECK(fe_dyno_scalar_configure(&s,1.5f,1,3));
    CHECK(fabsf(fe_dyno_scalar_position(&s,0)-75)<.001f);
    p=100;byte=100;CHECK(fe_dyno_scalar_step(&s,&p,&byte,-1) && byte==97);
    CHECK(fe_dyno_scalar_configure(&s,2,3,5));
    p=fe_dyno_scalar_position(&s,100);byte=100;
    CHECK(fabsf(p-150)<.001f && fe_dyno_scalar_step(&s,&p,&byte,1) && byte==153);
    CHECK(!fe_dyno_scalar_configure(&s,0,1,1));
    CHECK(!fe_dyno_scalar_step(&s,&p,&byte,1));
    CHECK(!fe_dyno_scalar_configure(&s,NAN,0,1));
    printf("fe_dyno_scalar_test: %d checks, %d failures\n",checks,failures);return failures!=0;
}

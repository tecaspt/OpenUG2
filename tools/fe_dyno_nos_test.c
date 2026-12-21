#include "fe_dyno_nos.h"
#include <math.h>
#include <stdio.h>
static int checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); } } while (0)
int main(void) {
    FeDynoNos n; uint8_t depletion=100, torque=100;
    CHECK(fe_dyno_nos_configure(&n,2,1,3,.5f,.4f,.6f));
    FeDynoNosView view;
    CHECK(fe_dyno_nos_view(&n,100,100,&view));
    CHECK(view.input_low==50 && view.input_high==150 && view.display_low==50 && view.display_high==550);
    CHECK(fe_dyno_nos_view(&n,150,50,&view));
    CHECK(fabsf(view.x-view.x_high)<.001f && fabsf(view.y-view.y_low)<.001f);
    FeDynoNosGraph graph;
    CHECK(fe_dyno_nos_graph(&n,100,100,&graph));
    CHECK(fabsf(graph.x-(-148.f+315.f*2.f/11.f))<.001f &&
          fabsf(graph.y-(122.f-198.f*.5f/.9f))<.001f);
    CHECK(fabsf(graph.x0-(-148.f+315.f/11.f))<.001f &&
          fabsf(graph.y0-(122.f-198.f*.6f/.9f))<.001f);
    CHECK(fabsf(graph.x1-(-148.f+315.f*3.f/11.f))<.001f &&
          fabsf(graph.y1-(122.f-198.f*.4f/.9f))<.001f);
    CHECK(fe_dyno_nos_graph(&n,110,90,&graph) && graph.value[0]>2.f && graph.value[1]<.5f);
    CHECK(fe_dyno_nos_graph(&n,255,255,&graph) && graph.value[0]==4.f && graph.value[1]>.69f);
    float p=fe_dyno_nos_position(&n,depletion);
    CHECK(p==100 && fe_dyno_nos_step(&n,&p,&depletion,&torque,1));
    CHECK(depletion==110 && torque==90);
    for(int i=0;i<4;i++) fe_dyno_nos_step(&n,&p,&depletion,&torque,1);
    CHECK(depletion==150 && torque==50 && !fe_dyno_nos_step(&n,&p,&depletion,&torque,1));
    CHECK(fe_dyno_nos_step(&n,&p,&depletion,&torque,-1) && depletion==140 && torque==60);
    CHECK(fe_dyno_nos_configure(&n,1.5f,1,3,.45f,.4f,.6f));
    p=fe_dyno_nos_position(&n,100);
    for(int i=0;i<3;i++) fe_dyno_nos_step(&n,&p,&depletion,&torque,1);
    CHECK(depletion==130 && torque==75); /* torque clips at its own lower limit */
    CHECK(!fe_dyno_nos_configure(&n,2,3,3,.5f,.4f,.6f));
    CHECK(!fe_dyno_nos_view(&n,100,100,&view));
    CHECK(!fe_dyno_nos_graph(&n,100,100,&graph));
    CHECK(!fe_dyno_nos_step(&n,&p,&depletion,&torque,1));
    CHECK(!fe_dyno_nos_configure(&n,NAN,1,3,.5f,.4f,.6f));
    printf("fe_dyno_nos_test: %d checks, %d failures\n",checks,failures);
    return failures!=0;
}

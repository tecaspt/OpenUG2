#include "fe_dyno_graph.h"
#include <math.h>
#include <stdio.h>
static int checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); } } while (0)
int main(void) {
    FeDynoGraph g; float base[9]={0}, lo[9], hi[9], value[9]={0}; uint8_t bytes[9];
    for(int i=0;i<9;i++){lo[i]=-1;hi[i]=1;bytes[i]=100;}
    CHECK(fe_dyno_graph_configure(&g,base,lo,hi,value));
    CHECK(fe_dyno_graph_step(&g,4,1,bytes));
    for(int i=0;i<9;i++) CHECK(bytes[i]==(i==4?110:i==3||i==5?103:98));
    float sum=0;for(int i=0;i<9;i++)sum+=g.value[i];CHECK(fabsf(sum)<1e-5f);
    CHECK(fabsf(g.value[3]-.05f)<1e-5f && fabsf(g.display[3]-.06f)<1e-5f);
    CHECK(fe_dyno_graph_step(&g,3,1,bytes));
    CHECK(fabsf(g.value[3]-.26f)<1e-5f && fabsf(g.display[3]-.26f)<1e-5f);
    CHECK(!fe_dyno_graph_step(&g,9,1,bytes));
    const float edge[9]={.5f,.95f,.01f,.01f,0,0,1,0,.01f};
    for(int i=0;i<9;i++){lo[i]=0;hi[i]=1;}
    CHECK(fe_dyno_graph_configure(&g,base,lo,hi,edge));
    CHECK(fe_dyno_graph_step(&g,8,1,bytes));
    CHECK(fabsf(g.value[6]-.945f)<1e-5f && fabsf(g.value[7]-.025f)<1e-5f);
    hi[0]=lo[0];CHECK(!fe_dyno_graph_configure(&g,base,lo,hi,value));
    CHECK(!fe_dyno_graph_step(&g,0,1,bytes));
    printf("fe_dyno_graph_test: %d checks, %d failures\n",checks,failures);return failures!=0;
}

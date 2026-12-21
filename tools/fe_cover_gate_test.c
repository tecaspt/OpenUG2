#include "fe_cover_gate.h"
#include <stdio.h>
static int checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); } } while (0)
int main(void) {
    FeCoverGate g; fe_cover_gate_arm(&g,0);
    CHECK(!fe_cover_gate_draw(&g,1) && !fe_cover_gate_draw(&g,1));
    CHECK(!fe_cover_gate_close(&g,1));
    CHECK(fe_cover_gate_draw(&g,1) && fe_cover_gate_poll(&g));
    fe_cover_gate_arm(&g,0); CHECK(fe_cover_gate_close(&g,0));
    fe_cover_gate_arm(&g,0); CHECK(!fe_cover_gate_close(&g,1));
    CHECK(!fe_cover_gate_poll(&g) && !fe_cover_gate_poll(&g) && !fe_cover_gate_poll(&g));
    CHECK(fe_cover_gate_poll(&g) && !g.active);
    fe_cover_gate_arm(&g,1);
    CHECK(!fe_cover_gate_draw(&g,1) && !fe_cover_gate_draw(&g,1) &&
          !fe_cover_gate_draw(&g,1) && !fe_cover_gate_draw(&g,1));
    CHECK(!fe_cover_gate_close(&g,1) && fe_cover_gate_draw(&g,1) && fe_cover_gate_poll(&g));
    fe_cover_gate_arm(&g,1); CHECK(!fe_cover_gate_close(&g,1));
    CHECK(!fe_cover_gate_poll(&g) && !fe_cover_gate_poll(&g) && !fe_cover_gate_poll(&g) &&
          !fe_cover_gate_poll(&g) && !fe_cover_gate_poll(&g) && fe_cover_gate_poll(&g));
    printf("fe_cover_gate_test: %d checks, %d failures\n",checks,failures);
    return failures!=0;
}

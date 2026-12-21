#include "fe_crib_save.h"
#include <stdio.h>
static int checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); } } while (0)
int main(void) {
    FeCribSave s;
    fcs_open(&s,0,1); CHECK(s.page==FCS_CONFIRM && !s.yes);
    fcs_accept(&s); CHECK(s.page==FCS_CLOSED && !fcs_take_write(&s));
    fcs_open(&s,0,1); fcs_direction(&s,0); fcs_accept(&s);
    CHECK(!fcs_take_write(&s) && s.page==FCS_OVERWRITE && !s.yes);
    fcs_accept(&s); CHECK(!fcs_take_write(&s) && s.page==FCS_OVERWRITE_NO);
    CHECK(!fcs_take_write(&s) && s.page==FCS_RECONFIRM);
    CHECK(!fcs_take_write(&s) && s.page==FCS_CONFIRM && !s.yes);
    fcs_accept(&s); CHECK(s.page==FCS_CLOSED);
    fcs_open(&s,0,1); fcs_direction(&s,0); fcs_accept(&s); fcs_take_write(&s);
    fcs_direction(&s,0); fcs_accept(&s);
    CHECK(!fcs_take_write(&s) && s.page==FCS_OVERWRITE_YES);
    CHECK(!fcs_take_write(&s) && s.page==FCS_REQUEST);
    CHECK(fcs_take_write(&s) && s.page==FCS_PENDING && !fcs_take_write(&s));
    fcs_write_result(&s,0); CHECK(s.page==FCS_DELIVER);
    CHECK(!fcs_take_write(&s) && s.page==FCS_RESULT && !s.success);
    for(int i=0;i<5;i++) CHECK(!fcs_take_write(&s) && s.page==FCS_RESULT);
    fcs_accept(&s); CHECK(!fcs_take_write(&s) && s.page==FCS_FINISH);
    CHECK(!fcs_take_write(&s) && s.page==FCS_FINISH);
    CHECK(!fcs_take_write(&s) && s.page==FCS_CLOSED);
    fcs_open(&s,1,1); CHECK(!fcs_take_write(&s) && s.page==FCS_REQUEST);
    CHECK(fcs_take_write(&s)); fcs_write_result(&s,1);
    CHECK(!fcs_take_write(&s) && s.page==FCS_FINISH);
    CHECK(!fcs_take_write(&s) && s.page==FCS_FINISH);
    CHECK(!fcs_take_write(&s) && s.page==FCS_CLOSED);
    fcs_open(&s,0,0); fcs_direction(&s,0); fcs_accept(&s);
    CHECK(!fcs_take_write(&s) && s.page==FCS_REQUEST && fcs_take_write(&s));
    printf("fe_crib_save_test: %d checks, %d failures\n",checks,failures);
    return failures!=0;
}

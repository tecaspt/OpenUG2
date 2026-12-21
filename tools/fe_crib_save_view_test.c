#include "fe_crib_save_view.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); } } while (0)
int main(void) {
    FeCribSave s; fcs_open(&s, 0, 0);
    CHECK(fcsv_hit(&s,-149,165)==0 && fcsv_hit(&s,149,165)==1 && fcsv_hit(&s,0,165)==-1);
    const char *root=getenv("OPENUG2_DATA");
    if (!root || !*root) { printf("fe_crib_save_view_test: %d checks, %d failures (assets skipped)\n",checks,failures); return failures!=0; }
    UgAssets *a=calloc(1,sizeof *a); FeCribSaveView *v=calloc(1,sizeof *v); char err[256];
    CHECK(a && v);
    if (!a || !v) { free(a); free(v); return 1; }
    CHECK(ug_assets_open(a,root,NULL,err,sizeof err));
    fcsv_open(v,a,"Driver"); CHECK(v->scr.loaded);
    if (v->scr.loaded) {
        fcsv_sync(v,a,&s,0);
        UgScene *scene=&v->scr.scene;
        int yes=ug_scene_find_name(scene,0xb8a7c6ccu), no=ug_scene_find_name(scene,0xb8a7c6cdu);
        int one=ug_scene_find_name(scene,0xb8a7c6ceu), msg=ug_scene_find_name(scene,0x1e2640fau);
        CHECK(yes>=0 && no>=0 && one>=0 && msg>=0);
        if (yes>=0 && no>=0 && one>=0 && msg>=0) {
            CHECK(!scene->nodes[yes].app_hidden && !scene->nodes[no].app_hidden && scene->nodes[one].app_hidden);
            CHECK(scene->focus==no && strstr(scene->nodes[msg].text_override,"Driver"));
            fcs_direction(&s,0); fcsv_sync(v,a,&s,0); CHECK(scene->focus==yes);
            fcs_accept(&s); CHECK(!fcs_take_write(&s) && fcs_take_write(&s));
            fcs_write_result(&s,0); fcs_take_write(&s); fcsv_sync(v,a,&s,0);
            CHECK(scene->nodes[yes].app_hidden && scene->nodes[no].app_hidden && !scene->nodes[one].app_hidden);
            CHECK(scene->focus==one && !strcmp(scene->nodes[msg].text_override,"Unable to save Driver."));
            CHECK(fcsv_hit(&s,8,165)==2 && fcsv_hit(&s,150,165)==-1);
            fcs_open(&s,0,1); fcs_direction(&s,0); fcs_accept(&s); fcs_take_write(&s);
            fcsv_sync(v,a,&s,0);
            CHECK(!scene->nodes[yes].app_hidden && !scene->nodes[no].app_hidden &&
                  scene->nodes[one].app_hidden && scene->focus==no && v->message[0]);
        }
    }
    fcsv_close(v); ug_assets_close(a); free(v); free(a);
    printf("fe_crib_save_view_test: %d checks, %d failures\n",checks,failures);
    return failures!=0;
}

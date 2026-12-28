#include "car_aux_paint.h"
#include "nfsu2.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
int main(void) {
    const char *root=getenv("OPENUG2_DATA");
    if(!root || !*root) { puts("car_aux_paint_data_test: SKIP (OPENUG2_DATA unset)"); return 0; }
    char path[1024]; long len=0;
    snprintf(path,sizeof path,"%s/GLOBAL/GLOBALB.BUN",root);
    unsigned char *data=n2_read_file(path,&len); assert(data);
    CdPaint paints[CD_MAX_PAINT]; int count=cd_parse_paint(paints,data,(size_t)len); free(data);
    CarAuxPaint aux={0};
    for(int i=0;i<count;i++) {
        if(paints[i].group==CD_PAINT_CALIPER && !aux.caliper)aux.caliper=&paints[i];
        if(paints[i].group==CD_PAINT_MUFFLER && !aux.muffler)aux.muffler=&paints[i];
        if(paints[i].group==CD_PAINT_HOSE && !aux.hose)aux.hose=&paints[i];
    }
    assert(aux.caliper && aux.muffler && aux.hose);
    snprintf(path,sizeof path,"%s/CARS/350Z/GEOMETRY.BIN",root);
    data=n2_read_file(path,&len); assert(data);
    for(int style=0;style<=2;style++) {
        N2CarConfig cfg={0}; if(style)cfg.parts[N2_PART_ENGINE]=101+style;
        N2Scene scene={0}; assert(n2_load_car(data,len,&scene,NULL,0,&cfg)>0);
        int calipers=0, hoses=0;
        for(int i=0;i<scene.count;i++) {
            const N2Mesh *m=&scene.meshes[i];
            int brake=m->car_mount==N2_MOUNT_FRONT_BRAKE || m->car_mount==N2_MOUNT_REAR_BRAKE;
            int engine=m->car_part==N2_PART_ENGINE+1;
            const CdPaint *p=car_aux_paint_select(&aux,m->car_material,brake,engine);
            if(p==aux.caliper)calipers++;
            if(p==aux.hose)hoses++;
        }
        assert(calipers>0);
        if(style==2)assert(hoses>0); else assert(hoses==0);
        n2_free_scene(&scene);
    }
    free(data);
    snprintf(path,sizeof path,"%s/CARS/EXHAUST/GEOMETRY.BIN",root);
    data=n2_read_file(path,&len); assert(data);
    N2CarConfig cfg={.hood_style=1}; cfg.parts[N2_PART_EXHAUST]=102;
    N2Scene exhaust={0}; n2_walk_car(data,0,len,&exhaust,NULL,0,&cfg,0);
    int tips=0;
    for(int i=0;i<exhaust.count;i++)
        if(car_aux_paint_select(&aux,exhaust.meshes[i].car_material,0,0)==aux.muffler)tips++;
    assert(tips>0);
    n2_free_scene(&exhaust); free(data);
    printf("car_aux_paint_data_test: PASS (%d exhaust tip slices)\n",tips);
    return 0;
}

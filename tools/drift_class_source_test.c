/* Exercise the class source used by drift against the retail-stock vectors. */
#include "drive_stage1.h"
#include "car_rating.h"
#include "rival_reference.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc,char **argv) {
    const char *root=argc>1?argv[1]:"data";
    char path[1024];
    if(snprintf(path,sizeof path,"%s/GLOBAL/GLOBALB.BUN",root)>=(int)sizeof path)return 1;
    FILE *f=fopen(path,"rb");
    if(!f){fprintf(stderr,"drift class: cannot open %s\n",path);return 1;}
    if(fseek(f,0,SEEK_END)){fclose(f);return 1;}
    long size=ftell(f);
    if(size<=0 || fseek(f,0,SEEK_SET)){fclose(f);return 1;}
    unsigned char *data=malloc((size_t)size);
    if(!data || fread(data,1,(size_t)size,f)!=(size_t)size){free(data);fclose(f);return 1;}
    fclose(f);
    if(rival_reference_speed(NULL,size,"CIVIC") ||
       rival_reference_speed(data,0,"CIVIC") || rival_reference_speed(data,size,NULL) ||
       rival_reference_speed(data,size,"") || rival_reference_speed(data,size,"NOT_A_CAR")) {
        fprintf(stderr,"unexpected sound reference speed for missing car data\n");
        free(data);return 1;
    }
    f=fopen("docs/cleanroom-driving-physics/test-vectors/s1_perf_class.csv","r");
    if(!f){free(data);return 1;}
    char line[512],name[128],source[64];int flag,expected,total=0,failures=0;float expected_score;
    float min_speed=INFINITY,max_speed=0;
    if(!fgets(line,sizeof line,f)){fclose(f);free(data);return 1;}
    while(fgets(line,sizeof line,f)) {
        if(sscanf(line,"%127[^,],%63[^,],%d,%f,%d",name,source,&flag,&expected_score,&expected)!=5 ||
           strcmp(source,"retail_stock"))continue;
        DrvCar drive;ResCar resistance;
        if(!stage1_car_read(data,size,name,&drive) || !stage2_car_read(data,size,name,&resistance)) {
            fprintf(stderr,"drift class: missing %s\n",name);failures++;continue;
        }
        float score=crat_shift_score(&drive,resistance.drag);
        float speed=crat_top_speed(&drive,resistance.drag,resistance.limit_mph);
        if(rival_reference_speed(data,size,name)!=speed) {
            fprintf(stderr,"inconsistent sound reference speed for %s\n",name);failures++;
        }
        if(!isfinite(speed) || speed<5 || speed>200) {
            fprintf(stderr,"drift reference speed: %s invalid %.4f m/s\n",name,speed);failures++;
        } else {min_speed=fminf(min_speed,speed);max_speed=fmaxf(max_speed,speed);}
        int actual=drv_perf_class_resolve(flag,score);total++;
        if(!isfinite(score) || actual!=expected) {
            fprintf(stderr,"drift class: %s got %d (%.4f), expected %d (%.4f)\n",
                    name,actual,score,expected,expected_score);failures++;
        }
    }
    fclose(f);free(data);
    if(total!=31){fprintf(stderr,"drift class: expected 31 vectors, got %d\n",total);failures++;}
    if(max_speed-min_speed<1){fprintf(stderr,"drift reference speeds do not vary by car\n");failures++;}
    printf("drift reference speeds: %.2f..%.2f m/s\n",min_speed,max_speed);
    printf("drift class source: %d vectors, %d failures\n",total,failures);
    return failures?1:0;
}

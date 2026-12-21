/* Census of sockets on the stock loaded scene for each installed geometry. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fe_showroom_car.h"

static int parts_library(const char *name) {
    static const char *names[]={"SPOILER_HATCH","BRAKES","MIRRORS_BODY","ROOF",
        "PLATES","SPOILER_SUV","MIRRORS_HUMMER","MIRRORS_SUV","WHEELS",
        "EXHAUST","MIRRORS_POST","SPOILER"};
    for(size_t i=0;i<sizeof names/sizeof names[0];i++)
        if(!strcmp(name,names[i]))return 1;
    return 0;
}

int main(void) {
    const char *root=getenv("OPENUG2_DATA");
    if(!root || !*root) { puts("car lamp sockets: SKIP (OPENUG2_DATA not set)"); return 0; }
    char dir[2048],path[4096];
    snprintf(dir,sizeof dir,"%s/CARS",root);
    DIR *dp=opendir(dir);
    if(!dp) { perror(dir); return 1; }
    const uint32_t keys[]={0x9db90133u,0xd09091c6u,0x31a66786u,0xbf700a79u,0xa2a2fc7cu};
    int cars=0,fail=0,totals[N2_LAMP_COUNT]={0};
    struct dirent *entry;
    while((entry=readdir(dp))) {
        if(entry->d_name[0]=='.' || parts_library(entry->d_name))continue;
        snprintf(path,sizeof path,"%s/%s/GEOMETRY.BIN",dir,entry->d_name);
        FILE *f=fopen(path,"rb"); if(!f)continue; fclose(f);
        long len=0; unsigned char *data=n2_read_file(path,&len);
        N2Scene car={0};
        if(!data || n2_load_car(data,len,&car,NULL,0,NULL)<=0) {
            fprintf(stderr,"cannot load %s\n",path); fail++; free(data); n2_free_scene(&car); continue;
        }
        N2CarLampSocket lamps[N2_LAMP_COUNT];
        n2_car_lamp_sockets(data,len,&car,lamps);
        printf("%s:",entry->d_name); cars++;
        for(int i=0;i<N2_LAMP_COUNT;i++) {
            float frame[16]; int found;
            if(i<4) found=fe_showroom_lamp_frame(data,len,&car,i/2,i%2,frame);
            else {
                found=0;
                for(int j=0;j<car.count && !found;j++)
                    if(car.meshes[j].car_part==N2_PART_TAILLIGHT+1)
                        found=fe_showroom_marker(data,len,car.meshes[j].car_source,keys[i],frame);
                if(!found)found=n2_car_socket_frame(data,len,&car,keys[i],frame,1)>0;
            }
            float norm=found?hypotf(hypotf(frame[8],frame[9]),frame[10]):0;
            found=found && isfinite(norm) && norm>=1e-6f;
            if(lamps[i].present!=found)fail++;
            if(found) {
                totals[i]++;
                for(int k=0;k<3;k++)
                    if(fabsf(lamps[i].position[k]-frame[12+k])>1e-5f ||
                       fabsf(lamps[i].axis[k]-frame[8+k]/norm)>1e-5f)fail++;
            } else for(int k=0;k<3;k++)
                if(lamps[i].position[k]!=0 || lamps[i].axis[k]!=0)fail++;
            printf(" %08x=%s",keys[i],lamps[i].present?"yes":"no");
        }
        putchar('\n');
        n2_free_scene(&car); free(data);
    }
    closedir(dp);
    printf("car lamp sockets: %d cars; counts %d %d %d %d %d; %d failures\n",cars,totals[0],totals[1],totals[2],totals[3],totals[4],fail);
    return fail || !cars;
}

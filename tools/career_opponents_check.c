/* Installed event roster comparison. The model selector is shared with the host. */
#include "career_opponents.h"
#include "nfsu2.h"
#include <dirent.h>
#include <sys/stat.h>

static CareerData cd;
static RaceAiSource source;
static int compare_name(const void *a,const void *b) { return strcmp(a,b); }
int main(int argc,char **argv) {
    if(argc!=2)return 2;
    char file[1024],names[64][64];int count=0;
    const char *player="240SX";
    snprintf(file,sizeof file,"%s/CARS",argv[1]);DIR *dir=opendir(file);
    if(!dir)return 2;
    if(!cd_load(&cd,argv[1])){closedir(dir);return 2;}
    struct dirent *entry;
    while((entry=readdir(dir))) {
        struct stat st;
        if(entry->d_name[0]=='.' || cd_car_type(&cd,entry->d_name)<0)continue;
        snprintf(file,sizeof file,"%s/CARS/%s/TEXTURES.BIN",argv[1],entry->d_name);
        if(stat(file,&st) || !S_ISREG(st.st_mode) || st.st_size<=0)continue;
        snprintf(file,sizeof file,"%s/CARS/%s/GEOMETRY.BIN",argv[1],entry->d_name);
        if(stat(file,&st) || !S_ISREG(st.st_mode) || st.st_size<=0)continue;
        if(count==64 || strlen(entry->d_name)>=64){closedir(dir);return 2;}
        snprintf(names[count++],64,"%.63s",entry->d_name);
    }
    closedir(dir);qsort(names,(size_t)count,sizeof names[0],compare_name);
    char old_names[64][64];int old_count=0;
    for(int k=0;k<count;k++)if(strcmp(names[k],player))memcpy(old_names[old_count++],names[k],64);
    if(!old_count) {
        fprintf(stderr,"opponent comparison requires an installed car other than %s\n",player);
        return 2;
    }
    long length=0;snprintf(file,sizeof file,"%s/GLOBAL/GLOBALB.BUN",argv[1]);
    unsigned char *bytes=n2_read_file(file,&length);
    if(!bytes || !race_ai_source_read(bytes,length,&source)){free(bytes);return 2;}
    free(bytes);
    puts("# Installed career opponent comparison\n");
    puts("Player: 240SX; sorted installed racing models; first heat event id seeds ordinary choices.\n"
         "Counts and easy/medium/hard skills were already event-specific and are retained.\n"
         "Each numbered opponent lists its old shared model and its selected model; named presets retain fitted parts and paint.\n"
         "All installed career records are included, including scripted and stage-zero records.\n");
    puts("| Event | Count before → after | Skills E/M/H before = after, by opponent | Cars before → after, by opponent |\n|---|---:|---|---|");
    int rows=0,drivers=0,named=0,suv=0,changed=0,bad=0;
    for(int r=0;r<cd.nrace;r++) {
        const CdRace *race=cd.race+r;const RaceAiSourceEvent *event=NULL;
        for(int e=0;e<source.count;e++)if(source.event[e].key==race->name_hash)event=source.event+e;
        if(!event || event->count!=race->nai){bad++;continue;}
        CareerOpponentCar chosen[CD_MAX_OPPONENTS]={0};
        printf("| %s | %u → %u |",race->name,race->nai,race->nai);
        for(int k=0;k<event->count;k++) {
            const RaceAiSourceDriver *d=event->driver+k;
            printf(" %d: %s %u/%u/%u%s",k+1,d->name,d->skill[0],d->skill[1],d->skill[2],k+1<event->count?";":"");
        }
        printf(" | ");
        for(int k=0;k<event->count;k++) {
            chosen[k]=career_opponent_car(&cd,event,names,count,player,race->suv,
                race->nheat?race->heat[0].track:0,k,chosen,k,NULL);
            const char *old=old_names[(k%2)*old_count/2];
            printf("%d: %s → %s%s%s%s%s",k+1,old,chosen[k].car,
                chosen[k].preset[0]?" (":"",chosen[k].preset,chosen[k].preset[0]?")":"",k+1<event->count?"; ":"");
            bad+=!chosen[k].car[0];changed+=strcmp(old,chosen[k].car)!=0;
            named+=chosen[k].preset[0]!=0;suv+=race->suv!=0;
            if(!chosen[k].preset[0] && career_opponent_suv(chosen[k].car)!=(race->suv!=0))bad++;
            for(int j=0;j<k;j++)if(!chosen[k].preset[0] && !strcmp(chosen[k].car,chosen[j].car))bad++;
            drivers++;
        }
        puts(" |");rows++;
    }
    fprintf(stderr,"opponent comparison: %d events, %d opponents, %d model changes, %d named presets, %d SUV slots, %d errors: %s\n",
        rows,drivers,changed,named,suv,bad,bad?"FAIL":"PASS");
    return bad!=0 || rows!=cd.nrace;
}

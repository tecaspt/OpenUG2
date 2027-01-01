/* Offline installed-data coverage; never starts the game. */
#include "race_intro.h"
#include "career_data.h"
#include "nfsu2.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
static int failures, selections, loaded, absent, examples, unflashed_cuts;
static unsigned char seen[100][10];
static unsigned char path_checked[100];
static RaceIntro pick, scene;
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x); failures++; } } while(0)
static int finish(RaceIntro *r) {
    int ticks=0,state=0;
    while(r->running && ticks<40000) { state=race_intro_step(r); ticks++; }
    CHECK(state==RACE_INTRO_GO && race_intro_step(r)==RACE_INTRO_DONE); return ticks;
}
static void clocks(RaceIntro *r) {
    race_intro_start(r,0); CHECK(finish(r)==2*r->b);
    race_intro_start(r,1); CHECK(r->tick==2*r->c); CHECK(finish(r)==2*(r->b-r->c));
    race_intro_start(r,0); race_intro_step(r); race_intro_skip(r);
    CHECK(r->tick==2*r->c && !race_intro_cinematic(r));
    int tick=r->tick; race_intro_skip(r); CHECK(r->tick==tick);
    CHECK(finish(r)==2*(r->b-r->c));
}
static int matching(const NisFlyoverTrack *c,const NisEventTrack *e,float shift) {
    int cuts=0,flashes=0,matched=0;
    for(int j=0;j<e->n;j++)if(e->ev[j].kind==NIS_EV_FLASH && e->ev[j].frame<c->ticks*.5f-2)flashes++;
    for(int i=1;i<c->count;i++) {
        const NisFlyoverKey *a=&c->keys[i-1],*b=&c->keys[i]; float delta=0;
        for(int k=0;k<3;k++)delta+=fabsf(a->eye[1][k]-b->eye[0][k])+fabsf(a->look[1][k]-b->look[0][k]);
        if(delta<.01f)continue;
        cuts++; float frame=b->time*c->ticks*.5f;
        for(int j=0;j<e->n;j++)if(e->ev[j].kind==NIS_EV_FLASH && fabsf(frame-e->ev[j].frame-shift)<=2) { matched++; break; }
    }
    if(shift==0 && cuts>matched) {
        unflashed_cuts+=cuts-matched;
        printf("authored data exception: %d camera cut(s) without SCREEN_FLASH\n",cuts-matched);
    }
    return cuts>0 && matched==flashes;
}
static void inspect(const char *root,int event,int type,int cars,int slot,const RaceIntroContext *ctx,unsigned seed) {
    CHECK(race_intro_load_players(&scene,root,event,type,cars,slot,ctx,1,seed)); if(!scene.ready)return;
    CHECK(scene.scene==pick.scene && scene.track==pick.track);
    CHECK(scene.npath>=scene.cars && scene.camera.ticks==2*scene.c); clocks(&scene); loaded++;
    if(scene.scene==14 || scene.scene==22 || scene.scene==24 || scene.scene==26) {
        int extra=scene.scene!=14;
        CHECK(scene.cars==2 && scene.npath==(extra?4:2));
        race_intro_start(&scene,1);
        float pos[4][3]={{0}},yaw[4]={0};
        int count=extra?4:2;
        for(int i=0;i<count;i++) {
            int ok=race_intro_car_pose(&scene,i,pos[i],&yaw[i]); CHECK(ok);
            if(ok) {
                CHECK(isfinite(yaw[i]));
                for(int k=0;k<3;k++) CHECK(isfinite(pos[i][k]));
                for(int j=0;j<i;j++) CHECK(fabsf(pos[i][0]-pos[j][0])+fabsf(pos[i][1]-pos[j][1])+fabsf(pos[i][2]-pos[j][2])>.01f);
            }
        }
        float unused[3],heading;
        CHECK(!race_intro_car_pose(&scene,count,unused,&heading));
        path_checked[scene.scene]=1;
    }
    char path[1024]; long length=0;
    snprintf(path,sizeof path,"%s/NIS/Scene_IntroNis%02d_EvtTrk.txt",root,scene.scene);
    unsigned char *text=n2_read_file(path,&length); CHECK(text && length>0);
    if(text && length>0) {
        NisEventTrack events; nis_events_parse(&events,(const char *)text,(size_t)length);
        int flashes=0; for(int j=0;j<events.n;j++)if(events.ev[j].kind==NIS_EV_FLASH)flashes++;
        if(flashes) {
            int before=unflashed_cuts;
            CHECK(matching(&scene.camera,&events,0)); CHECK(!matching(&scene.camera,&events,10));
            CHECK(unflashed_cuts-before==(scene.scene==10 && scene.track==1));
            printf("cut/flash control: scene %d track %d checked\n",scene.scene,scene.track);
        }
    }
    free(text);
}
static void context(const char *root,const unsigned char *common,size_t length,int event,int type,int cars,int career,int suv,int reverse) {
    if(career && examples<5) {
        RaceIntroContext ex={1u<<(cars-1),cars,1,suv,2,reverse};
        if(race_intro_select_players(&pick,common,length,event,type,cars,&ex,(unsigned)event)) {
            printf("career example: event %d cars %d grid slot %d seed %d -> IntroNis%02d track %d\n",event,cars,cars,event,pick.scene,pick.track); examples++;
        }
    }
    for(int slot=1;slot<=cars;slot++)for(unsigned seed=0;seed<64;seed++) {
        RaceIntroContext ctx={1u<<(slot-1),slot,1,suv,2,reverse};
        if(!race_intro_select_players(&pick,common,length,event,type,cars,&ctx,seed)) { absent++; continue; }
        selections++; CHECK(pick.scene>0 && pick.scene<100 && pick.track>=0 && pick.track<10);
        if(pick.scene<=0 || pick.scene>=100 || pick.track<0 || pick.track>=10)continue;
        if(!seen[pick.scene][pick.track]) { seen[pick.scene][pick.track]=1; inspect(root,event,type,cars,slot,&ctx,seed); }
    }
}
static void missing_opening(const char *root,const unsigned char *common,size_t size) {
    if(!race_intro_select(&pick,common,size,4011,1,4,4,0)) { CHECK(0); return; }
    int opening=pick.scene;
    if(!race_intro_select_fallback(&pick,common,size,4011,1,4,4,0)) { CHECK(0); return; }
    int fallback=pick.scene,track=pick.track;
    /* Never write the damaged fixture through a link to the installed scene. */
    if(opening==fallback) { CHECK(opening!=fallback); return; }
    char fixture[]="build/scratch/variants-missing-XXXXXX";
    if(!mkdtemp(fixture)) { CHECK(0); return; }
    char global[1024],nis[1024],from[2048],to[2048];
    snprintf(global,sizeof global,"%s/GLOBAL",fixture); CHECK(mkdir(global,0700)==0);
    snprintf(nis,sizeof nis,"%s/NIS",fixture); CHECK(mkdir(nis,0700)==0);
    const char *names[]={"GLOBAL/InGameCommon.bun","GLOBAL/InGameRace.bun",NULL,NULL};
    char bundle[128],events[128];
    snprintf(bundle,sizeof bundle,"NIS/Scene_IntroNis%02d_BundleB.bun",fallback);
    snprintf(events,sizeof events,"NIS/Scene_IntroNis%02d_EvtTrk.txt",fallback);
    names[2]=bundle; names[3]=events;
    for(int i=0;i<4;i++) {
        snprintf(from,sizeof from,"%s/%s",root,names[i]); snprintf(to,sizeof to,"%s/%s",fixture,names[i]);
        CHECK(symlink(from,to)==0);
    }
    CHECK(race_intro_load(&scene,fixture,4011,1,4,4,0));
    CHECK(scene.scene==fallback && scene.track==track);
    /* Keep camera/paths intact while invalidating a declared character transform. */
    char opening_bundle[128],opening_events[128]; long bytes=0;
    snprintf(opening_bundle,sizeof opening_bundle,"NIS/Scene_IntroNis%02d_BundleB.bun",opening);
    snprintf(opening_events,sizeof opening_events,"NIS/Scene_IntroNis%02d_EvtTrk.txt",opening);
    snprintf(from,sizeof from,"%s/%s",root,opening_bundle);
    unsigned char *damaged=n2_read_file(from,&bytes); CHECK(damaged && bytes>0);
    if(damaged && bytes>0) {
        N2Leaf actor; int count=0;
        n2_find_leaves(damaged,0,bytes,0x37040u,&actor,&count,1); CHECK(count==1 && actor.size>=28);
        if(count==1 && actor.size>=28) {
            memset(damaged+actor.off+24,0xff,4);
            snprintf(to,sizeof to,"%s/%s",fixture,opening_bundle);
            FILE *f=fopen(to,"wbx"); CHECK(f);
            if(f) {
                CHECK(fwrite(damaged,1,(size_t)bytes,f)==(size_t)bytes);
                CHECK(fclose(f)==0);
                snprintf(to,sizeof to,"%s/%s",fixture,opening_events);
                snprintf(from,sizeof from,"%s/%s",root,opening_events);
                if(symlink(from,to)==0) {
                    CHECK(race_intro_load(&scene,fixture,4011,1,4,4,0));
                    CHECK(scene.scene==fallback && scene.track==track);
                    CHECK(unlink(to)==0);
                } else CHECK(0);
                snprintf(to,sizeof to,"%s/%s",fixture,opening_bundle); CHECK(unlink(to)==0);
            }
        }
        free(damaged);
    }
    snprintf(to,sizeof to,"%s/%s",fixture,events); CHECK(unlink(to)==0);
    CHECK(!race_intro_load(&scene,fixture,4011,1,4,4,0) && !scene.ready);
    for(int i=0;i<3;i++) { snprintf(to,sizeof to,"%s/%s",fixture,names[i]); CHECK(unlink(to)==0); }
    CHECK(rmdir(global)==0 && rmdir(nis)==0 && rmdir(fixture)==0);
}
int main(int argc,char **argv) {
    if(argc!=2 || !argv[1][0]) { fprintf(stderr,"data root required\n"); return 2; }
    char *root=realpath(argv[1],NULL); if(!root) { perror(argv[1]); return 2; }
    char path[1024]; long length=0,global_length=0;
    snprintf(path,sizeof path,"%s/GLOBAL/InGameCommon.bun",root); unsigned char *common=n2_read_file(path,&length);
    snprintf(path,sizeof path,"%s/GLOBAL/GLOBALB.BUN",root); unsigned char *global=n2_read_file(path,&global_length);
    static CareerData career; CHECK(cd_load(&career,root)); CHECK(common && global); if(!common || !global)return 1;
    int events=0;
    for(int i=0;i<career.nrace;i++)for(int h=0;h<career.race[i].nheat;h++) {
        CdRace *r=&career.race[i]; N2EventInfo info;
        CHECK(n2_event_info(global,global_length,r->heat[h].track,&info));
        if(!n2_event_info(global,global_length,r->heat[h].track,&info))continue;
        context(root,common,(size_t)length,r->heat[h].track,info.intro_type,r->nai+1,1,r->suv,r->heat[h].dir); events++;
    }
    for(int type=0;type<=7;type++)for(int cars=1;cars<=RACE_INTRO_CARS;cars++)context(root,common,(size_t)length,0,type,cars,0,0,0);
    CHECK(path_checked[14] && path_checked[22] && path_checked[24] && path_checked[26]);
    N2Leaf candidates; int tables=0;
    n2_find_leaves(common,0,length,0x37070u,&candidates,&tables,1);
    CHECK(tables==1); if(tables==1)CHECK(loaded==(int)n2_u32(common+candidates.off));
    missing_opening(root,common,(size_t)length);
    CHECK(!race_intro_select(&pick,common,(size_t)length,0,1,4,0,0));
    CHECK(!race_intro_load(&scene,"build/scratch/missing-intro-data",0,1,4,1,0));
    memset(&scene,0,sizeof scene); race_intro_start(&scene,0); CHECK(finish(&scene)==2*RACE_INTRO_FALLBACK_B);
    printf("authored cuts without flash: %d\n",unflashed_cuts);
    printf("variants: %d career heats; %d selections; %d scene/tracks loaded; %d absent; %d failures\n",events,selections,loaded,absent,failures);
    free(common); free(global); free(root); return failures!=0;
}

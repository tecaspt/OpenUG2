/* Synthetic flat pavement/source paths: all selectable field sizes and B-only selection. */
#include "ai.h"
#include "world.h"
#include <assert.h>
#include <sys/stat.h>
#include <unistd.h>
static void fixture(const char *root) {
    char file[512];snprintf(file,sizeof file,"%s/ROUTESTEST/Paths1.bin",root);
    unsigned char paths[128]={0};uint32_t head[]={0x34148,120};memcpy(paths,head,8);
    for(int k=0;k<5;k++){float x=k*50;memcpy(paths+8+k*24,&x,4);}
    FILE *f=fopen(file,"wb");assert(f&&fwrite(paths,1,sizeof paths,f)==sizeof paths);fclose(f);
    for(int reverse=0;reverse<2;reverse++) {
        unsigned char data[436]={0};uint32_t header[]={0x80034120,428,0x34121,420};memcpy(data,header,16);
        uint32_t pair=5|(5<<16);memcpy(data+24+44,&pair,4);
        for(int k=0;k<5;k++) {
            float point[]={reverse?200-k*50:k*50,0,k*50};memcpy(data+24+128+k*56+4,point,sizeof point);
            uint16_t width[]={8*256,8*256};memcpy(data+24+128+k*56+24,width,4);
        }
        snprintf(file,sizeof file,"%s/ROUTESTEST/Routes1%c.bin",root,reverse?'B':'F');
        f=fopen(file,"wb");assert(f&&fwrite(data,1,sizeof data,f)==sizeof data);fclose(f);
    }
}
int main(void) {
    char root[192],dir[512],file[560];snprintf(root,sizeof root,"%.140s/m7-field-XXXXXX",getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");assert(mkdtemp(root));
    snprintf(dir,sizeof dir,"%s/ROUTESTEST",root);assert(!mkdir(dir,0700));fixture(root);
    float floor[]={-30,-30,0,0,0,230,-30,0,0,0,230,30,0,0,0,-30,30,0,0,0};
    uint16_t idx[]={0,1,2,0,2,3};N2Mesh mesh={.verts=floor,.nverts=4,.idx=idx,.nidx=6,.cat=N2_ROAD};
    N2Scene scene={.meshes=&mesh,.count=1,.cap=1};float bounds[][4]={{-30,-30,230,30}};
    WGroundGrid grid={0};assert(world_ground_grid_build(&grid,&scene,bounds));world_ground_grid_activate(&grid);
    phys_wall_index_build(NULL,NULL,0);
    WEvent e={.id=1,.reg="TEST",.npoly=3,.poly={{0,0},{100,0},{200,0}},.info={.kind=N2_RACE_SPRINT}};
    for(int reverse=0;reverse<2;reverse++)for(int count=0;count<=N_RACE_AI;count++) {
        RrOptions o=rr_options_default();o.opponents=count;o.reverse=reverse;
        AiTrafficWorld world={.scene=&scene,.race_options=&o};
        WRace race={.active=1,.kind=N2_RACE_SPRINT,.maxlaps=1,.ngate=3,.ngrid=8,.grid_named=1,.grid_heading=reverse?3.14159265f:0};
        for(int k=0;k<3;k++)race.gate[k]=(WGate){.x=reverse?200-k*100:k*100,.dx=reverse?-1:1,.half=22};
        for(int k=0;k<8;k++){race.grid[k][0]=reverse?180+(k/2)*6:20-(k/2)*6;race.grid[k][1]=k%2?3:-3;}
        AiCar player={.pos={reverse?180:20,0,0},.head=race.grid_heading,.half_length=2,.half_width=.85f,.height=1.5f};
        AiCar cars[N_RACE_AI];AiRace drivers[N_RACE_AI];N2Path path={0};
        for(int k=0;k<N_RACE_AI;k++)cars[k]=(AiCar){.half_length=2,.half_width=.85f,.height=1.5f};
        int got=ai_race_prepare(root,&e,&race,&world,&path,cars,drivers,&player,NULL);
        assert(got==count&&path.n>=2);
        assert(reverse?path.xy[0]>path.xy[2*path.n-2]:path.xy[0]<path.xy[2*path.n-2]);
        for(int k=0;k<got;k++)assert(drivers[k].entrant_id==k+1&&!drivers[k].eliminated&&cars[k].ride.contact_mask==15);
        free(path.xy);
    }
    /* A downhill split field contains the two local players even though the
       downhill options report no AI opponents. */
    for(int opponents=0;opponents<=1;opponents++) {
        RrOptions o=rr_options_default();o.opponents=opponents;
        AiTrafficWorld world={.scene=&scene,.race_options=&o,.race_split=1};
        WEvent event=e;event.info.kind=N2_RACE_DRIFT;event.info.downhill=1;
        WRace race={.active=1,.kind=N2_RACE_DRIFT,.maxlaps=1,.ngate=3,.ngrid=8,.grid_named=1};
        for(int k=0;k<3;k++)race.gate[k]=(WGate){.x=k*100,.dx=1,.half=22};
        for(int k=0;k<8;k++){race.grid[k][0]=20-(k/2)*6;race.grid[k][1]=k%2?3:-3;}
        AiCar player={.pos={20,0,0},.half_length=2,.half_width=.85f,.height=1.5f};
        AiCar cars[N_RACE_AI];AiRace drivers[N_RACE_AI];N2Path path={0};
        for(int k=0;k<N_RACE_AI;k++)cars[k]=(AiCar){.half_length=2,.half_width=.85f,.height=1.5f};
        assert(ai_race_prepare(root,&event,&race,&world,&path,cars,drivers,&player,NULL)==1);
        assert(path.n>=2 && drivers[0].entrant_id==1 && drivers[0].progress.kind==N2_RACE_DRIFT);
        assert(player.ride.contact_mask==15 && cars[0].ride.contact_mask==15);
        assert(!phys_ai_overlap(&player,&cars[0]));
        free(path.xy);path=(N2Path){0};
        race.ngrid=1;
        assert(!ai_race_prepare(root,&event,&race,&world,&path,cars,drivers,&player,NULL));
        free(path.xy);
    }
    /* Each network owner must derive the same physical four-person URL field.
       Slot zero is local; remote slots retain player-number order. */
    for(int downhill=0;downhill<2;downhill++)
    for(int own=0;own<4;own++)for(int laps=downhill?1:2;laps<=(downhill?1:10);laps+=8) {
        RrOptions o=rr_options_default();o.opponents=3;o.traffic=0;
        AiTrafficWorld world={.scene=&scene,.race_options=&o,.race_humans=4};
        WEvent event=e;event.info.kind=downhill?N2_RACE_DRIFT:N2_RACE_URL;event.info.downhill=downhill;
        WRace race={.active=1,.kind=event.info.kind,.maxlaps=laps,.ngate=3,.ngrid=8,.grid_named=1};
        for(int k=0;k<3;k++)race.gate[k]=(WGate){.x=k*100,.dx=1,.half=22};
        for(int k=0;k<8;k++){race.grid[k][0]=20-(k/2)*6;race.grid[k][1]=k%2?3:-3;}
        AiCar player={.pos={20,0,0},.half_length=2,.half_width=.85f,.height=1.5f};
        AiCar cars[N_RACE_AI];AiRace drivers[N_RACE_AI];N2Path path={0};
        int slots[N_RACE_AI+1]={own+1},at=1;
        for(int k=0;k<4;k++)if(k!=own)slots[at++]=k+1;
        for(int k=0;k<N_RACE_AI;k++)cars[k]=(AiCar){.half_length=2,.half_width=.85f,.height=1.5f};
        assert(ai_race_prepare(root,&event,&race,&world,&path,cars,drivers,&player,slots)==3);
        assert(path.n>=2 && race.maxlaps==laps && player.ride.contact_mask==15);
        for(int k=0;k<4;k++) {
            AiCar *car=k?&cars[k-1]:&player;
            assert(car->ride.contact_mask==15 && car->pos[2]==0);
            assert(car->pos[0]==race.grid[slots[k]-1][0] && car->pos[1]==race.grid[slots[k]-1][1]);
            if(k)assert(drivers[k-1].progress.maxlaps==laps);
            for(int j=0;j<k;j++)assert(!phys_ai_overlap(car,j?&cars[j-1]:&player));
        }
        free(path.xy);path=(N2Path){0};
        if(downhill) {
            WRace short_grid=race;short_grid.ngrid=1;
            assert(!ai_race_prepare(root,&event,&short_grid,&world,&path,cars,drivers,&player,slots) && !path.n);
            world.race_humans=0;
            assert(!ai_race_prepare(root,&event,&race,&world,&path,cars,drivers,&player,slots) && !path.n);
            o.opponents=0;
            assert(!ai_race_prepare(root,&event,&race,&world,&path,cars,drivers,&player,NULL) && path.n>=2);
            free(path.xy);
        }
    }
    snprintf(file,sizeof file,"%s/Routes1B.bin",dir);assert(!unlink(file));
    for(int bad=0;bad<2;bad++) {
        if(bad){FILE *f=fopen(file,"wb");assert(f);fputs("invalid synthetic route",f);fclose(f);}
        RrOptions o=rr_options_default();o.opponents=1;o.reverse=1;
        AiTrafficWorld world={.scene=&scene,.race_options=&o};
        WRace race={.active=1,.ngate=3,.ngrid=8};AiCar player={0},cars[N_RACE_AI]={0};AiRace drivers[N_RACE_AI];N2Path path={0};
        assert(ai_race_prepare(root,&e,&race,&world,&path,cars,drivers,&player,NULL)==0&&path.n==0);
    }
    const char *names[]={"Paths1.bin","Routes1F.bin","Routes1B.bin"};
    for(int k=0;k<3;k++){snprintf(file,sizeof file,"%s/%s",dir,names[k]);assert(!unlink(file));}
    assert(!rmdir(dir)&&!rmdir(root));world_ground_grid_activate(NULL);world_ground_grid_free(&grid);
    puts("race_options_field_test: PASS (0..5 opponents, source F/B orientation, supported grids, four human URL/downhill fields, solo and split downhill, short grid and missing/corrupt B rejection)");return 0;
}

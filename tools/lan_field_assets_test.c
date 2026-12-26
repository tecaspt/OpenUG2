/* Read-only installed-course check; no stored course tables or socket use. */
#include "ai.h"
#include "world.h"
#include "world_scenery.h"
#include "resource.h"
#include "lan.h"
#include "lan_peer_grid.h"
#include <assert.h>

static int field(const char *data,const char *root,const WEvent *event,int reverse) {
    int drag=event->info.kind==N2_RACE_DRAG,people=lan_capacity((uint32_t)event->id,event->info.kind);
    World *w=calloc(1,sizeof *w);assert(w);
    char region[64];snprintf(region,sizeof region,"STREAM%s",event->reg);
    w->neighborhood.nreg=1;snprintf(w->neighborhood.rgn[0].name,64,"%s",region);
    assert(world_city_load(&w->city,&w->neighborhood,root,region));
    int ev=-1;for(int k=0;k<w->city.nev;k++)if(w->city.ev[k].id==event->id)ev=k;
    assert(ev>=0 && world_race_start_direction(w,root,ev,event->info.downhill || drag?1:2,reverse,NULL,0));
    WRace *race=&w->city.race;
    assert(race->grid_named && race->ngrid>=people);
    if(drag) {
        float grid[LAN_PLAYERS][3],heading=0;
        LanRace settings={.event=(uint32_t)event->id,.laps=1,.reverse=(uint8_t)reverse};
        int mask=peer_grid(data,&settings,grid,&heading);
        assert((mask & ((1<<people)-1))==((1<<people)-1) && heading==race->grid_heading);
        for(int k=0;k<people;k++) {
            assert(!memcmp(grid[k],race->grid[k],sizeof grid[k]));
            float x=grid[k][0]-grid[0][0],y=grid[k][1]-grid[0][1];
            LanPose pose={.heading=heading,.pos={grid[0][0],grid[0][1],grid[0][2]}};
            peer_beside(&pose,x*cosf(heading)+y*sinf(heading),-x*sinf(heading)+y*cosf(heading));
            assert(hypotf(pose.pos[0]-grid[k][0],pose.pos[1]-grid[k][1])<.001f);
        }
    }
    for(int k=0;k<race->ngrid;k++)for(int j=0;j<k;j++)
        assert(hypotf(race->grid[k][0]-race->grid[j][0],race->grid[k][1]-race->grid[j][1])>0);
    WorldNeighborhood *nb=calloc(1,sizeof *nb);assert(nb);
    WLoadOptions opt={.enabled=1,.focus_x=race->grid[0][0],.focus_y=race->grid[0][1],
        .view_radius=6000,.scenery_event=event->id,.scenery_markers=WG_MARKERS_NONE};
    assert(world_neighborhood_load(nb,root,region,&opt));
    world_ground_grid_activate(&nb->grid);
    float (*walls)[4]=calloc(nb->scene.count,sizeof *walls);
    float (*heights)[2]=calloc(nb->scene.count,sizeof *heights);
    int *sources=calloc(nb->scene.count,sizeof *sources);assert(walls && heights && sources);
    int n=phys_collect_walls(&nb->scene,walls,sources,heights,nb->scene.count);
    phys_wall_index_build(walls,heights,n);
    RrOptions options=rr_options_default();options.opponents=people-1;options.traffic=0;options.reverse=reverse;
    AiTrafficWorld world={.scene=&nb->scene,.obst=walls,.obstz=heights,.obstsrc=sources,.nobst=n,
        .race_options=&options,.race_humans=people};
    AiCar player={.half_length=2,.half_width=.85f,.height=1.5f},cars[N_RACE_AI];
    memcpy(player.pos,race->grid[0],sizeof player.pos);player.head=race->grid_heading;
    for(int k=0;k<N_RACE_AI;k++)cars[k]=player;
    AiRace drivers[N_RACE_AI];N2Path path={0};int slots[LAN_PLAYERS]={1,2,3,4,5,6};
    int got=0,ok=1;
    for(int size=drag?2:people;size<=people && ok;size++) {
        world.race_humans=size;options.opponents=size-1;
        for(int own=0;own<size && ok;own++) {
            slots[0]=own+1;
            for(int k=0,at=1;k<size;k++)if(k!=own)slots[at++]=k+1;
            got=ai_race_prepare(root,event,race,&world,&path,cars,drivers,&player,slots);
            ok=got==size-1 && path.n>=2;
            for(int k=0;k<size && ok;k++) {
                AiCar *car=k?&cars[k-1]:&player;int source=-1;
                for(int j=0;j<race->ngrid;j++)if(car->pos[0]==race->grid[j][0] && car->pos[1]==race->grid[j][1])source=j;
                WGroundHit hit;int surface=world_ground_hit(&nb->scene,car->pos[0],car->pos[1],car->pos[2],&hit);
                ok=source>=0 && (!(drag || event->info.kind==N2_RACE_URL) || source==slots[k]-1) && surface==WSURF_ROAD && car->ride.contact_mask==15;
                for(int j=0;j<k;j++)if(phys_ai_overlap(car,j?&cars[j-1]:&player))ok=0;
            }
        }
    }
    if(drag && ok) {
        WRace short_grid=*race;short_grid.ngrid=people-1;
        free(path.xy);path=(N2Path){0};
        assert(!ai_race_prepare(root,event,&short_grid,&world,&path,cars,drivers,&player,slots));
        WRace bad_grid=*race;bad_grid.grid[0][0]=NAN;
        assert(!ai_race_prepare(root,event,&bad_grid,&world,&path,cars,drivers,&player,slots));
    }
    printf("LAN-FIELD %d %s downhill=%d reverse=%d markers=%d remote=%d %s\n",event->id,
        n2_race_name(event->info.kind),event->info.downhill,reverse,race->ngrid,got,ok?"PASS":"FAIL");
    free(path.xy);phys_wall_index_build(NULL,NULL,0);world_ground_grid_activate(NULL);
    free(walls);free(heights);free(sources);world_neighborhood_free(nb);free(nb);
    world_city_free(&w->city);free(w);world_props_reset();return ok;
}
int main(int argc,char **argv) {
    const char *data=argc>1?argv[1]:getenv("OPENUG2_DATA");
    if(!data){fprintf(stderr,"Usage: lan_field_assets_test DATAROOT\n");return 2;}
    char root[1024],tracks[16][64];snprintf(root,sizeof root,"%s/TRACKS",data);
    World *catalog=calloc(1,sizeof *catalog);assert(catalog);int selected=0;
    int n=res_list_tracks(root,tracks,16,"",&selected);
    for(int k=0;k<n;k++)if(!strncmp(tracks[k],"STREAM",6))
        snprintf(catalog->neighborhood.rgn[catalog->neighborhood.nreg++].name,64,"%.63s",tracks[k]);
    world_load_events(catalog,root);int tested=0,failed=0;
    for(int k=0;k<catalog->city.nev;k++) {
        WEvent *e=&catalog->city.ev[k];
        if(e->info.kind!=N2_RACE_URL && e->info.kind!=N2_RACE_DRAG && !e->info.downhill)continue;
        tested++;if(!field(data,root,e,0))failed++;
        if(e->info.kind==N2_RACE_DRAG && e->info.allows_reverse) {
            tested++;if(!field(data,root,e,1))failed++;
        }
    }
    free(catalog);assert(tested>0);
    printf("lan_field_assets_test: %d courses, %d failures\n",tested,failed);return failed?1:0;
}

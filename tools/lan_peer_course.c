#include "lan_peer_course.h"
#include "ai.h"
#include "car_body_bounds.h"
#include "lan_course.h"
#include "lan_event.h"
#include "resource.h"
#include "world_scenery.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Return the same unpacked car records used by the game. */
static unsigned char *peer_global(const char *data,long *length) {
    char file[1024];
    *length=0;
    if(snprintf(file,sizeof file,"%s/GLOBAL/GLOBALB.BUN",data)>=(int)sizeof file)return NULL;
    unsigned char *bytes=n2_read_file(file,length);
    if(bytes)return bytes;
    if(snprintf(file,sizeof file,"%s/GLOBAL/GlobalB.lzc",data)>=(int)sizeof file)return NULL;
    long packed_len=0;
    unsigned char *packed=n2_read_file(file,&packed_len);
    if(!packed)return NULL;
    if(packed_len>=16 && packed_len<=INT_MAX && !memcmp(packed,"JDLZ",4)) {
        uint32_t size=n2_u32(packed+8);
        if(size && size<(1u<<28)) {
            bytes=malloc(size);
            if(bytes) {
                *length=n2_jdlz(packed,(int)packed_len,bytes,(int)size);
                if(*length<=0){free(bytes);bytes=NULL;*length=0;}
            }
        }
    }
    free(packed);
    return bytes;
}

static int peer_car(const char *data,const char *name,const unsigned char *global,
                    long global_len,AiCar *car) {
    char file[1024];
    if(snprintf(file,sizeof file,"%s/CARS/%s/GEOMETRY.BIN",data,name)>=(int)sizeof file)return 0;
    long length=0;
    unsigned char *bytes=n2_read_file(file,&length);
    if(!bytes)return 0;
    N2Scene scene={0};
    N2WheelAttr wheel;
    float bounds[6];
    int ok=length>0 && n2_load_car(bytes,length,&scene,NULL,0,NULL)>0 &&
           car_body_bounds(&scene,bounds) &&
           n2_global_wheel_attr(global,global_len,name,&wheel);
    if(ok) {
        N2CarProfile profile;
        N2PhysicsAttr physics;
        n2_car_profile(&scene,name,WHEEL_SEED_FRONTF,WHEEL_SEED_REARF,
                       WHEEL_SEED_TRACKF,n2_car_brake_radius(bytes,0,length),&profile);
        *car=(AiCar){.half_length=(bounds[3]-bounds[0])*0.5f,
                     .half_width=(bounds[4]-bounds[1])*0.5f,
                     .height=bounds[5]-bounds[2]};
        int sourced=n2_global_physics_attr(global,global_len,name,&physics);
        float wheelbase=wheel.front_axle-wheel.rear_axle;
        car->has_powertrain=sourced;
        if(sourced) {
            car->powertrain=physics;
            car->mass=physics.mass_tonnes;
            car->vehicle=phys_vehicle_from_source(&physics,0,0,car->height,
                                                  wheelbase,wheel.front_track,profile.wheel_w);
        } else {
            car->vehicle=phys_vehicle_from_geometry(2*car->half_length,2*car->half_width,
                car->height,wheelbase,wheel.front_track,profile.wheel_w);
        }
        car->tyre_radius=profile.wheel_r;
        for(int k=0;k<4;k++) {
            car->support.ax[k]=k<2?wheel.front_axle:wheel.rear_axle;
            car->support.ay[k]=(k&1?-0.5f:0.5f)*(k<2?wheel.front_track:wheel.rear_track);
        }
    }
    n2_free_scene(&scene);
    free(bytes);
    return ok;
}

int peer_prepare_course(const char *data,const LanRace *settings,
                        const char *const car[LAN_PLAYERS],int own,
                        WRace *out,int *circuit,float positions[LAN_PLAYERS][3]) {
    if(!data || !*data || !settings || !car || own<0 || own>=LAN_PLAYERS ||
       !car[own] || !out || !circuit || !positions ||
       !lan_replay_mode(settings->kind) || settings->traffic || settings->opponents ||
       settings->reverse>1)return 0;

    char root[1024],tracks[WORLD_MAXREG][64],catalog[64][64],region[64];
    if(snprintf(root,sizeof root,"%s/TRACKS",data)>=(int)sizeof root)return 0;
    int selected=0,track_count=res_list_tracks(root,tracks,WORLD_MAXREG,"",&selected);
    int car_count=res_list_cars(data,catalog,64,"",&selected);
    if(track_count<=0 || car_count<=0)return 0;
    int members=0,rank[LAN_PLAYERS]={0},opponents[LAN_PLAYERS]={0};
    for(int k=0;k<LAN_PLAYERS;k++)if(car[k]) {
        int match=0;
        if(!car[k][0] || strchr(car[k],'/') || strchr(car[k],'\\'))return 0;
        for(int j=0;j<car_count;j++)if(!strcmp(car[k],catalog[j]))match++;
        if(match!=1)return 0;
        rank[k]=++members;
    }
    if(members<2 || members>lan_capacity(settings->event,settings->kind))return 0;

    World *w=calloc(1,sizeof *w);
    WorldNeighborhood *nb=calloc(1,sizeof *nb);
    AiCar *cars=calloc(N_RACE_AI,sizeof *cars);
    AiRace *drivers=calloc(N_RACE_AI,sizeof *drivers);
    unsigned char *global=NULL;
    float (*walls)[4]=NULL,(*heights)[2]=NULL;
    int *sources=NULL;
    N2Path path={0};
    int ok=0,index=-1,other=0;
    if(!w || !nb || !cars || !drivers)goto done;
    for(int k=0;k<track_count;k++)
        snprintf(w->neighborhood.rgn[w->neighborhood.nreg++].name,64,"%.63s",tracks[k]);
    world_load_events(w,root);
    for(int k=0;k<w->city.nev;k++)if((uint32_t)w->city.ev[k].id==settings->event) {
        if(index>=0)goto done;
        index=k;
    }
    if(index<0)goto done;
    const WEvent *event=&w->city.ev[index];
    if(event->info.kind!=settings->kind || event->id==4000 || event->id==4801 ||
       (settings->reverse && !event->info.allows_reverse) ||
       (event->circuit?(settings->laps<lan_event_min_laps(settings->kind) || settings->laps>10)
                      :settings->laps!=1))goto done;
    if(snprintf(region,sizeof region,"STREAM%s",event->reg)>=(int)sizeof region)goto done;
    /* Reload this region's own city and locate the event again. */
    w->neighborhood.nreg=1;
    snprintf(w->neighborhood.rgn[0].name,64,"%s",region);
    if(!world_city_load(&w->city,&w->neighborhood,root,region))goto done;
    index=-1;
    for(int k=0;k<w->city.nev;k++)if((uint32_t)w->city.ev[k].id==settings->event) {
        if(index>=0)goto done;
        index=k;
    }
    if(index<0)goto done;
    event=&w->city.ev[index];
    if(event->info.kind!=settings->kind ||
       !world_race_start_direction(w,root,index,settings->laps,settings->reverse,NULL,0))goto done;
    WRace *race=&w->city.race;
    if(!race->grid_named || race->ngrid<members)goto done;
    WLoadOptions load={.enabled=1,.focus_x=race->grid[0][0],.focus_y=race->grid[0][1],
        .view_radius=6000,.scenery_event=event->id,.scenery_markers=WG_MARKERS_NONE};
    if(!world_neighborhood_load(nb,root,region,&load))goto done;
    world_ground_grid_activate(&nb->grid);
    int capacity=nb->scene.count?nb->scene.count:1;
    walls=calloc((size_t)capacity,sizeof *walls);
    heights=calloc((size_t)capacity,sizeof *heights);
    sources=calloc((size_t)capacity,sizeof *sources);
    if(!walls || !heights || !sources)goto done;
    int nw=phys_collect_walls(&nb->scene,walls,sources,heights,nb->scene.count);
    phys_wall_index_build(walls,heights,nw);
    long global_len=0;
    global=peer_global(data,&global_len);
    if(!global || global_len<=0)goto done;
    AiCar player={0};
    if(!peer_car(data,car[own],global,global_len,&player))goto done;
    if(world_race_grid_seed(&nb->scene,event,race,player.pos)<0)goto done;
    player.head=race->grid_heading;
    int slots[LAN_PLAYERS]={rank[own]};
    for(int k=0;k<LAN_PLAYERS;k++)if(car[k] && k!=own) {
        if(!peer_car(data,car[k],global,global_len,&cars[other]))goto done;
        opponents[other]=k;
        slots[other+1]=rank[k];
        other++;
    }
    RrOptions options={.opponents=members-1,.traffic=0,.catch_up=0,
                       .reverse=settings->reverse,.lap_knockout=0};
    AiTrafficWorld traffic={.scene=&nb->scene,.obst=walls,.obstz=heights,
        .obstsrc=sources,.nobst=nw,.race_options=&options,.race_humans=members};
    if(ai_race_prepare(root,event,race,&traffic,&path,cars,drivers,&player,slots)!=members-1 ||
       path.n<2)goto done;
    LanLayout check;
    if(!lan_course_export(&check,race,event->circuit))goto done;
    *out=*race;
    *circuit=event->circuit;
    memset(positions,0,sizeof(float)*LAN_PLAYERS*3);
    memcpy(positions[own],player.pos,sizeof player.pos);
    for(int k=0;k<other;k++)memcpy(positions[opponents[k]],cars[k].pos,sizeof cars[k].pos);
    ok=1;
done:
    phys_wall_index_build(NULL,NULL,0);
    world_ground_grid_activate(NULL);
    free(path.xy);
    free(global);
    free(walls);free(heights);free(sources);
    if(nb)world_neighborhood_free(nb);
    if(w)world_city_free(&w->city);
    free(nb);free(w);free(cars);free(drivers);
    world_props_reset();
    return ok;
}

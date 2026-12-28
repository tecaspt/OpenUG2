/* Headless placement rules and installed-road point-driver comparison. */
#include "ai.h"
#include "world.h"
#include <assert.h>
#include <float.h>

#ifdef AI_ALLOC_GUARD
static int guarded;
void *__real_malloc(size_t); void *__real_calloc(size_t,size_t);
void *__real_realloc(void *,size_t); void __real_free(void *);
void __real_qsort(void *,size_t,size_t,int (*)(const void *,const void *));
void *__wrap_malloc(size_t n) { assert(!guarded);return __real_malloc(n); }
void *__wrap_calloc(size_t n,size_t s) { assert(!guarded);return __real_calloc(n,s); }
void *__wrap_realloc(void *p,size_t n) { assert(!guarded);return __real_realloc(p,n); }
void __wrap_free(void *p) { assert(!guarded);__real_free(p); }
void __wrap_qsort(void *p,size_t n,size_t s,int (*cmp)(const void *,const void *)) {
    assert(!guarded);__real_qsort(p,n,s,cmp);
}
#define GUARD(v) (guarded=(v))
#else
#define GUARD(v) ((void)(v))
#endif

static float signed_gap(float a,float b,float loop) { return loop>0?remainderf(a-b,loop):a-b; }
static N2EventInfo invented_info(void) {
    N2EventInfo info={.kind=N2_RACE_CIRCUIT,.traffic_valid=1,.traffic_placement_valid=1};
    for(int d=0;d<2;d++){info.traffic_start_distance[d]=500;info.traffic_start_spacing[d]=31;}
    for(int d=0;d<4;d++)info.traffic_oncoming_share[d]=.5f;
    return info;
}
static AiRoadNet invented_roads(float *length) {
    AiRoadNet r={0};r.n=512;
    r.xy=calloc((size_t)r.n*2,sizeof *r.xy);r.next=calloc((size_t)r.n,sizeof *r.next);
    r.half_width=calloc((size_t)r.n,sizeof *r.half_width);
    r.traffic_nodes=calloc((size_t)r.n,sizeof *r.traffic_nodes);
    r.traffic_zones=calloc(1,sizeof *r.traffic_zones);r.traffic_zone_count=1;
    r.traffic_zones[0].points=malloc(8*sizeof(float));r.traffic_zones[0].count=4;
    const float polygon[]={-2000,-2000,2000,-2000,2000,2000,-2000,2000};
    memcpy(r.traffic_zones[0].points,polygon,sizeof polygon);
    assert(r.xy && r.next && r.half_width && r.traffic_nodes && r.traffic_zones);
    float segment=2000*sinf(3.14159265359f/r.n);*length=segment*r.n;
    for(int i=0;i<r.n;i++) {
        float a=6.28318530718f*i/r.n;
        r.xy[2*i]=1000*cosf(a);r.xy[2*i+1]=1000*sinf(a);
        r.next[i]=(i+1)%r.n;r.half_width[i]=8;
        r.traffic_nodes[i].distance=i*segment;
        r.traffic_nodes[i].flags=(1u<<25)|(1u<<26);
        r.traffic_nodes[i].lanes[0]=r.traffic_nodes[i].lanes[4]=1;
        r.traffic_nodes[i].speed[0]=r.traffic_nodes[i].speed[4]=20;
    }
    for(int d=0;d<3;d++)for(int z=0;z<3;z++) {
        /* Invented test input, not a copied production table. */
        r.traffic_gaps[d][z][0]=40;r.traffic_gaps[d][z][1]=45;
    }
    r.traffic_gaps_valid=1;assert(ai_roads_index(&r));return r;
}
static void init_cars(AiCar cars[N_OPENWORLD_AI]) {
    memset(cars,0,N_OPENWORLD_AI*sizeof *cars);
    for(int k=0;k<N_OPENWORLD_AI;k++) {
        cars[k].half_length=2;cars[k].half_width=.8f;cars[k].height=1.5f;
    }
}
static unsigned attempts(const AiTraffic routes[N_OPENWORLD_AI]) {
    unsigned n=0;for(int k=0;k<N_OPENWORLD_AI;k++)n+=routes[k].respawns;return n;
}
static int nearest_node(const AiRoadNet *r,const float p[3]) {
    int best=-1;float score=FLT_MAX;
    for(int i=0;i<r->n;i++) {
        float d=hypotf(r->xy[2*i]-p[0],r->xy[2*i+1]-p[1]);
        if(d<score){score=d;best=i;}
    }
    return best;
}
static void optional_data_rules(void) {
    unsigned char data[8+0xa8c+9*8]={0};
    unsigned tag=0x34b00u,size=sizeof data-8;
    memcpy(data,&tag,4);memcpy(data+4,&size,4);
    for(int i=0;i<9;i++) {
        float pair[2]={11.0f+3*i,12.0f+3*i};
        memcpy(data+8+0xa8c+8*i,pair,sizeof pair);
    }
    float length;AiRoadNet r=invented_roads(&length);
    assert(ai_roads_traffic_global(&r,data,sizeof data));
    r.traffic_zones[0].gap_index[2]=8;
    float gap[2];assert(ai_traffic_zone_gap(&r,0,0,3,gap));assert(gap[0]==35 && gap[1]==36);
    assert(!ai_traffic_zone_gap(&r,3000,0,3,gap));
    assert(!ai_traffic_zone_gap(&r,0,0,0,gap));
    assert(fabsf(ai_traffic_route_delta(10,990,1000)-20)<.001f);
    assert(fabsf(ai_traffic_route_delta(990,10,1000)+20)<.001f);
    float bad=NAN;memcpy(data+8+0xa8c,&bad,4);
    assert(!ai_roads_traffic_global(&r,data,sizeof data));assert(!r.traffic_gaps_valid);
    ai_roads_free(&r);
}
static void synthetic(void) {
    float loop;AiRoadNet r=invented_roads(&loop);N2EventInfo info=invented_info();
    AiCar cars[N_OPENWORLD_AI],copy[N_OPENWORLD_AI];init_cars(cars);init_cars(copy);
    AiTraffic routes[N_OPENWORLD_AI]={0},again[N_OPENWORLD_AI]={0};
    AiCar players[2]={{.pos={1000,0,0},.head=1.570796327f,.spd=50/PHYS_TICKRATE}};
    AiTrafficWorld w={.traffic_target=12,.ambient_only=1,.traffic_info=&info,
        .traffic_density=3,.traffic_loop_length=loop,.local_players=players,.local_player_count=1,
        .eye={1000,0,0},.view={0,1}};
    GUARD(1);int count=ai_traffic_spawn(&r,&w,cars,routes,players[0].pos,players[0].head);GUARD(0);
    assert(count>0);int present=0,same=0,opposing=0;
    for(int k=0;k<N_OPENWORLD_AI;k++)if(routes[k].present) {
        assert(!ai_traffic_is_racer(k));present++;
        int n=routes[k].from;
        assert(signed_gap(r.traffic_nodes[n].distance,0,loop)>=499.99f);
        float tangent=atan2f(r.xy[2*r.next[n]+1]-r.xy[2*n+1],r.xy[2*r.next[n]]-r.xy[2*n]);
        if(cosf(cars[k].head-tangent)>0)same++;else opposing++;
        for(int j=0;j<k;j++)if(routes[j].present)
            assert(hypotf(cars[k].pos[0]-cars[j].pos[0],cars[k].pos[1]-cars[j].pos[1])>=30.9f);
    }
    assert(present>4 && same && opposing);
    GUARD(1);ai_traffic_spawn(&r,&w,copy,again,players[0].pos,players[0].head);GUARD(0);
    assert(!memcmp(routes,again,sizeof routes));assert(!memcmp(cars,copy,sizeof cars));
    w.view[1]=-1;init_cars(copy);
    GUARD(1);ai_traffic_spawn(&r,&w,copy,again,players[0].pos,players[0].head);GUARD(0);
    assert(!memcmp(routes,again,sizeof routes));assert(!memcmp(cars,copy,sizeof cars));
    unsigned before=attempts(routes);w.traffic_tick=30;
    GUARD(1);ai_traffic_update(&r,&w,cars,routes,players[0].pos,players[0].head);GUARD(0);
    assert(attempts(routes)==before);
    players[0].pos[0]=(r.xy[0]+r.xy[2])*.5f;
    players[0].pos[1]=(r.xy[1]+r.xy[3])*.5f;
    w.traffic_tick=60;
    GUARD(1);ai_traffic_update(&r,&w,cars,routes,players[0].pos,players[0].head);GUARD(0);
    assert(attempts(routes)==before+1);
    assert(routes[0].present);
    float actual_gap=signed_gap(r.traffic_nodes[routes[0].from].distance,
        .5f*r.traffic_nodes[1].distance,loop);
    assert(actual_gap>=250 && actual_gap<=500);
    assert(routes[0].traffic_placement_distance>=250);
    GUARD(1);ai_traffic_update(&r,&w,cars,routes,players[0].pos,players[0].head);GUARD(0);
    assert(attempts(routes)==before+1);
    int protected=-1;
    for(int k=0;k<N_OPENWORLD_AI;k++)if(routes[k].present){protected=k;break;}
    assert(protected>=0);players[1]=cars[protected];w.local_player_count=2;
    unsigned protected_attempts=routes[protected].respawns;
    for(unsigned tick=120;tick<=1200;tick+=60) {
        w.traffic_tick=tick;
        GUARD(1);ai_traffic_update(&r,&w,cars,routes,players[0].pos,players[0].head);GUARD(0);
    }
    assert(routes[protected].respawns==protected_attempts && routes[protected].present);
    /* Exercise the production physical follower on an opposing lane. */
    int reverse=-1;
    for(int k=0;k<N_OPENWORLD_AI;k++)if(again[k].present && again[k].traffic_direction==1){reverse=k;break;}
    assert(reverse>=0);AiCar follower=copy[reverse];AiTraffic follow_route=again[reverse];
    int first=follow_route.from;float start_progress=r.traffic_nodes[first].distance;
    GUARD(1);
    for(int tick=0;tick<600;tick++) {
        follower.target_speed=follow_route.cruise_speed;
        ai_traffic_step(&follower,&follow_route,&r,&w);
    }
    GUARD(0);
    assert(follow_route.travelled>50 && follow_route.traffic_direction==1);
    assert(signed_gap(r.traffic_nodes[follow_route.from].distance,start_progress,loop)<-20);
    assert(follow_route.lane_offset>0);
    for(int i=0;i<r.n;i++)r.traffic_nodes[i].lanes[1]=r.traffic_nodes[i].lanes[5]=1;
    w.local_player_count=1;init_cars(cars);
    GUARD(1);ai_traffic_spawn(&r,&w,cars,routes,players[0].pos,players[0].head);GUARD(0);
    float offset_min=FLT_MAX,offset_max=0;
    for(int k=0;k<N_OPENWORLD_AI;k++)if(routes[k].present) {
        offset_min=fminf(offset_min,routes[k].lane_offset);offset_max=fmaxf(offset_max,routes[k].lane_offset);
    }
    assert(offset_max-offset_min>1);
    for(int i=0;i<r.n;i++)memset(r.traffic_nodes[i].lanes,0,8);
    init_cars(cars);GUARD(1);count=ai_traffic_spawn(&r,&w,cars,routes,players[0].pos,players[0].head);GUARD(0);
    for(int k=0;k<N_OPENWORLD_AI;k++)assert(!routes[k].present);
    ai_roads_free(&r);
    puts("traffic placement: PASS start gap, spacing, both directions, determinism, camera independence, one-second tick, all local players, zero lanes, allocation/sort guard");
}

static void recycle_filters(void) {
    float length;AiRoadNet r=invented_roads(&length);N2EventInfo info=invented_info();
    AiCar player={.pos={1000,0,0},.head=1.570796327f,.spd=50/PHYS_TICKRATE};
    AiTrafficWorld w={.traffic_target=1,.ambient_only=1,.traffic_info=&info,.traffic_density=3,
        .traffic_loop_length=length,.local_players=&player,.local_player_count=1,.traffic_tick=60};
    AiCar cars[N_OPENWORLD_AI];AiTraffic routes[N_OPENWORLD_AI]={0};init_cars(cars);
    GUARD(1);ai_traffic_spawn(&r,&w,cars,routes,player.pos,player.head);GUARD(0);
    for(int i=0;i<8;i++)r.traffic_zones[0].points[i]+=10000;
    unsigned before=attempts(routes);
    GUARD(1);ai_traffic_update(&r,&w,cars,routes,player.pos,player.head);GUARD(0);
    assert(!routes[0].present && attempts(routes)==before+1);
    GUARD(1);ai_traffic_update(&r,&w,cars,routes,player.pos,player.head);GUARD(0);
    assert(attempts(routes)==before+1);
    for(int i=0;i<8;i++)r.traffic_zones[0].points[i]-=10000;
    memset(routes,0,sizeof routes);init_cars(cars);w.traffic_target=2;
    player.spd=20/PHYS_TICKRATE;
    cars[1]=(AiCar){.pos={1000,100,0},.half_length=2,.half_width=.8f,.height=1.5f};
    routes[1]=(AiTraffic){.present=1,.from=8,.to=9,.after=10};
    GUARD(1);ai_traffic_update(&r,&w,cars,routes,player.pos,player.head);GUARD(0);
    assert(!routes[0].present && routes[0].respawns==1 && routes[1].present);
    player.spd=50/PHYS_TICKRATE;w.traffic_tick=120;
    GUARD(1);ai_traffic_update(&r,&w,cars,routes,player.pos,player.head);GUARD(0);
    assert(routes[0].present && routes[0].traffic_placement_distance>=250);
    /* The same random attempt must reject a candidate just ahead of a racer. */
    memset(routes,0,sizeof routes);init_cars(cars);w.traffic_target=1;w.traffic_tick=60;
    GUARD(1);ai_traffic_update(&r,&w,cars,routes,player.pos,player.head);GUARD(0);
    assert(routes[0].present);int baseline=routes[0].from;
    float old_progress=r.traffic_nodes[baseline].distance;
    AiCar racer={.pos={r.xy[2*baseline],r.xy[2*baseline+1],0},.head=player.head};
    int prev=(baseline+r.n-1)%r.n;
    float dx=r.xy[2*baseline]-r.xy[2*prev],dy=r.xy[2*baseline+1]-r.xy[2*prev+1];
    float span=hypotf(dx,dy);racer.pos[0]-=20*dx/span;racer.pos[1]-=20*dy/span;
    memset(routes,0,sizeof routes);init_cars(cars);w.racers=&racer;w.racer_count=1;
    GUARD(1);ai_traffic_update(&r,&w,cars,routes,player.pos,player.head);GUARD(0);
    assert(!routes[0].present || routes[0].from!=baseline);
    w.racers=NULL;w.racer_count=0;memset(routes,0,sizeof routes);init_cars(cars);
    GUARD(1);ai_traffic_update(&r,&w,cars,routes,player.pos,player.head);GUARD(0);
    w.traffic_tick=120;
    GUARD(1);ai_traffic_update(&r,&w,cars,routes,player.pos,player.head);GUARD(0);
    if(routes[0].present)assert(r.traffic_nodes[routes[0].from].distance<=old_progress+1);
    ai_roads_free(&r);puts("traffic recycling: PASS no-zone failure/tick, stopped traffic gate, racer gap, no farther ahead");
}

static void placement_clearance(void) {
    float length;AiRoadNet r=invented_roads(&length);N2EventInfo info=invented_info();
    float floor[]={-1500,-1500,0,0,0,1500,-1500,0,0,0,1500,1500,0,0,0,-1500,1500,0,0,0};
    float wall[]={0,-1500,0,0,0,0,1500,0,0,0,0,1500,3,0,0,0,-1500,3,0,0};
    uint16_t indices[]={0,1,2,0,2,3};
    N2Mesh meshes[]={{.verts=floor,.nverts=4,.idx=indices,.nidx=6,.cat=N2_ROAD},
        {.verts=wall,.nverts=4,.idx=indices,.nidx=6,.cat=N2_OTHER,.scen=N2_SC_WALL}};
    N2Scene scene={meshes,2,2};WGroundGrid grid={0};
    float bounds[2][4]={{-1500,-1500,1500,1500},{0,-1500,0,1500}};
    assert(world_ground_grid_build(&grid,&scene,bounds));world_ground_grid_activate(&grid);
    float obstacles[4][4],heights[4][2];int sources[4];
    int count=phys_collect_walls(&scene,obstacles,sources,heights,4);
    AiCar player={.pos={1000,0,0},.head=1.570796327f,.spd=50/PHYS_TICKRATE};
    AiTrafficWorld w={.scene=&scene,.obst=obstacles,.obstz=heights,.obstsrc=sources,.nobst=count,
        .traffic_target=12,.ambient_only=1,.traffic_info=&info,.traffic_density=3,
        .traffic_loop_length=length,.local_players=&player,.local_player_count=1};
    AiCar cars[N_OPENWORLD_AI];AiTraffic routes[N_OPENWORLD_AI]={0};init_cars(cars);
    GUARD(1);ai_traffic_spawn(&r,&w,cars,routes,player.pos,player.head);GUARD(0);
    int present=0;
    for(int k=0;k<N_OPENWORLD_AI;k++)if(routes[k].present) {
        present++;float extent=cars[k].half_length*fabsf(cosf(cars[k].head))+
            cars[k].half_width*fabsf(sinf(cars[k].head));
        assert(fabsf(cars[k].pos[0])>extent);
        assert(fabsf(cars[k].pos[2])<1);
        for(int j=0;j<k;j++)if(routes[j].present)
            assert(hypotf(cars[k].pos[0]-cars[j].pos[0],cars[k].pos[1]-cars[j].pos[1])>5);
    }
    assert(present>4);world_ground_grid_activate(NULL);world_ground_grid_free(&grid);ai_roads_free(&r);
    puts("traffic clearance: PASS authored placement has road support, wall/body clearance and car separation");
}

/* Coincident joins connect chains stored in opposite orders. */
static void reversing_join(void) {
    AiRoadNet r={.n=6,.njoin=2,.joins_present=1};
    const float xy[]={0,0,20,0,40,0,80,0,60,0,40,0};
    const int next[]={1,2,-1,4,5,-1};const int joins[2][2]={{2,5},{5,2}};
    r.xy=malloc(sizeof xy);memcpy(r.xy,xy,sizeof xy);
    r.next=malloc(sizeof next);memcpy(r.next,next,sizeof next);
    r.join=malloc(sizeof joins);memcpy(r.join,joins,sizeof joins);
    r.half_width=calloc(6,sizeof(float));r.traffic_nodes=calloc(6,sizeof *r.traffic_nodes);
    for(int k=0;k<6;k++) {
        r.half_width[k]=8;r.traffic_nodes[k].distance=xy[2*k];
        r.traffic_nodes[k].flags=(1u<<25)|(1u<<26);
        r.traffic_nodes[k].lanes[0]=r.traffic_nodes[k].lanes[4]=1;
        r.traffic_nodes[k].road_start=k<3?0:3;
    }
    assert(ai_roads_index(&r));AiTrafficWorld w={0};
    AiCar car={.pos={40.1f,-4,0},.head=0,.spd=20/PHYS_TICKRATE,
        .target_speed=20/PHYS_TICKRATE,.half_length=2,.half_width=.8f,.height=1.5f};
    AiTraffic route={.prev=0,.from=1,.to=2,.after=4,.present=1,.traffic_authored=1,
        .traffic_direction=0,.traffic_lane=0,.cruise_speed=20/PHYS_TICKRATE};
    GUARD(1);ai_traffic_step(&car,&route,&r,&w);GUARD(0);
    assert(route.from==2 && route.to==4 && route.after==3);
    car.pos[0]=60.1f;car.pos[1]=-4;
    GUARD(1);ai_traffic_step(&car,&route,&r,&w);GUARD(0);
    assert(route.from==4 && route.to==3 && route.traffic_direction==1);
    car=(AiCar){.pos={39.9f,4,0},.head=3.141592654f,.spd=20/PHYS_TICKRATE,
        .target_speed=20/PHYS_TICKRATE,.half_length=2,.half_width=.8f,.height=1.5f};
    route=(AiTraffic){.prev=3,.from=4,.to=5,.after=1,.present=1,.traffic_authored=1,
        .traffic_direction=0,.traffic_lane=0,.cruise_speed=20/PHYS_TICKRATE};
    GUARD(1);ai_traffic_step(&car,&route,&r,&w);GUARD(0);
    assert(route.from==5 && route.to==1 && route.after==0);
    car.pos[0]=19.9f;car.pos[1]=4;
    GUARD(1);ai_traffic_step(&car,&route,&r,&w);GUARD(0);
    assert(route.from==1 && route.to==0 && route.traffic_direction==1);
    float line_xy[]={0,0,100,0};N2Path line={.xy=line_xy,.n=2};
    r.xy[2*3+1]=200;ai_roads_traffic_course(&r,&line);
    assert(r.traffic_nodes[3].off_route && !r.traffic_nodes[0].off_route);
    ai_roads_free(&r);puts("traffic joins: PASS coincident reverse-order joins in both travel directions");
}

/* A mathematical player point follows an ordered installed route. Production
   traffic placement/following/physics run without a scene or game window. */
typedef struct { N2Path path;float *distance,length; } DriverRoute;
static void driver_prepare(DriverRoute *p) {
    p->distance=calloc((size_t)p->path.n,sizeof *p->distance);assert(p->distance);
    for(int i=1;i<p->path.n;i++)p->distance[i]=p->distance[i-1]+
        hypotf(p->path.xy[2*i]-p->path.xy[2*i-2],p->path.xy[2*i+1]-p->path.xy[2*i-1]);
    p->length=p->distance[p->path.n-1];assert(p->length>1000);
}
static void driver_point(const DriverRoute *p,float at,AiCar *car,float speed) {
    at=fmaxf(0,fminf(at,p->length));int i=0;
    while(i+2<p->path.n && p->distance[i+1]<at)i++;
    float length=p->distance[i+1]-p->distance[i];
    float t=length>0?(at-p->distance[i])/length:0;
    float dx=p->path.xy[2*i+2]-p->path.xy[2*i],dy=p->path.xy[2*i+3]-p->path.xy[2*i+1];
    car->pos[0]=p->path.xy[2*i]+t*dx;car->pos[1]=p->path.xy[2*i+1]+t*dy;
    car->head=atan2f(dy,dx);car->spd=speed/PHYS_TICKRATE;
    car->vel[0]=car->spd*cosf(car->head);car->vel[1]=car->spd*sinf(car->head);
}
static float driver_project(const DriverRoute *p,const float pos[3],float *heading,float *error) {
    float best=FLT_MAX,at=0;
    for(int i=0;i+1<p->path.n;i++) {
        float x=p->path.xy[2*i],y=p->path.xy[2*i+1];
        float dx=p->path.xy[2*i+2]-x,dy=p->path.xy[2*i+3]-y,len2=dx*dx+dy*dy;
        if(len2<.001f)continue;
        float t=fmaxf(0,fminf(1,((pos[0]-x)*dx+(pos[1]-y)*dy)/len2));
        float d=hypotf(pos[0]-x-t*dx,pos[1]-y-t*dy);
        if(d<best){best=d;at=p->distance[i]+t*sqrtf(len2);*heading=atan2f(dy,dx);}
    }
    *error=best;return at;
}
static void simulate(const AiRoadNet *roads,const DriverRoute *path,N2EventInfo *info,
        int id,int roam,int legacy,float speed) {
    AiCar cars[N_OPENWORLD_AI],player={0};AiTraffic routes[N_OPENWORLD_AI]={0};init_cars(cars);
    driver_point(path,0,&player,speed);
    AiTrafficWorld w={.traffic_target=roam?16:info->traffic_count[3][0],.ambient_only=!roam,
        .traffic_info=legacy?NULL:info,.traffic_density=3,.traffic_loop_length=roam||info->kind!=N2_RACE_CIRCUIT?0:info->length,
        .local_players=&player,.local_player_count=1};
    int grid=nearest_node(roads,player.pos);if(roads->traffic_nodes)w.traffic_grid_distance=roads->traffic_nodes[grid].distance;
    memcpy(w.eye,player.pos,sizeof w.eye);w.view[0]=cosf(player.head);w.view[1]=sinf(player.head);
    GUARD(1);ai_traffic_spawn(roads,&w,cars,routes,player.pos,player.head);GUARD(0);
    float previous[N_OPENWORLD_AI]={0},min_place=FLT_MAX;unsigned generation[N_OPENWORLD_AI]={0};
    int seen[N_OPENWORLD_AI]={0},met[2]={0},samples=0,total_ahead=0,max_ahead=0,recycled=0;
    int frames=(int)ceilf(path->length/speed*PHYS_TICKRATE);
    for(int tick=1;tick<=frames;tick++) {
        float at=fminf(path->length,speed*tick/PHYS_TICKRATE);driver_point(path,at,&player,speed);
        memcpy(w.eye,player.pos,sizeof w.eye);w.view[0]=cosf(player.head);w.view[1]=sinf(player.head);w.traffic_tick=(unsigned)tick;
        GUARD(1);
        for(int k=0;k<N_OPENWORLD_AI;k++)if(routes[k].present)ai_traffic_follow(cars,routes,roads,k,N_OPENWORLD_AI,&player);
        for(int k=0;k<N_OPENWORLD_AI;k++)if(routes[k].present)ai_traffic_step(&cars[k],&routes[k],roads,&w);
        if(tick%30==0) {
            unsigned before[N_OPENWORLD_AI];for(int k=0;k<N_OPENWORLD_AI;k++)before[k]=routes[k].respawns;
            ai_traffic_update(roads,&w,cars,routes,player.pos,player.head);
            for(int k=0;k<N_OPENWORLD_AI;k++)if(!ai_traffic_is_racer(k) && routes[k].present && before[k]!=routes[k].respawns) {
                recycled++;
                if(!legacy) {
                    float d=routes[k].traffic_placement_distance;
                    min_place=fminf(min_place,d);assert(d>=249.99f && d<=500.01f);
                }
            }
        }
        GUARD(0);
        if(tick%30)continue;
        int ahead=0;
        for(int k=0;k<N_OPENWORLD_AI;k++)if(!ai_traffic_is_racer(k) && routes[k].present) {
            float heading=0,error=0,car_at=driver_project(path,cars[k].pos,&heading,&error);
            float gap=signed_gap(car_at,at,roam||info->kind==N2_RACE_CIRCUIT?path->length:0);
            int same=cosf(cars[k].head-heading)>0;
            if(error<40 && gap>0 && gap<=300)ahead++;
            if(generation[k]!=routes[k].respawns){generation[k]=routes[k].respawns;seen[k]=0;previous[k]=gap;}
            if(!seen[k] && previous[k]>0 && gap<=0 && previous[k]-gap<100 && error<40 &&
               hypotf(cars[k].pos[0]-player.pos[0],cars[k].pos[1]-player.pos[1])<70) {
                met[same?0:1]++;seen[k]=1;
            }
            previous[k]=gap;
        }
        samples++;total_ahead+=ahead;if(ahead>max_ahead)max_ahead=ahead;
        if(tick%600==0 || tick+30>frames)
            printf("time route=%d mode=%s rule=%s speed=%.0f seconds=%.1f ahead300=%d met_same=%d met_oncoming=%d\n",
                id,roam?"roam":"race",legacy?"old":"new",speed,tick/PHYS_TICKRATE,ahead,met[0],met[1]);
    }
    printf("lap route=%d mode=%s rule=%s speed=%.0f ahead300_mean=%.3f ahead300_max=%d met_same=%d met_oncoming=%d recycled=%d nearest_walk=%.3f\n",
        id,roam?"roam":"race",legacy?"old":"new",speed,(double)total_ahead/fmaxf(1,samples),max_ahead,
        met[0],met[1],recycled,min_place==FLT_MAX?-1:min_place);
    if(!legacy)assert(recycled>0);
}
static void installed(const char *root) {
    char tracks[1024],global[1024];snprintf(tracks,sizeof tracks,"%s/TRACKS",root);
    snprintf(global,sizeof global,"%s/GLOBAL/GLOBALB.BUN",root);
    long len=0;unsigned char *data=n2_read_file(global,&len);assert(data);
    AiRoadNet roam={0};assert(ai_roads_load(&roam,tracks)>0);assert(ai_roads_traffic_global(&roam,data,len));
    static World city;city.neighborhood.nreg=1;
    snprintf(city.neighborhood.rgn[0].name,sizeof city.neighborhood.rgn[0].name,"STREAML4RA");
    assert(world_load_events(&city,tracks)>0);
    const int ids[]={4013,4001,4021,4101,4013};const float speeds[]={20,30,50,70};
    for(unsigned j=0;j<sizeof ids/sizeof *ids;j++) {
        int id=ids[j],free_roam=j==4;AiRoadNet event={0};N2EventInfo info={0};
        assert(n2_event_info(data,len,free_roam?4000:id,&info));assert(info.traffic_placement_valid);
        assert(ai_roads_load_event(&event,tracks,id,0)>0);assert(ai_roads_traffic_global(&event,data,len));
        int found=-1;for(int e=0;e<city.city.nev;e++)if(city.city.ev[e].id==id){found=e;break;}
        assert(found>=0);WEvent ev=city.city.ev[found];DriverRoute path={0};
        assert(ai_race_course(tracks,&ev,&path.path));driver_prepare(&path);
        if(!free_roam)ai_roads_traffic_course(&event,&path.path);
        printf("route id=%d closed=%d length=%.3f nodes=%d zones=%d\n",id,free_roam||ev.circuit,path.length,event.n,event.traffic_zone_count);
        for(unsigned s=0;s<sizeof speeds/sizeof *speeds;s++) {
            simulate(&roam,&path,&info,id,free_roam,1,speeds[s]);
            simulate(free_roam?&roam:&event,&path,&info,id,free_roam,0,speeds[s]);
        }
        free(path.distance);free(path.path.xy);ai_roads_free(&event);
    }
    ai_roads_free(&roam);free(data);puts("traffic placement installed comparison: PASS");
}
int main(int argc,char **argv) {
    setvbuf(stdout,NULL,_IOLBF,0);
    if(argc==3 && !strcmp(argv[1],"--installed-only")){installed(argv[2]);return 0;}
    optional_data_rules();synthetic();recycle_filters();placement_clearance();reversing_join();if(argc==2)installed(argv[1]);return 0;
}

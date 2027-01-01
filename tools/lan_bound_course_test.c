/* Prepare the same grid from both seats. Share each view's actual course
 * in turn and replay synthetic adjacent positions through the armed gates. */
#include "ai.h"
#include "world.h"
#include "world_scenery.h"
#include "resource.h"
#include "lan_event.h"
#include "lan_course.h"
#include "car_hull.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int width(const char *data,const char *name,float *out) {
    char path[1024];snprintf(path,sizeof path,"%s/CARS/%s/GEOMETRY.BIN",data,name);
    long size=0;unsigned char *bytes=n2_read_file(path,&size);
    if(!bytes)return 0;
    int ok=car_hull_half_width(bytes,size,name,out);free(bytes);return ok;
}
static unsigned verify_shared(const WRace *host,const WRace *other,int circuit) {
    WRace guest=*other;
    LanLayout geometry;
    assert(lan_course_export(&geometry,host,circuit));
    assert(lan_course_apply(&guest,circuit,&geometry));
    for(int i=0;i<guest.ngate;i++) {
        const WGate *a=&host->gate[i],*b=&guest.gate[i];
        assert(a->x==b->x && a->y==b->y && a->dx==b->dx && a->dy==b->dy && a->half==b->half);
        assert(b->course_segment==other->gate[i].course_segment && b->node==other->gate[i].node);
    }
    LanCourse a,b;
    assert(lan_course_begin(&a,host,circuit,host->grid[0][0],host->grid[0][1]));
    assert(lan_course_begin(&b,&guest,circuit,guest.grid[1][0],guest.grid[1][1]));
    unsigned n=0;
    while(!a.race.finished) {
        assert(n<LAN_CROSSING_LIMIT && a.race.next==b.race.next);
        const WGate *g=&a.race.gate[a.race.next];
        LanCrossing event={.number=n+1,.tick=n+1,.from={g->x-g->dx,g->y-g->dy},
                           .to={g->x+g->dx,g->y+g->dy}};
        int result=lan_course_cross(&a,&event,event.tick);
        assert(result>0 && lan_course_cross(&b,&event,event.tick)==result);
        assert(a.tick==b.tick && a.number==b.number && a.race.lap==b.race.lap &&
               a.race.cleared==b.race.cleared && a.race.next==b.race.next &&
               a.race.finished==b.race.finished);
        n++;
    }
    assert(n==a.number && n==a.tick && b.race.finished);
    return n;
}

static int verify_path(const WRace *native,const WRace *host,const N2Path *path,
                       int circuit,int event,int reverse,int view) {
    WRace a=*native,b=*native;
    LanLayout shared;
    assert(lan_course_export(&shared,host,circuit));
    assert(lan_course_apply(&b,circuit,&shared));
    /* The path array can start just before its timing line. Start each
     * closed lap at the first sample after the forward crossing of gate 0,
     * so a lap covers exactly one traversal, including its finishing edge.
     * Open courses use the supplied first and last samples without a wrap. */
    int start=0,steps=path->n-1;
    if(circuit) {
        WRace marker={.active=1,.ngate=1,.maxlaps=1,.gate={native->gate[0]}};
        world_race_begin(&marker,path->xy[0],path->xy[1]);
        for(int i=1;i<=path->n && !marker.finished;i++) {
            int j=i%path->n;
            if(world_race_progress_update(&marker,1,path->xy[2*j],path->xy[2*j+1]))start=j;
        }
        if(!marker.finished)start=-1;
        steps=path->n*native->maxlaps;
    }
    if(start>=0) {
        world_race_begin(&a,path->xy[2*start],path->xy[2*start+1]);
        world_race_begin(&b,path->xy[2*start],path->xy[2*start+1]);
        LanCourse replay;
        assert(lan_course_begin(&replay,host,circuit,b.px,b.py));
        for(int i=1;i<=steps;i++) {
            int j=(start+i)%path->n;
            float x=path->xy[2*j],y=path->xy[2*j+1],px=b.px,py=b.py;
            world_race_progress_update(&a,circuit,x,y);
            if(world_race_progress_update(&b,circuit,x,y)) {
                /* Here the sample ordinal orders crossings. This path walk
                 * has no speed model and does not measure a finish time. */
                LanCrossing e={.number=replay.number+1,.tick=(uint32_t)i,
                               .from={px,py},.to={x,y}};
                assert(lan_course_cross(&replay,&e,e.tick)==(b.finished?2:1));
                assert(replay.race.lap==b.lap && replay.race.next==b.next &&
                       replay.race.cleared==b.cleared && replay.race.finished==b.finished);
            }
        }
    }
    /* A shared mistake must fail too, even if both views stop at the same gate. */
    int regression=!a.finished || !b.finished;
    printf("path event=%d reverse=%d view=%d points=%d start=%d native=%d/%d/%d shared=%d/%d/%d regression=%d\n",
           event,reverse,view,path->n,start,a.finished,a.lap,a.next,b.finished,b.lap,b.next,regression);
    return !regression;
}

static int measure(const char *root,const WEvent *event,int reverse,const float widths[2]) {
    World *w=calloc(1,sizeof *w);WorldNeighborhood *nb=calloc(1,sizeof *nb);assert(w && nb);
    char region[64];snprintf(region,sizeof region,"STREAM%s",event->reg);
    w->neighborhood.nreg=1;snprintf(w->neighborhood.rgn[0].name,64,"%s",region);
    int starts=0,different=0,count[2]={0},same_path=0,result=-1;
    unsigned replayed=0;
    float center=0,normal=0,wide=0;WRace measured[2];N2Path paths[2]={{0}};
    float (*walls)[4]=NULL,(*heights)[2]=NULL;int *sources=NULL;
    if(!world_city_load(&w->city,&w->neighborhood,root,region))goto done;
    int index=-1;for(int i=0;i<w->city.nev;i++)if(w->city.ev[i].id==event->id)index=i;
    if(index<0)goto done;
    int laps=event->circuit?lan_event_min_laps(event->info.kind):1;
    if(!world_race_start_direction(w,root,index,laps,reverse,NULL,0))goto done;
    WLoadOptions opt={.enabled=1,.focus_x=w->city.race.grid[0][0],.focus_y=w->city.race.grid[0][1],
        .view_radius=6000,.scenery_event=event->id,.scenery_markers=WG_MARKERS_NONE};
    if(!world_neighborhood_load(nb,root,region,&opt))goto done;
    world_ground_grid_activate(&nb->grid);
    walls=calloc(nb->scene.count?nb->scene.count:1,sizeof *walls);
    heights=calloc(nb->scene.count?nb->scene.count:1,sizeof *heights);
    sources=calloc(nb->scene.count?nb->scene.count:1,sizeof *sources);assert(walls && heights && sources);
    int nw=phys_collect_walls(&nb->scene,walls,sources,heights,nb->scene.count);
    phys_wall_index_build(walls,heights,nw);
    RrOptions options=rr_options_default();options.opponents=1;options.traffic=0;options.reverse=reverse;
    AiTrafficWorld world={.scene=&nb->scene,.obst=walls,.obstz=heights,.obstsrc=sources,.nobst=nw,.race_options=&options,.race_humans=2};
    for(int view=0;view<2;view++) {
        if(!world_race_start_direction(w,root,index,laps,reverse,NULL,0))continue;
        WRace *race=&w->city.race;
        AiCar player={.half_length=2,.half_width=widths[view],.height=1.5f},cars[N_RACE_AI];
        if(world_race_grid_seed(&nb->scene,event,race,player.pos)<0)continue;
        player.head=race->grid_heading;
        for(int i=0;i<N_RACE_AI;i++){cars[i]=player;cars[i].half_width=widths[1-view];}
        AiRace drivers[N_RACE_AI];N2Path path={0};int slots[LAN_PLAYERS]={view?2:1,view?1:2,3,4,5,6};
        int got=ai_race_prepare(root,event,race,&world,&path,cars,drivers,&player,slots);
        if(got==1 && path.n>=2) {
            assert(player.half_width==widths[view] && cars[0].half_width==widths[1-view]);
            measured[view]=*race;count[view]=race->ngate;starts++;
            paths[view]=path;path=(N2Path){0};
        }
        free(path.xy);
    }
    if(starts==2) {
        int n=count[0]<count[1]?count[0]:count[1];different=abs(count[0]-count[1]);
        for(int i=0;i<n;i++) {
            WGate *a=&measured[0].gate[i],*b=&measured[1].gate[i];
            float c=hypotf(a->x-b->x,a->y-b->y),d=hypotf(a->dx-b->dx,a->dy-b->dy),h=fabsf(a->half-b->half);
            center=fmaxf(center,c);normal=fmaxf(normal,d);wide=fmaxf(wide,h);
            if(a->x!=b->x || a->y!=b->y || a->dx!=b->dx || a->dy!=b->dy || a->half!=b->half)different++;
        }
        replayed=verify_shared(&measured[0],&measured[1],event->circuit);
        replayed+=verify_shared(&measured[1],&measured[0],event->circuit);
        same_path=paths[0].n==paths[1].n &&
                  !memcmp(paths[0].xy,paths[1].xy,(size_t)paths[0].n*2*sizeof(float));
        result=!different && same_path;
        for(int view=0;view<2;view++)
            if(!verify_path(&measured[view],&measured[1-view],&paths[view],
                            event->circuit,event->id,reverse,view))result=-2;
    }
done:
    printf("event=%d kind=%s reverse=%d starts=%d gates=%d/%d raw_differences=%d center=%.9g normal=%.9g width=%.9g replayed=%u same_path=%d %s\n",
           event->id,n2_race_name(event->info.kind),reverse,starts,count[0],count[1],different,center,normal,wide,
           replayed,same_path,result==-2?"PATH_REGRESSION":result<0?"UNPREPARED":result?"SHARED":"MISMATCH");
    phys_wall_index_build(NULL,NULL,0);world_ground_grid_activate(NULL);
    free(paths[0].xy);free(paths[1].xy);
    free(walls);free(heights);free(sources);world_neighborhood_free(nb);world_city_free(&w->city);
    free(nb);free(w);world_props_reset();return result;
}
int main(int argc,char **argv) {
    const char *data=argc>1?argv[1]:getenv("OPENUG2_DATA");
    if(!data || !*data){fprintf(stderr,"Usage: lan_bound_course_test DATAROOT [event-id ... | --drift]\n");return 2;}
    float widths[2];
    if(!width(data,"PEUGOT",&widths[0]) || !width(data,"HUMMER",&widths[1])) {
        fprintf(stderr,"Missing or invalid PEUGOT or HUMMER collision hull\n");return 2;
    }
    printf("PEUGOT half-width %.8g, HUMMER half-width %.8g; half-length 2 m and height 1.5 m are fixture values\n",widths[0],widths[1]);
    char root[1024],tracks[16][64];snprintf(root,sizeof root,"%s/TRACKS",data);
    World *catalog=calloc(1,sizeof *catalog);assert(catalog);int selected=0;
    int n=res_list_tracks(root,tracks,16,"",&selected);
    for(int i=0;i<n;i++)if(!strncmp(tracks[i],"STREAM",6))
        snprintf(catalog->neighborhood.rgn[catalog->neighborhood.nreg++].name,64,"%.63s",tracks[i]);
    world_load_events(catalog,root);
    int modes[]={N2_RACE_CIRCUIT,N2_RACE_SPRINT,N2_RACE_DRAG,N2_RACE_STREETX,N2_RACE_URL,N2_RACE_DRIFT};
    int total=0,bad=0;
    for(unsigned m=0;m<sizeof modes/sizeof *modes;m++) {
        int matched=0,mismatched=0,skipped=0;
        for(int i=0;i<catalog->city.nev;i++) {
            WEvent *e=&catalog->city.ev[i];
            if(e->info.kind!=modes[m] || e->id==4000 || e->id==4801 || !lan_event_supported(e->info.kind,e->info.downhill))continue;
            int wanted=argc<=2;
            for(int a=2;a<argc;a++)
                if(atoi(argv[a])==e->id || (!strcmp(argv[a],"--drift") && modes[m]==N2_RACE_DRIFT))wanted=1;
            if(!wanted)continue;
            for(int reverse=0;reverse<=!!e->info.allows_reverse;reverse++) {
                int result=measure(root,e,reverse,widths);
                if(result<0){skipped++;bad++;}
                else {if(result)matched++;else {mismatched++;bad++;}total++;}
            }
        }
        printf("%s matches=%d mismatches=%d checked=%d unprepared=%d\n",
               n2_race_name(modes[m]),matched,mismatched,matched+mismatched,skipped);
    }
    free(catalog);return !total || bad ? 1 : 0;
}

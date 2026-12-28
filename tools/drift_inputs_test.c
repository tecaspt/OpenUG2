#include "drift_inputs.h"
#include "race_rules.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static unsigned char *read_file(const char *path,size_t *size) {
    FILE *f=fopen(path,"rb");if(!f)return NULL;
    if(fseek(f,0,SEEK_END)){fclose(f);return NULL;}
    long n=ftell(f);if(n<=0 || fseek(f,0,SEEK_SET)){fclose(f);return NULL;}
    unsigned char *p=malloc((size_t)n);
    if(!p || fread(p,1,(size_t)n,f)!=(size_t)n){free(p);fclose(f);return NULL;}
    fclose(f);*size=(size_t)n;return p;
}
static void load(const char *root,const char *region,UG2TrackCollision *out) {
    char path[1024];size_t n=0;UG2TrackGroups groups={0};
    snprintf(path,sizeof path,"%s/TRACKS/%s.BUN",root,region);
    unsigned char *p=read_file(path,&n);assert(p && ug2_track_groups_read(p,n,&groups));free(p);
    snprintf(path,sizeof path,"%s/TRACKS/STREAM%s.BUN",root,region);
    p=read_file(path,&n);assert(p && ug2_track_collision_read(p,n,&groups,NULL,out));free(p);
}
static void pure_tests(void) {
    UG2TrackCollision c={0};
    assert(drift_inputs_surface(NULL,-1,0,0,0)==1);
    float pos[3]={0};assert(drift_inputs_wheel_count(NULL,-1,pos,0,1,-1,2,2)==0);
    UG2TrackPolygon p[5]={0};c.polygons=p;c.count=5;
    for(int i=0;i<5;i++) {
        const float xy[4][2]={{-2,-2},{2,-2},{2,2},{-2,2}};
        for(int j=0;j<4;j++){p[i].corners[j][0]=xy[j][0];p[i].corners[j][1]=xy[j][1];p[i].corners[j][2]=i*.03f;}
        p[i].attribute=(unsigned char)(i?3:1);
    }
    p[1].metadata[0]=1;p[2].metadata[0]=2;p[3].metadata[3]=2;p[4].metadata[3]=8;
    assert(ug2_track_collision_index_build(&c));
    assert(drift_inputs_surface(&c,1,0,0,0)==3);
    assert(drift_inputs_surface(&c,-1,0,0,0)==1);
    assert(drift_inputs_surface(&c,1,0,0,-.98f)==1);
    assert(drift_inputs_wheel_count(&c,1,pos,0,1,-1,2,2)==4);
    /* All non-ROAD IDs count, and height has no lower reach limit in the air. */
    p[1].attribute=0;
    assert(drift_inputs_wheel_count(&c,1,pos,0,1,-1,2,2)==4);
    p[1].attribute=4;
    assert(drift_inputs_wheel_count(&c,1,pos,0,1,-1,2,2)==4);
    assert(drift_inputs_surface(&c,1,0,0,1000)==4);
    p[1].attribute=3;
    RrDriftInputs a=rr_drift_inputs_default();a.angle=.5f;a.speed=25;a.scoring_multiplier=1;
    RrDrift base={0},strip={0},again={0};
    for(int i=0;i<60;i++) {
        a.wheel_nonunit_count=0;rr_drift_step_inputs(&base,&a,1.f/60);
        a.wheel_nonunit_count=drift_inputs_wheel_count(&c,1,pos,0,1,-1,2,2);
        rr_drift_step_inputs(&strip,&a,1.f/60);rr_drift_step_inputs(&again,&a,1.f/60);
    }
    assert(fabsf(strip.chain/base.chain-4.f)<.0001f);
    assert(strip.chain==again.chain && strip.raw_chain==again.raw_chain && strip.state==again.state);
    assert(strip.bonus_active);
    float distances[]={1,10,20,30};a.speed=44.4444465637207f;a.traffic_count=1;
    float expected[]={2,1+10.f/19.f,1,1};
    for(int j=0;j<4;j++){a.traffic_distances=&distances[j];assert(fabsf(rr_drift_proximity_factor(&a,1)-expected[j])<.00001f);}
    ug2_tc_index_reset(&c.index);
}
static void strips(const char *root) {
    UG2TrackCollision c={0};load(root,"L4RC",&c);
    int events[]={4301,4311};float points[2][3]={{0}};
    for(int e=0;e<2;e++) {
        int group=drift_inputs_event_group(&c,events[e]);assert(group>0);
        int foreign=drift_inputs_event_group(&c,events[1-e]);assert(foreign>0);
        int found=0;
        for(size_t i=0;i<c.count && !found;i++) {
            UG2TrackPolygon *p=c.polygons+i;
            if(p->attribute!=3 || p->metadata[0]!=group || (p->metadata[3]&10))continue;
            float x=0,y=0,z=0;for(int v=0;v<4;v++){x+=p->corners[v][0]*.25f;y+=p->corners[v][1]*.25f;z+=p->corners[v][2]*.25f;}
            if(drift_inputs_surface(&c,group,x,y,z)==3 && drift_inputs_surface(&c,foreign,x,y,z)!=3) {
                points[e][0]=x;points[e][1]=y;points[e][2]=z;found=1;
            }
        }
        assert(found);printf("event %d group %d strip %.2f %.2f %.2f\n",events[e],group,points[e][0],points[e][1],points[e][2]);
    }
    volatile int sum=0;const int ticks=10000;int group=drift_inputs_event_group(&c,4301);clock_t begin=clock();
    for(int i=0;i<ticks;i++)for(int k=0;k<4;k++)sum+=drift_inputs_wheel_count(&c,group,points[0],0,1,-1,1.5f,1.5f);
    double us=1e6*(double)(clock()-begin)/CLOCKS_PER_SEC/ticks;
    printf("16 wheel queries/tick: %.3f us host CPU time (%d ticks, checksum %d)\n",us,ticks,sum);
    ug2_track_collision_free(&c);
}
typedef struct {long begin,end;} Nodes;
static int find_nodes(const unsigned char *data,uint32_t id,long begin,long end,void *arg) {
    (void)data;Nodes *nodes=arg;
    if(id==0x34148){nodes->begin=begin;nodes->end=end;}
    return id>>28==8;
}
static void downhill(const char *root) {
    UG2TrackCollision c={0};load(root,"L4RA",&c);
    for(int event=4174;event<=4179;event++) {
        char path[1024];size_t n=0;Nodes nodes={0};
        snprintf(path,sizeof path,"%s/TRACKS/ROUTESL4RA/Paths%d.bin",root,event);
        unsigned char *p=read_file(path,&n);assert(p && n<=LONG_MAX);
        assert(asset_chunks_walk(p,0,(long)n,find_nodes,&nodes));assert(nodes.end>nodes.begin);
        int count=0,nonroad=0,supported=0,group=drift_inputs_event_group(&c,event);
        for(long at=nodes.begin;at+24<=nodes.end;at+=24) {
            float x,y;memcpy(&x,p+at,4);memcpy(&y,p+at+4,4);
            if(!isfinite(x) || !isfinite(y))continue;
            int cx=ug2_tc_index_coord(x,c.index.x0,c.index.gw),cy=ug2_tc_index_coord(y,c.index.y0,c.index.gh);
            size_t cell=(size_t)cy*(size_t)c.index.gw+(size_t)cx;
            int found=0,attribute=0;float best=1e30f;
            for(int j=c.index.start[cell];j<c.index.start[cell+1];j++) {
                const UG2TrackPolygon *poly=c.polygons+c.index.list[j];
                if(poly->metadata[0] || poly->attribute!=1 || (poly->metadata[3]&10))continue;
                ug2_tc_polygon_select(poly,x,y,2047,1,4096,&found,&best,&attribute);
            }
            supported+=found;
            if(found && drift_inputs_surface(&c,group,x,y,2047-best)!=1)nonroad++;
            count++;
        }
        printf("downhill %d: %d nodes, %d supported, %d nonroad\n",event,count,supported,nonroad);
        assert(count>0 && supported==count && !nonroad);
        free(p);
    }
    ug2_track_collision_free(&c);
}
int main(int argc,char **argv) {assert(argc==2);pure_tests();strips(argv[1]);downhill(argv[1]);puts("drift inputs: PASS");return 0;}

/* Offline career-lot drive through the production router and route sampler.
 * Usage: gps_lot_drive dataroot
 * Five metre samples, stage-0 career closures, and the game's re-solve rule. */
#define GPS_MARKER_NO_GPU
#include "career_data.h"
#include "gps_marker.h"
#include "gps_retail.h"

static const GpsRetailPoint start={1695.2f,-883.6f,23.7f};
static const GpsRetailPoint goal={-723.f,-913.f,17.f};   /* the lot's zone record */
static float length(const GpsRetailRoute *r) {
    float d=0;
    for(size_t i=1;i<r->count;i++) d+=hypotf(r->points[i].x-r->points[i-1].x,r->points[i].y-r->points[i-1].y);
    return d;
}
static int sample(GpsRetailRoute *r,GpsRouteState *s,GpsRetailPoint p,GpsRouteSample *q) {
    float xy[16384]; int path[8192];
    if(r->count<2 || r->count>8192) return 0;
    for(size_t i=0;i<r->count;i++){xy[2*i]=r->points[i].x;xy[2*i+1]=r->points[i].y;path[i]=(int)i;}
    return gps_route_sample(s,xy,(int)r->count,path,(int)r->count,p.x,p.y,q);
}
/* The next connection transition identifies the next branch of the old
 * remainder independently of which interior segment the new solve seeds. */
static GpsRetailStep next_branch(const GpsRetailRoute *r,int segment) {
    for(size_t i=(size_t)segment+1;i<r->count;i++) {
        GpsRetailStep a=r->steps[i-1],b=r->steps[i];
        int sequential=a.sector==b.sector && a.direction==b.direction &&
            (int)b.segment==(int)a.segment+(a.direction?1:-1);
        if(!sequential)return b;
    }
    return (GpsRetailStep){65535,65535,255};
}
static int drive(GpsRetailNetwork *n,float offset) {
    GpsRetailRoute base={0},active={0};
    GpsRouteState state={.solve_x=1695.2f,.solve_y=-883.6f};
    if(!gps_retail_branch_search(n,start,goal,0,&base,NULL) ||
       !gps_retail_branch_search(n,start,goal,0,&active,NULL) || base.count<11 ||
       base.points[10].y<start.y+20) {   /* the career route leaves to the north */
        fprintf(stderr,"no northbound route from the spawn\n");
        gps_retail_route_free(&base);gps_retail_route_free(&active);return 1;
    }
    printf("initial offset=%.0f count=%zu cost=%.2f polyline=%.2f seed=%u:%u:%u end=%.2f,%.2f goal_gap=%.2f\n",
           offset,base.count,base.cost,length(&base),base.steps[0].sector,base.steps[0].segment,base.steps[0].direction,
           base.points[base.count-1].x,base.points[base.count-1].y,
           hypotf(base.points[base.count-1].x-goal.x,base.points[base.count-1].y-goal.y));
    int was_on=0;
    float travelled=0,next=0,max_distance=0; int solves=0,changes=0,failed=0,steps=0;
    /* Include the off-network hand-over connector and the final lot approach. */
    GpsRetailPoint a=start;
    for(size_t edge=0;edge<=base.count;edge++) {
        GpsRetailPoint b=edge<base.count?base.points[edge]:goal;
        float dx=b.x-a.x,dy=b.y-a.y,len=hypotf(dx,dy);
        if(len<1e-5f){a=b;continue;}
        while(next<=travelled+len) {
            float t=(next-travelled)/len;
            GpsRetailPoint p={a.x+t*dx-offset*dy/len,a.y+t*dy+offset*dx/len,a.z+t*(b.z-a.z)};
            GpsRouteSample q={0};
            if(!sample(&active,&state,p,&q)){failed=1;break;}
            if(q.distance>max_distance)max_distance=q.distance;
            int retry=0;
            float mx=p.x-state.solve_x,my=p.y-state.solve_y;
            if(gps_retail_on_route(n,&active,p,5.f)) was_on=1;
            else retry=was_on || mx*mx+my*my>5.f*5.f;
            if(retry) {
                GpsRetailRoute fresh={0};GpsRouteState ns={0};GpsRouteSample nq={0};
                int routed=gps_retail_branch_search(n,p,goal,0,&fresh,NULL);
                int ok=routed && sample(&fresh,&ns,p,&nq);
                float turn=ok?atan2f(sinf(atan2f(nq.y-p.y,nq.x-p.x)-atan2f(q.y-p.y,q.x-p.x)),cosf(atan2f(nq.y-p.y,nq.x-p.x)-atan2f(q.y-p.y,q.x-p.x)))*180/3.14159265358979323846f:NAN;
                float delta=ok?nq.remaining-q.remaining:NAN;
                GpsRetailStep old_branch=next_branch(&active,q.segment);
                GpsRetailStep new_branch=next_branch(&fresh,0);
                int branch_changed=old_branch.sector!=new_branch.sector ||
                    old_branch.segment!=new_branch.segment || old_branch.direction!=new_branch.direction;
                int changed=!ok || branch_changed || fabsf(turn)>1 || fabsf(delta)>5;
                printf("resolve offset=%.0f at=%.1f pos=%.2f,%.2f distance=%.2f old_segment=%d old_remaining=%.2f router_ok=%d nodes=%zu guidance_ok=%d lookahead_delta_deg=%.2f length_delta=%.2f next_branch_changed=%d changed=%d\n",
                       offset,next,p.x,p.y,q.distance,q.segment,q.remaining,routed,fresh.count,ok,turn,delta,branch_changed,changed);
                solves++;changes+=changed;
                gps_retail_route_free(&active);active=fresh;
                state=(GpsRouteState){.solve_x=p.x,.solve_y=p.y};was_on=0;
                if(!ok){failed=1;break;}
            }
            steps++;next+=5;
        }
        if(failed){travelled=next;break;}
        travelled+=len;a=b;
    }
    printf("drive offset=%.0f metres=%.2f samples=%d resolves=%d changes=%d max_off=%.2f completed=%d\n",offset,travelled,steps,solves,changes,max_distance,!failed);
    gps_retail_route_free(&active);gps_retail_route_free(&base);
    return failed || changes;
}
int main(int argc,char **argv) {
    if(argc!=2){fprintf(stderr,"usage: %s dataroot\n",argv[0]);return 2;}
    static CareerData cd;
    char file[1024];
    snprintf(file,sizeof file,"%s/TRACKS/ROUTESL4RA/RoutesFreeRoam.bin",argv[1]);
    GpsRetailNetwork n={0};
    if(!cd_load(&cd,argv[1]) || !gps_retail_load(&n,file)){printf("SKIP gps_lot_drive: no game data\n");return 0;}
    GpsRetailBarrier b[CD_MAX_BARRIERS];int closed=0;
    for(int i=0;i<cd.nbarrier;i++) if(cd.barrier[i].stages&1)
        b[closed++]=(GpsRetailBarrier){cd.barrier[i].x0,cd.barrier[i].y0,cd.barrier[i].x1,cd.barrier[i].y1};
    if(!gps_retail_set_barriers(&n,b,(size_t)closed) || !closed){fprintf(stderr,"no closures\n");return 2;}
    const float offsets[]={0,-3,3};int failed=0;
    for(int i=0;i<3;i++)failed|=drive(&n,offsets[i]);
    gps_retail_free(&n);return failed;
}

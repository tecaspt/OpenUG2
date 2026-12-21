#include "gps_retail.h"
#include <stdio.h>

int main(void) {
    RoadSegment segments[2] = {
        {.x=0, .length=10, .left_width=2, .right_width=2, .dir_x=1,
         .flags=1u<<11, .connection={65535,65535}},
        {.x=10, .length=5, .left_width=3, .right_width=1, .dir_x=1,
         .flags=1u<<11, .connection={65535,65535}}
    };
    RoadSector sector={.id=1, .first_segment=0, .segment_count=2};
    GpsRetailNetwork n={.roads={.sectors=&sector, .segments=segments,
                               .sector_count=1, .segment_count=2}};
    GpsRetailPoint start={16,0,0};
    for (int branch=0; branch<2; ++branch) {
        GpsRetailRoute r={0};
        GpsRetailPoint goal={2,0,0};
        int ok=branch ? gps_retail_branch_search(&n,start,goal,0,&r,NULL)
                      : gps_retail_search(&n,start,goal,0,&r);
        if (!ok || r.count!=1 || r.steps[0].segment!=1) { fprintf(stderr,"goal behind segment was rejected\n"); return 1; }
        gps_retail_route_free(&r);
        goal.y=2;
        ok=branch ? gps_retail_branch_search(&n,start,goal,0,&r,NULL)
                  : gps_retail_search(&n,start,goal,0,&r);
        if (!ok || r.count!=1) { fprintf(stderr,"goal within left width was rejected\n"); return 1; }
        gps_retail_route_free(&r);
        goal.y=-2;
        ok=branch ? gps_retail_branch_search(&n,start,goal,0,&r,NULL)
                  : gps_retail_search(&n,start,goal,0,&r);
        if (!ok || r.count==1) { fprintf(stderr,"goal beyond right width was accepted early\n"); return 1; }
        gps_retail_route_free(&r);
        goal.y=0; goal.z=4.1f;
        ok=branch ? gps_retail_branch_search(&n,start,goal,0,&r,NULL)
                  : gps_retail_search(&n,start,goal,0,&r);
        if (ok) { fprintf(stderr,"goal above height limit was accepted\n"); return 1; }
    }
    /* Heading seed: from the middle of a straight sector, only the goal ahead of the heading is reachable. */
    {
        RoadSegment line[8];
        for (int i=0;i<8;i++) line[i]=(RoadSegment){.x=10.f*i,.length=10,.left_width=2,.right_width=2,.dir_x=1,.flags=1u<<11,.connection={65535,65535}};
        RoadSector ls={.id=2,.first_segment=0,.segment_count=8};
        GpsRetailNetwork m={.roads={.sectors=&ls,.segments=line,.sector_count=1,.segment_count=8}};
        GpsRetailPoint mid={45,0,0}, ahead={78,0,0}, behind={2,0,0};
        for (int branch=0; branch<2; ++branch) {
            const float hx[3]={1,-1,0};
            const int want_ahead[3]={1,0,1}, want_behind[3]={0,1,1};
            for (int k=0;k<3;k++) {
                gps_retail_set_heading(&m,hx[k],0);
                GpsRetailRoute r={0};
                int ok=branch ? gps_retail_branch_search(&m,mid,ahead,0,&r,NULL) : gps_retail_search(&m,mid,ahead,0,&r);
                gps_retail_route_free(&r);
                if (ok!=want_ahead[k]) { fprintf(stderr,"heading %g: goal ahead ok=%d\n",hx[k],ok); return 1; }
                ok=branch ? gps_retail_branch_search(&m,mid,behind,0,&r,NULL) : gps_retail_search(&m,mid,behind,0,&r);
                gps_retail_route_free(&r);
                if (ok!=want_behind[k]) { fprintf(stderr,"heading %g: goal behind ok=%d\n",hx[k],ok); return 1; }
            }
        }
    }
    puts("gps_retail_goal_test: PASS");
    return 0;
}

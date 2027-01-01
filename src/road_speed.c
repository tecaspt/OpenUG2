#include "road_speed.h"
#include <math.h>

/* A circle through three points in the horizontal plane. The limiting
 * case of a straight line or a repeated point has zero curvature. */
static double bend(const RoadSpeedEdge *edge) {
    if (!edge->previous || !edge->next || !edge->behind || !edge->ahead) return 0;
    const RoadSpeedLine *a=edge->behind->line, *b=edge->line, *c=edge->ahead->line;
    double x=(double)a->x-b->x, y=(double)a->y-b->y;
    double u=(double)c->x-b->x, v=(double)c->y-b->y;
    double lengths=hypot(x,y)*hypot(u,v)*hypot(x-u,y-v);
    return lengths>0 ? fmin(1000,2*fabs(x*v-y*u)/lengths) : 0;
}

static int lower_speed(RoadSpeedLine *line, const RoadSpeedLine *other, double rate) {
    if (line->speed<=other->speed) return 0;
    double x=(double)line->x-other->x, y=(double)line->y-other->y, z=(double)line->z-other->z;
    double limit=sqrt(other->speed*other->speed+2*rate*sqrt(x*x+y*y+z*z));
    if (limit>=line->speed) return 0;
    line->speed=(uint8_t)limit;
    return 1;
}

/* Approach a slower point under braking, or accelerate from a slower point.
 * Junction passes include the short intermediate links that were skipped
 * when choosing the endpoint. All of them use that same endpoint. */
static int propagate(RoadSpeedLine *line, const CratRoadProfile *profile, float braking,
                     int accelerating, int junction) {
    int changed=0;
    for (unsigned j=0;j<line->count;j++) {
        RoadSpeedEdge *e=&line->edge[j];
        const RoadSpeedEdge *end=accelerating?e->behind:e->ahead;
        if (!end) continue;
        double rate=accelerating?crat_road_acceleration(profile,end->line->speed):braking;
        changed|=lower_speed(line,end->line,rate);
        if (!junction) continue;
        e=accelerating?e->previous:e->next;
        for (int skip=0;e && e!=end && skip<10;skip++) {
            changed|=lower_speed(e->line,end->line,rate);
            e=accelerating?e->previous:e->next;
        }
    }
    return changed;
}

int road_speed_compute(RoadSpeedGraph *g, const CratRoadProfile *profile,
                       float braking, float lateral_g) {
    if (!g || !g->lines || !g->count || (g->count&1) || (g->join_count && !g->joins) ||
        !profile || profile->cap_mps>UINT8_MAX || !isfinite(crat_road_acceleration(profile,0)) ||
        !isfinite(braking) || braking<=0 || !isfinite(lateral_g) || lateral_g<=0) return 0;
    road_speed_stencil(g,30);
    for (size_t i=0;i<g->count;i++) {
        RoadSpeedLine *line=g->lines+i;
        double curvature=0;
        for (unsigned j=0;j<line->count;j++) curvature=fmax(curvature,bend(&line->edge[j]));
        double limit=profile->cap_mps;
        if (curvature>0) limit=fmin(limit,sqrt(9.8f*(double)lateral_g/curvature));
        line->speed=(uint8_t)(float)limit;
    }

    road_speed_stencil(g,1);
    for (int pass=0;pass<10;pass++) {
        int changed=0;
        for (size_t i=0;i<g->join_count;i++) {
            changed|=propagate(g->joins[i].from,profile,braking,0,1);
            changed|=propagate(g->joins[i].to,profile,braking,1,1);
        }
        /* Within sectors each sweep follows one direction for acceleration
         * and the opposite direction for braking. */
        for (size_t i=0;i<g->count;i+=2) {
            changed|=propagate(g->lines+i+1,profile,braking,0,0);
            changed|=propagate(g->lines+i,profile,braking,1,0);
        }
        for (size_t i=g->count;i;i-=2) {
            changed|=propagate(g->lines+i-2,profile,braking,0,0);
            changed|=propagate(g->lines+i-1,profile,braking,1,0);
        }
        if (!changed) break;
    }
    return 1;
}

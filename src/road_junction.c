#include "road_junction.h"
#include <math.h>

static int eligible(const GpsRetailNetwork *n, const RoadSpeedLine *line) {
    if (!line || !(line->road->flags & (1u << (line->direction ? 11 : 18)))) return 0;
    for (size_t i=0;i<n->roads.sector_count;i++) {
        const RoadSector *s=&n->roads.sectors[i];
        if (s->id==line->sector)
            return (s->flags & ((1u<<6)|(1u<<9)|(1u<<10)))==(1u<<6);
    }
    return 0;
}

/* Time the primary line. On reaching the time horizon, use the station
 * of the next candidate. Running out of road restores the start station. */
static float projected(const GpsRetailNetwork *n, const RoadSpeedGraph *g,
                       const RoadSpeedLine *start) {
    const RoadSpeedLine *from=start;
    const RoadSpeedEdge *next=start->edge[0].ahead;
    float time=0;
    /* A broken chain can cycle through coincident points. Bound work
     * even if the elapsed time never increases. */
    for (unsigned hops=0;next && hops<65536;hops++) {
        const RoadSpeedLine *to=next->line;
        if (time>=10) return to->road->race_distance;
        double x=(double)to->x-from->x, y=(double)to->y-from->y, z=(double)to->z-from->z;
        double speed=.5*(from->speed+to->speed);
        if (!(speed>0)) return NAN;
        time=(float)(time+sqrt(x*x+y*y+z*z)/speed);
        next=next->ahead;
        from=to;
        /* A marked mandatory turn takes three seconds in addition to
         * the travel over the link, which is timed on the next step. */
        for (int j=0;j<2;j++) {
            unsigned ref=to->road->connection[j];
            if (ref==UINT16_MAX || ref>=n->connection_count) continue;
            const GpsRetailConnection *c=n->connections+ref;
            uint32_t flags=c->raw_flags;
            if ((flags&15)!=2 || !(flags&(1u<<26)) ||
                ((flags>>18)&1)!=to->direction) continue;
            unsigned d=to->direction^((flags>>23)&1);
            const RoadSpeedLine *dest=road_speed_line(g,c->sector[0],c->index[0],d);
            if (!dest) return NAN;
            time+=3;
            next=&dest->edge[0];
            break;
        }
    }
    return next ? NAN : start->road->race_distance;
}

int road_junction_prepare(GpsRetailNetwork *n, const RoadSpeedGraph *g,
                          float loop_length, uint32_t track_flags) {
    if (!n || !g || !g->lines || !g->count || !n->roads.sectors || !n->roads.segments ||
        (n->connection_count && !n->connections) ||
        !isfinite(loop_length) || loop_length<0) return 0;
    if (track_flags&2) return 1;
    for (size_t i=0;i<n->connection_count;i++) {
        GpsRetailConnection *c=n->connections+i;
        uint32_t f=c->raw_flags;
        unsigned type=f&15;
        if ((type!=0 && type!=1 && type!=4) || c->sector[0]==c->sector[1]) continue;
        unsigned db=(f>>18)&1, da=db^((f>>23)&1);
        const RoadSpeedLine *a=road_speed_line(g,c->sector[0],c->index[0],da);
        const RoadSpeedLine *b=road_speed_line(g,c->sector[1],c->index[1],db);
        if (!eligible(n,a) || !eligible(n,b)) continue;
        double delta=(double)projected(n,g,a)-projected(n,g,b);
        if (!isfinite(delta)) continue;
        if (loop_length>0) {
            if (delta<-.5*loop_length) delta+=loop_length;
            else if (delta>.5*loop_length) delta-=loop_length;
        }
        if (delta < -20) c->raw_flags=(f & ~15u)|1u;
        else if (delta > 20) c->raw_flags=f & ~15u;
    }
    return 1;
}

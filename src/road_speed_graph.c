#include "road_speed_graph.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { SPEED_SECTORS = 1500 };

void road_speed_graph_free(RoadSpeedGraph *g) {
    if (!g) return;
    free(g->lines); free(g->joins); free(g->sector_start); free(g->sector_size);
    memset(g,0,sizeof *g);
}
RoadSpeedLine *road_speed_line(const RoadSpeedGraph *g,int sector,int index,unsigned direction) {
    if (!g || !g->lines || !g->sector_start || !g->sector_size || sector<0 || sector>=SPEED_SECTORS || index<0 ||
        (size_t)index>=g->sector_size[sector] || direction>1) return NULL;
    return &g->lines[g->sector_start[sector] + (size_t)index*2 + direction];
}
static RoadSpeedEdge *stencil_edge(RoadSpeedEdge *edge,float distance,int forward) {
    RoadSpeedLine *source=edge->line;
    RoadSpeedEdge *candidate=forward?edge->next:edge->previous;
    double limit=(double)distance*distance;
    for (int skipped=0;candidate && skipped<10;skipped++) {
        RoadSpeedEdge *following=forward?candidate->next:candidate->previous;
        if (!following) break;
        RoadSpeedLine *p=candidate->line;
        double dx=(double)p->x-source->road->x,dy=(double)p->y-source->road->y;
        double projection=dx*source->tx+dy*source->ty;
        double x=(double)p->x-source->x,y=(double)p->y-source->y,z=(double)p->z-source->z;
        if ((forward?projection<=0:projection>=0) ||
            (projection*projection<limit && x*x+y*y+z*z<limit)) candidate=following;
        else break;
    }
    return candidate;
}
void road_speed_stencil(RoadSpeedGraph *g,float distance) {
    if (!g || !isfinite(distance) || distance<0) return;
    for (size_t i=0;i<g->count;i++) for(unsigned j=0;j<g->lines[i].count;j++) {
        RoadSpeedEdge *e=&g->lines[i].edge[j];
        e->ahead=stencil_edge(e,distance,1); e->behind=stencil_edge(e,distance,0);
    }
}
static int enabled(const RoadSpeedLine *l) {
    return l && (l->road->flags & (1u << (l->direction ? 11 : 18)));
}
static RoadSpeedEdge *clone_edge(RoadSpeedLine *l) {
    if (l->count>=3) return NULL;
    unsigned n=l->count++;
    l->edge[n]=l->edge[n-1];
    return &l->edge[n];
}
int road_speed_graph_build(RoadSpeedGraph *out,const GpsRetailNetwork *n) {
    if (!out || !n || out->lines || out->joins || out->sector_start || out->sector_size ||
        out->count || out->join_count || (n->roads.sector_count && !n->roads.sectors) ||
        (n->roads.segment_count && !n->roads.segments) || (n->connection_count && !n->connections)) return 0;
    RoadSpeedGraph g={0};
    if (n->roads.sector_count>UINT16_MAX+1u ||
        n->roads.segment_count>n->roads.sector_count*(size_t)UINT16_MAX ||
        n->connection_count>SIZE_MAX/sizeof *g.joins) return 0;
    const RoadSector **sectors=calloc(SPEED_SECTORS,sizeof *sectors);
    unsigned char *seen=calloc(UINT16_MAX+1u,1);
    unsigned char *used=calloc(n->roads.segment_count ? n->roads.segment_count : 1,1);
    if (!sectors || !seen || !used) goto fail;
    g.sector_start=calloc(SPEED_SECTORS,sizeof *g.sector_start);
    g.sector_size=calloc(SPEED_SECTORS,sizeof *g.sector_size);
    if (!g.sector_start || !g.sector_size) goto fail;
    for(size_t i=0;i<n->roads.sector_count;i++) {
        const RoadSector *s=&n->roads.sectors[i];
        if(s->segment_count>UINT16_MAX || s->first_segment>n->roads.segment_count ||
           s->segment_count>n->roads.segment_count-s->first_segment || seen[s->id]++) goto fail;
        for(size_t j=0;j<s->segment_count;j++) if(used[s->first_segment+j]++) goto fail;
        if(s->id<SPEED_SECTORS) sectors[s->id]=s;
    }
    /* Sweep in sector-number order, independent of file placement. */
    for(int id=0;id<SPEED_SECTORS;id++) {
        const RoadSector *s=sectors[id];
        if(!s || !(s->flags & (1u<<6)) || (s->flags & (1u<<9)))continue;
        if(s->segment_count>(SIZE_MAX-g.count)/2) goto fail;
        g.sector_start[id]=g.count;g.sector_size[id]=s->segment_count;g.count+=2*s->segment_count;
    }
    if(g.count>SIZE_MAX/sizeof *g.lines) goto fail;
    g.lines=calloc(g.count?g.count:1,sizeof *g.lines);
    g.joins=calloc(n->connection_count?n->connection_count:1,sizeof *g.joins);
    if(!g.lines || !g.joins)goto fail;
    for(int id=0;id<SPEED_SECTORS;id++) if(g.sector_size[id]) {
        const RoadSector *s=sectors[id];
        for(size_t i=0;i<s->segment_count;i++) for(unsigned d=0;d<2;d++) {
            RoadSpeedLine *l=road_speed_line(&g,id,(int)i,d);
            const RoadSegment *r=&n->roads.segments[s->first_segment+i], *prev=i?r-1:r;
            if(!isfinite(r->x)||!isfinite(r->y)||!isfinite(r->z)||!isfinite(r->dir_x)||!isfinite(r->dir_y)||
               !isfinite(prev->dir_x)||!isfinite(prev->dir_y)||!isfinite(r->left_width)||!isfinite(r->right_width)||
               r->left_width<0 || r->right_width<0)goto fail;
            l->road=r;l->direction=d;l->sector=id;l->index=(int)i;l->count=1;l->edge[0].line=l;
            l->speed=r->speed[d];
            l->tx=d?-prev->dir_x:r->dir_x;l->ty=d?-prev->dir_y:r->dir_y;
            if(l->tx==0 && l->ty==0)goto fail;
            double offset=(double)r->line[d]*fmax(r->left_width,r->right_width)/128.0;
            double z=(double)r->z+offset*(d?-r->slope_lateral:r->slope_lateral)/128.0;
            l->x=(float)(r->x+offset*l->ty);l->y=(float)(r->y-offset*l->tx);l->z=(float)z;
            if(!isfinite(l->x)||!isfinite(l->y)||!isfinite(l->z))goto fail;
            int next=(int)i+(d?-1:1),before=(int)i+(d?1:-1);
            RoadSpeedLine *a=road_speed_line(&g,id,next,d),*b=road_speed_line(&g,id,before,d);
            l->edge[0].next=a?&a->edge[0]:NULL;l->edge[0].previous=b?&b->edge[0]:NULL;
        }
    }
    for(size_t i=0;i<n->connection_count;i++) {
        const GpsRetailConnection *c=&n->connections[i];
        unsigned type=c->raw_flags&15, d=(c->raw_flags>>18)&1, to=d^((c->raw_flags>>23)&1);
        if(type==3 || type==7 || type==8 || (c->raw_flags&(1u<<26)) ||
           c->sector[0]<0 || c->sector[1]<0 || c->sector[0]==c->sector[1] ||
           c->sector[0]>=SPEED_SECTORS || c->sector[1]>=SPEED_SECTORS ||
           !sectors[c->sector[0]] || !sectors[c->sector[1]] ||
           (sectors[c->sector[0]]->flags&((1u<<9)|(1u<<10))) ||
           (sectors[c->sector[1]]->flags&((1u<<9)|(1u<<10))))continue;
        RoadSpeedLine *a=road_speed_line(&g,c->sector[0],c->index[0],to);
        RoadSpeedLine *b=road_speed_line(&g,c->sector[1],c->index[1],d);
        if(!a || !b) continue;
        /* Speed propagation revisits both endpoints even when the point
         * flags disallow adding the link itself. */
        g.joins[g.join_count++]=(RoadSpeedJoin){b,a,i};
        if(!enabled(a)||!enabled(b))continue;
        /* A mandatory return cancels the displaced approach to A. */
        for(int j=0;j<2;j++) {
            unsigned ref=a->road->connection[j];
            if(ref==UINT16_MAX || ref>=n->connection_count)continue;
            const GpsRetailConnection *v=&n->connections[ref];
            if(((v->raw_flags>>18)&1)==a->direction)continue;
            unsigned t=v->raw_flags&15;
            int sector=v->sector[t==3?1:0], index=v->index[t==3?1:0];
            if(sector!=b->sector || index!=b->index)continue;
            if(t==2 && a->edge[0].previous) {
                RoadSpeedLine *old=a->edge[0].previous->line;
                RoadSpeedLine *peer=road_speed_line(&g,old->sector,old->index,a->direction);
                a->edge[0].previous=NULL;
                if(peer) for(unsigned k=0;k<peer->count;k++) peer->edge[k].next=NULL;
            }
            break;
        }
        /* A mandatory departure replaces B's existing successor. Other
         * departures get a separate branch with the inherited approach. */
        RoadSpeedEdge *be;
        if(type==2) {
            be=&b->edge[0];
            if(be->next) {
                RoadSpeedLine *old=be->next->line;
                RoadSpeedLine *peer=road_speed_line(&g,old->sector,old->index,b->direction);
                if(peer) for(unsigned k=0;k<peer->count;k++)peer->edge[k].previous=NULL;
            }
        } else { be=clone_edge(b);if(!be)goto fail; }
        RoadSpeedEdge *ae=a->edge[0].previous?clone_edge(a):&a->edge[0];
        if(!ae)goto fail;
        be->next=ae;ae->previous=be;
    }
    free(sectors);free(seen);free(used);*out=g;return 1;
fail:
    free(sectors);free(seen);free(used);road_speed_graph_free(&g);return 0;
}

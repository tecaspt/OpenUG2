#include "gps_retail.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned u16(const unsigned char *p) { return p[0] | (unsigned)p[1]<<8; }
static uint32_t u32(const unsigned char *p) { return u16(p) | (uint32_t)u16(p+2)<<16; }
static float f32(const unsigned char *p) { uint32_t u=u32(p); float f; memcpy(&f,&u,4); return f; }
void gps_retail_free(GpsRetailNetwork *n) {
    if (!n) return;
    road_sectors_free(&n->roads); free(n->connections); free(n->seg_blocked); free(n->conn_blocked); memset(n,0,sizeof *n);
}
void gps_retail_route_free(GpsRetailRoute *r) {
    if (!r) return;
    free(r->steps); free(r->points); memset(r,0,sizeof *r);
}
int gps_retail_load(GpsRetailNetwork *n, const char *path) {
    GpsRetailNetwork tmp={0}; unsigned char *buf=NULL; FILE *f=NULL; long len; size_t pos=0; int have_roads=0, have_conn=0;
    if (!n || !path || n->roads.sectors || n->roads.segments || n->connections) return 0;
    f=fopen(path,"rb"); if (!f) return 0;
    if (fseek(f,0,SEEK_END) || (len=ftell(f))<0 || fseek(f,0,SEEK_SET)) goto fail;
    buf=malloc((size_t)len); if (!buf || fread(buf,1,(size_t)len,f)!=(size_t)len) goto fail;
    fclose(f); f=NULL;
    while ((size_t)len-pos>=8) {
        uint32_t kind=u32(buf+pos), size=u32(buf+pos+4);
        if (size>(size_t)len-pos-8) goto fail;
        if (kind==0x34121) {
            if (have_roads++ || !road_sectors_parse(&tmp.roads,buf+pos,(size_t)size+8)) goto fail;
        } else if (kind==0x34122) {
            if (have_conn++ || size<4 || (size-4)%32) goto fail;
            tmp.connection_count=(size-4)/32;
            tmp.connections=calloc(tmp.connection_count,sizeof *tmp.connections);
            if (tmp.connection_count && !tmp.connections) goto fail;
            for (size_t i=0;i<tmp.connection_count;i++) {
                const unsigned char *p=buf+pos+12+i*32; GpsRetailConnection *c=&tmp.connections[i];
                c->race_distance=f32(p);
                c->choice_sector[0]=(int16_t)u16(p+24); c->choice_sector[1]=(int16_t)u16(p+26);
                c->choice_index[0]=(int16_t)u16(p+28); c->choice_index[1]=(int16_t)u16(p+30);
                c->index[0]=(int16_t)u16(p+4); c->index[1]=(int16_t)u16(p+6);
                c->sector[0]=(int16_t)u16(p+8); c->sector[1]=(int16_t)u16(p+10);
                uint32_t flags=u32(p+12);
                c->raw_flags=flags;
                c->flags=(flags & ~255u) | ((flags>>8)&255u);
            }
        }
        pos+=8+(size_t)size;
    }
    if (pos!=(size_t)len || !have_roads || !have_conn) goto fail;
    free(buf); *n=tmp; return 1;
fail:
    if (f) fclose(f);
    free(buf); gps_retail_free(&tmp); return 0;
}
static int contains(const RoadSegment *s, GpsRetailPoint p, float margin) {
    float x=p.x-s->x,y=p.y-s->y;
    float along=x*s->dir_x+y*s->dir_y, lateral=x*s->dir_y-y*s->dir_x;
    return fabsf(p.z-s->z)<4 && along>=-margin && along<=s->length+margin &&
           lateral>=-s->left_width-margin && lateral<=s->right_width+margin;
}
/* 0x413250 checks the lateral road bounds and both adjacent lengths. */
static int contains_goal(const RoadSectors *r, size_t si, size_t first, GpsRetailPoint p) {
    const RoadSegment *s=&r->segments[si];
    float x=p.x-s->x, y=p.y-s->y;
    float along=x*s->dir_x+y*s->dir_y, lateral=-x*s->dir_y+y*s->dir_x;
    float previous=si>first ? r->segments[si-1].length : s->length;
    return fabsf(p.z-s->z)<=4 && along>=-previous && along<=s->length &&
           lateral>=-s->right_width && lateral<=s->left_width;
}
void gps_retail_set_heading(GpsRetailNetwork *n, float hx, float hy) { if (n) { n->heading[0]=hx; n->heading[1]=hy; } }
/* Direction d=1 runs along the segment vector; reject the start direction pointing against the heading. */
static int seed_ok(const GpsRetailNetwork *n, const RoadSegment *g, int d) {
    if (!n->heading[0] && !n->heading[1]) return 1;
    float dot=g->dir_x*n->heading[0]+g->dir_y*n->heading[1];
    return d ? dot>=0 : dot<=0;
}
/* 0x40f180 fallback (called again without the strict flags at 0x4115e4): with no segment
   containing the car, the nearest segment (0x5d4410 distance) under 90 m (0x784e8c) is used. */
static size_t find_seed(const RoadSectors *r, GpsRetailPoint p) {
    size_t best=r->segment_count; float bd=90.f;
    for (size_t i=0;i<r->segment_count;i++) if (contains(&r->segments[i],p,5)) return i;
    for (size_t i=0;i<r->segment_count;i++) {
        const RoadSegment *g=&r->segments[i];
        float x=p.x-g->x, y=p.y-g->y, t=x*g->dir_x+y*g->dir_y;
        if (t<0) t=0;
        if (t>g->length) t=g->length;
        float dx=x-t*g->dir_x, dy=y-t*g->dir_y, d=sqrtf(dx*dx+dy*dy);
        if (d<bd) { bd=d; best=i; }
    }
    return best;
}
/* Goals off the network (car lots, shops) are located the same way: the nearest
   segment under 90 m; the goal becomes the point on it closest to the destination. */
static GpsRetailPoint locate_goal(const RoadSectors *r, GpsRetailPoint p) {
    size_t i=find_seed(r,p);
    if (i>=r->segment_count || contains(&r->segments[i],p,5)) return p;
    const RoadSegment *g=&r->segments[i];
    float t=(p.x-g->x)*g->dir_x+(p.y-g->y)*g->dir_y;
    if (t<0) t=0;
    if (t>g->length) t=g->length;
    return (GpsRetailPoint){g->x+t*g->dir_x,g->y+t*g->dir_y,p.z}; /* height test (0x4132ab) still applies */
}
static int cross2(const GpsRetailBarrier *b,float ax,float ay,float bx,float by) {
    float rx=b->x1-b->x0, ry=b->y1-b->y0, sx=bx-ax, sy=by-ay, den=rx*sy-ry*sx;
    if (den==0) return 0;
    float t=((ax-b->x0)*sy-(ay-b->y0)*sx)/den, u=((ax-b->x0)*ry-(ay-b->y0)*rx)/den;
    return t>=0 && t<=1 && u>=0 && u<=1;
}
static int hits(const GpsRetailBarrier *b,size_t n,const RoadSegment *a,const RoadSegment *c) {
    for (size_t i=0;i<n;i++) if (cross2(b+i,a->x,a->y,c->x,c->y)) return 1;
    return 0;
}
int gps_retail_set_barriers(GpsRetailNetwork *n, const GpsRetailBarrier *b, size_t count) {
    free(n->seg_blocked); free(n->conn_blocked);
    n->seg_blocked=calloc(n->roads.segment_count+1,1); n->conn_blocked=calloc(n->connection_count+1,1);
    if (!n->seg_blocked || !n->conn_blocked) return 0;
    static int lookup[65536]; for (int i=0;i<65536;i++) lookup[i]=-1;
    for (size_t i=0;i<n->roads.sector_count;i++) lookup[n->roads.sectors[i].id]=(int)i;
    for (size_t i=0;i<n->roads.sector_count;i++) {
        const RoadSector *s=&n->roads.sectors[i];
        for (size_t j=0;j<s->segment_count;j++) {
            size_t k=s->first_segment+j; const RoadSegment *g=&n->roads.segments[k];
            if (j+1<s->segment_count) n->seg_blocked[k]=(unsigned char)hits(b,count,g,g+1);
            for (int e=0;e<2;e++) {
                unsigned ref=g->connection[e]; if (ref>=n->connection_count) continue;
                const GpsRetailConnection *c=&n->connections[ref]; int end=(c->flags&15)==3;
                int sid=c->sector[end], ix=c->index[end];
                if (sid<0 || ix<0 || lookup[sid]<0 || (size_t)ix>=n->roads.sectors[lookup[sid]].segment_count) continue;
                if (hits(b,count,g,&n->roads.segments[n->roads.sectors[lookup[sid]].first_segment+(size_t)ix])) n->conn_blocked[ref]=1;
            }
        }
    }
    return 1;
}
/* 0x40cbc0: a transition costs the XY displacement projected on the travel direction. */
static float transition(const RoadSegment *segs,size_t si,size_t first,int d,size_t to) {
    const RoadSegment *s=&segs[si], *v=(!d && si>first)?s-1:s; float k=d?1.f:-1.f;
    return k*((segs[to].x-s->x)*v->dir_x+(segs[to].y-s->y)*v->dir_y);
}
int gps_retail_on_route(const GpsRetailNetwork *n, const GpsRetailRoute *route,
                        GpsRetailPoint p, float margin) {
    if (!n || !route) return 0;
    const RoadSector *s=NULL;
    for (size_t k=0;k<route->count;k++) {
        GpsRetailStep step=route->steps[k];
        if (!s || s->id!=step.sector) {
            s=NULL;
            for (size_t i=0;i<n->roads.sector_count;i++)
                if (n->roads.sectors[i].id==step.sector) { s=&n->roads.sectors[i]; break; }
        }
        if (!s || step.segment>=s->segment_count) continue;
        const RoadSegment *o=&n->roads.segments[s->first_segment+step.segment];
        float x=p.x-o->x, y=p.y-o->y, along=x*o->dir_x+y*o->dir_y, lateral=x*o->dir_y-y*o->dir_x;
        float prev=step.segment ? o[-1].length : o->length;
        if (along>-prev-margin && along<o->length+margin &&
            lateral>-o->left_width-margin && lateral<o->right_width+margin) return 1;
    }
    return 0;
}
typedef struct { size_t state; float g, f; int parent; } Node;
int gps_retail_search(const GpsRetailNetwork *n, GpsRetailPoint start, GpsRetailPoint goal, int mode, GpsRetailRoute *out) {
    const RoadSectors *r; int *owner=NULL, *lookup=NULL, *best=NULL; Node *nodes=NULL;
    int *open=NULL, on=0, count=0, capacity=0, found=-1, result=0;
    size_t seed=0, ns;
    if (!n || !out || out->steps || out->points || out->count || mode<0 || mode>2) return 0;
    r=&n->roads; ns=r->segment_count;
    if (!ns || ns > (size_t)(INT_MAX-2)/6) return 0;
    owner=malloc(ns*sizeof *owner); lookup=malloc(65536*sizeof *lookup); best=malloc(ns*2*sizeof *best);
    capacity=(int)(ns*6+2);
    nodes=malloc((size_t)capacity*sizeof *nodes); open=malloc((size_t)capacity*sizeof *open);
    if (!owner || !lookup || !best || !nodes || !open) goto done;
    for (int i=0;i<65536;i++) lookup[i]=-1;
    for (size_t i=0;i<ns*2;i++) best[i]=-1;
    for (size_t i=0;i<r->sector_count;i++) {
        const RoadSector *s=&r->sectors[i];
        if (lookup[s->id]!=-1 || s->first_segment>ns || s->segment_count>ns-s->first_segment) goto done;
        lookup[s->id]=(int)i;
        for (size_t j=0;j<s->segment_count;j++) owner[s->first_segment+j]=(int)i;
    }
    seed=find_seed(r,start); goal=locate_goal(r,goal);
    if (seed==ns) goto done;
    for (int d=0;d<2;d++) {
        if (!seed_ok(n,&r->segments[seed],d)) continue;
        nodes[count]=(Node){seed*2+(size_t)d,0,0,-1};
        best[seed*2+d]=count; open[on++]=count++;
    }
    while (on) {
        int oi=0;
        for (int i=1;i<on;i++) if (nodes[open[i]].f<nodes[open[oi]].f) oi=i;
        int cur=open[oi]; memmove(open+oi,open+oi+1,(size_t)(--on-oi)*sizeof *open);
        Node v=nodes[cur]; size_t si=v.state/2; int d=(int)(v.state&1);
        if (best[v.state]!=cur) continue;
        const RoadSegment *s=&r->segments[si]; const RoadSector *sector=&r->sectors[owner[si]];
        if (contains_goal(r,si,sector->first_segment,goal)) { found=cur; break; }
        if (!(s->flags & (1u<<(mode==0?11:mode==1?25:27)))) continue;
        size_t next[3]; int nd[3], num=0, seq=1;
        for (int j=0;j<2;j++) {
            unsigned ref=s->connection[j]; if (ref>=n->connection_count) continue;
            const GpsRetailConnection *c=&n->connections[ref]; unsigned f=c->flags, type=f&15;
            if (((f>>18)&1u)==(unsigned)d) { if (type==3) seq=0; continue; }
            unsigned t=(f>>(mode==1?4:0))&15;
            int stop=t==2 || (mode==2 && t==8);
            if (!stop && (t==5 || t==10 || t==7 || (mode==0 && t==8))) continue;
            int end=type==3, sid=c->sector[end], index=c->index[end];
            if (sid>=0 && index>=0 && lookup[sid]>=0) {
                const RoadSector *dest=&r->sectors[lookup[sid]];
                if ((size_t)index<dest->segment_count) { next[num]=dest->first_segment+(size_t)index; nd[num++]=d^((f>>23)&1); }
            }
            if (stop) break;
        }
        size_t local=si-sector->first_segment;
        if (seq && ((d && local+1<sector->segment_count) || (!d && local>0))) { next[num]=d?si+1:si-1; nd[num++]=d; }
        float step=d || !local ? s->length : r->segments[si-1].length;
        for (int j=0;j<num;j++) {
            size_t state=next[j]*2+(size_t)nd[j]; float g=v.g+step;
            if (best[state]>=0 && nodes[best[state]].g<=g) continue;
            if (count>=capacity) goto done;
            nodes[count]=(Node){state,g,g,cur};
            best[state]=count; open[on++]=count++;
        }
    }
    if (found>=0) {
        size_t count_steps=0; for (int i=found;i>=0;i=nodes[i].parent) count_steps++;
        out->steps=malloc(count_steps*sizeof *out->steps); out->points=malloc(count_steps*sizeof *out->points);
        if (!out->steps || !out->points) { gps_retail_route_free(out); goto done; }
        out->count=count_steps; out->cost=nodes[found].g;
        for (int i=found;i>=0;i=nodes[i].parent) {
            size_t state=nodes[i].state, si=state/2; const RoadSector *s=&r->sectors[owner[si]]; const RoadSegment *p=&r->segments[si];
            --count_steps; out->steps[count_steps]=(GpsRetailStep){s->id,(uint16_t)(si-s->first_segment),(unsigned char)(state&1)};
            out->points[count_steps]=(GpsRetailPoint){p->x,p->y,p->z};
        }
        result=1;
    }
done:
    free(owner); free(lookup); free(best); free(nodes); free(open); return result;
}

/* A candidate represents a complete run from first to last, inclusive. */
typedef struct {
    size_t first, last;
    int direction, parent, goal;
    float g, f;
} Branch;

typedef struct {
    const GpsRetailNetwork *network;
    const int *owner, *lookup;
    GpsRetailPoint goal;
    int mode;
} BranchContext;

/* Stop at the next usable connection, at the goal, or at a sector end. */
static Branch walk_branch(const BranchContext *c, size_t first, int direction,
                          float g, int parent) {
    const RoadSectors *r=&c->network->roads;
    Branch b={first,first,direction,parent,0,g,0};
    const RoadSector *sector=&r->sectors[c->owner[first]];
    for (;;) {
        size_t si=b.last, local=si-sector->first_segment;
        const RoadSegment *s=&r->segments[si];
        if (contains_goal(r,si,sector->first_segment,c->goal)) { b.goal=1; break; }
        if (!(s->flags & (1u<<(c->mode==0?11:c->mode==1?25:27)))) break;
        int decision=0, seq=1;
        for (int j=0;j<2;j++) {
            unsigned ref=s->connection[j]; if (ref>=c->network->connection_count) continue;
            const GpsRetailConnection *conn=&c->network->connections[ref];
            unsigned f=conn->flags, type=f&15, t=(f>>(c->mode==1?4:0))&15;
            if (((f>>18)&1u)==(unsigned)direction) { if (type==3) seq=0; continue; }
            int stop=t==2 || (c->mode==2 && t==8);
            if (!stop && (t==5 || t==10 || t==7 || (c->mode==0 && t==8))) continue;
            if (c->network->conn_blocked && c->network->conn_blocked[ref]) continue;
            int end=type==3, sid=conn->sector[end], index=conn->index[end];
            if (sid>=0 && index>=0 && c->lookup[sid]>=0 &&
                (size_t)index<r->sectors[c->lookup[sid]].segment_count) decision=1;
            if (stop) break;
        }
        if (c->network->seg_blocked && (direction?c->network->seg_blocked[si]:local>0 && c->network->seg_blocked[si-1])) seq=0;
        if (decision || !seq || (direction ? local+1>=sector->segment_count : local==0)) break;
        b.g+=direction || !local ? s->length : r->segments[si-1].length;
        b.last=direction?si+1:si-1;
        if (b.g>10000.f) break;
    }
    const RoadSegment *end=&r->segments[b.last];
    b.f=b.g+hypotf(end->x-c->goal.x,end->y-c->goal.y);
    return b;
}

int gps_retail_branch_search(const GpsRetailNetwork *n, GpsRetailPoint start,
                             GpsRetailPoint goal, int mode, GpsRetailRoute *out,
                             size_t *closed_count) {
    const RoadSectors *r; int *owner=NULL, *lookup=NULL, *open=NULL, *closed=NULL;
    Branch *nodes=NULL; int on=0, cn=0, count=0, found=-1, result=0;
    enum { GPS_OPEN_MAX=159, GPS_CLOSED_MAX=0x4ff, GPS_NODE_MAX=2+3*GPS_CLOSED_MAX };
    if (closed_count) *closed_count=0;
    if (!n || !out || out->steps || out->points || out->count || mode<0 || mode>2) return 0;
    r=&n->roads; if (!r->segment_count) return 0;
    owner=malloc(r->segment_count*sizeof *owner); lookup=malloc(65536*sizeof *lookup);
    nodes=malloc(GPS_NODE_MAX*sizeof *nodes); open=malloc(GPS_OPEN_MAX*sizeof *open); closed=malloc(GPS_CLOSED_MAX*sizeof *closed);
    if (!owner || !lookup || !nodes || !open || !closed) goto done;
    for (int i=0;i<65536;i++) lookup[i]=-1;
    for (size_t i=0;i<r->segment_count;i++) owner[i]=-1;
    for (size_t i=0;i<r->sector_count;i++) {
        const RoadSector *s=&r->sectors[i];
        if (lookup[s->id]!=-1 || s->first_segment>r->segment_count || s->segment_count>r->segment_count-s->first_segment) goto done;
        lookup[s->id]=(int)i;
        for (size_t j=0;j<s->segment_count;j++) owner[s->first_segment+j]=(int)i;
    }
    size_t seed=find_seed(r,start); goal=locate_goal(r,goal);
    if (seed==r->segment_count || owner[seed]<0) goto done;
    BranchContext ctx={n,owner,lookup,goal,mode};
    int seeds=0;
    for (size_t k=0;k<=r->sector_count;k++) {
        size_t at=seed;
        if (k<r->sector_count) {
            const RoadSector *sec=&r->sectors[k]; size_t j=0;
            for (;j<sec->segment_count;j++) { const RoadSegment *q=&r->segments[sec->first_segment+j];
                if ((q->flags & (1u<<(mode==0?11:mode==1?25:27))) && contains(q,start,5)) break; }
            if (j==sec->segment_count) continue;
            at=sec->first_segment+j; seeds++;
        } else if (seeds) break;   /* off-network start: nearest segment */
        for (int d=0;d<2 && count<GPS_OPEN_MAX;d++) {
            if (!seed_ok(n,&r->segments[at],d)) continue;
            nodes[count]=walk_branch(&ctx,at,d,0,-1); if (nodes[count].g<=10000.f) open[on++]=count++;
        }
    }
    while (on && cn<GPS_CLOSED_MAX) {
        int oi=0; for (int i=1;i<on;i++) if (nodes[open[i]].f<nodes[open[oi]].f) oi=i;
        int cur=open[oi]; memmove(open+oi,open+oi+1,(size_t)(--on-oi)*sizeof *open);
        Branch b=nodes[cur]; closed[cn++]=cur;
        if (b.goal) { found=cur; break; }
        size_t si=b.last; const RoadSegment *s=&r->segments[si];
        const RoadSector *sector=&r->sectors[owner[si]]; size_t local=si-sector->first_segment;
        if (!(s->flags & (1u<<(mode==0?11:mode==1?25:27)))) continue;
        size_t next[3]; int nd[3], num=0, seq=1;
        for (int j=0;j<2;j++) {
            unsigned ref=s->connection[j]; if (ref>=n->connection_count) continue;
            const GpsRetailConnection *c=&n->connections[ref]; unsigned f=c->flags, type=f&15;
            if (((f>>18)&1u)==(unsigned)b.direction) { if (type==3) seq=0; continue; }
            unsigned t=(f>>(mode==1?4:0))&15; int stop=t==2 || (mode==2 && t==8);
            if (!stop && (t==5 || t==10 || t==7 || (mode==0 && t==8))) continue;
            if (n->conn_blocked && n->conn_blocked[ref]) continue;
            int end=type==3, sid=c->sector[end], index=c->index[end];
            if (sid>=0 && index>=0 && lookup[sid]>=0) {
                const RoadSector *dest=&r->sectors[lookup[sid]];
                if ((size_t)index<dest->segment_count) { next[num]=dest->first_segment+(size_t)index; nd[num++]=b.direction^((f>>23)&1); }
            }
            if (stop) break;
        }
        if (n->seg_blocked && (b.direction?n->seg_blocked[si]:local>0 && n->seg_blocked[si-1])) seq=0;
        size_t connections=(size_t)num;
        if (seq && (b.direction ? local+1<sector->segment_count : local>0)) { next[num]=b.direction?si+1:si-1; nd[num++]=b.direction; }
        float g=b.g+(b.direction || !local ? s->length : r->segments[si-1].length);
        for (int j=0;j<num;j++) {
            Branch v=walk_branch(&ctx,next[j],nd[j],(size_t)j<connections?b.g+transition(r->segments,si,sector->first_segment,b.direction,next[j]):g,cur);
            if (v.g>10000.f) continue;
            int reject=0, replace=-1;
            for (int k=0;k<cn;k++) if (nodes[closed[k]].last==v.last && nodes[closed[k]].direction==v.direction && nodes[closed[k]].g<=v.g) { reject=1; break; }
            for (int k=0;!reject && k<on;k++) if (nodes[open[k]].last==v.last && nodes[open[k]].direction==v.direction) {
                if (nodes[open[k]].g<=v.g) reject=1; else replace=k; break;
            }
            if (reject || (replace<0 && on==GPS_OPEN_MAX) || count==GPS_NODE_MAX) continue;
            nodes[count]=v; if (replace>=0) open[replace]=count++; else open[on++]=count++;
        }
    }
    if (found>=0) {
        size_t total=0; for (int i=found;i>=0;i=nodes[i].parent) total+=(nodes[i].first>nodes[i].last?nodes[i].first-nodes[i].last:nodes[i].last-nodes[i].first)+1;
        out->steps=malloc(total*sizeof *out->steps); out->points=malloc(total*sizeof *out->points);
        if (!out->steps || !out->points) { gps_retail_route_free(out); goto done; }
        out->count=total; out->cost=nodes[found].g;
        for (int i=found;i>=0;i=nodes[i].parent) {
            Branch b=nodes[i]; size_t si=b.last;
            for (;;) {
                const RoadSector *sec=&r->sectors[owner[si]]; const RoadSegment *p=&r->segments[si];
                --total; out->steps[total]=(GpsRetailStep){sec->id,(uint16_t)(si-sec->first_segment),(unsigned char)b.direction};
                out->points[total]=(GpsRetailPoint){p->x,p->y,p->z};
                if (si==b.first) break;
                si=b.direction?si-1:si+1;
            }
        }
        result=1;
    }
done:
    if (closed_count) *closed_count=(size_t)cn;
    free(owner); free(lookup); free(open); free(closed); free(nodes); return result;
}

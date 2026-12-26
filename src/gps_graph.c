#include "gps_graph.h"
#include <dirent.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dir_scan.h"
#include <strings.h>

#define GPS_JOIN_M 5.0f
/* Lane ends: 1,084 of 1,154 have another node within 5 m, 52 more within 10 m (capture start
 * and frame 2460 junctions, docs/parity/GPS-ROUTING.md); 10 m joins those, never 2*GPS_JOIN_M more. */
#define GPS_LANE_END_M 10.0f
static float gap(const GpsGraph *g,int a,int b) {
    float dx=g->roads.xy[2*a]-g->roads.xy[2*b],dy=g->roads.xy[2*a+1]-g->roads.xy[2*b+1],dz=g->z[a]-g->z[b];
    return sqrtf(dx*dx+dy*dy+dz*dz);
}
static int edge(GpsGraph *g,int a,int b) {
    if(a==b)return 1;
    if(g->edges==g->capacity) {
        int cap=g->capacity?g->capacity*2:4096;
        int *to=realloc(g->to,(size_t)cap*sizeof *to);if(!to)return 0;g->to=to;
        int *next=realloc(g->next,(size_t)cap*sizeof *next);if(!next)return 0;g->next=next;g->capacity=cap;
    }
    int i=g->edges++;g->to[i]=b;g->next[i]=g->head[a];g->head[a]=i;return 1;
}
static unsigned hash_cell(int x,int y,int z,unsigned mask) {
    return ((uint32_t)x*73856093u^(uint32_t)y*19349663u^(uint32_t)z*83492791u)&mask;
}
int gps_graph_build(GpsGraph *g) {
    if(!g || g->roads.n<=0 || !g->roads.xy || !g->roads.next || !g->z)return 0;
    int n=g->roads.n;g->head=malloc((size_t)n*sizeof *g->head);
    unsigned size=1;while(size<(unsigned)n*2)size*=2;
    int *bucket=malloc(size*sizeof *bucket),*chain=malloc((size_t)n*sizeof *chain);
    if(!g->head || !bucket || !chain){free(bucket);free(chain);return 0;}
    for(int i=0;i<n;i++)g->head[i]=-1;
    for(unsigned i=0;i<size;i++)bucket[i]=-1;
    /* Lane ends (no successor or no predecessor) dead-end unless something joins them: the start
     * of the capture drive (SPEED2.trace frame 1903) sits on such an end, 2 m from the through road
     * the retail route takes (docs/parity/GPS-ROUTING.md). Geometric junctions are allowed there. */
    unsigned char *lane_end=calloc((size_t)n,1);
    if(!lane_end){free(bucket);free(chain);return 0;}
    for(int i=0;i<n;i++)lane_end[i]|=1;
    for(int i=0;i<n;i++){int j=g->roads.next[i];if(j>=0&&j<n){lane_end[i]&=(unsigned char)~1u;lane_end[j]|=4;}}
    for(int i=0;i<n;i++)lane_end[i]=(unsigned char)((lane_end[i]&1)||!(lane_end[i]&4));
    int ok=1;
    for(int i=0;i<n && ok;i++) {
        int j=g->roads.next[i];
        /* Traffic follows both directions along the ordered lanes. */
        if(j>=0 && j<n)ok=edge(g,i,j)&&edge(g,j,i);
    }
    for(int i=0;i<g->roads.njoin && ok;i++) {
        int a=g->roads.join[i][0],b=g->roads.join[i][1];
        if(a>=0 && a<n && b>=0 && b<n && gap(g,a,b)<=GPS_JOIN_M)ok=edge(g,a,b)&&edge(g,b,a);
    }
    /* Geometric junctions join only close points in all three dimensions. */
    for(int i=0;i<n && ok;i++) {
        int x=(int)floorf(g->roads.xy[2*i]/GPS_JOIN_M),y=(int)floorf(g->roads.xy[2*i+1]/GPS_JOIN_M),z=(int)floorf(g->z[i]/GPS_JOIN_M);
        const int reach=2;   /* two cells: a lane end on either side may join up to GPS_LANE_END_M */
        for(int dx=-reach;dx<=reach && ok;dx++)for(int dy=-reach;dy<=reach && ok;dy++)for(int dz=-1;dz<=1 && ok;dz++) {
            unsigned h=hash_cell(x+dx,y+dy,z+dz,size-1);
            for(int j=bucket[h];j>=0;j=chain[j]) {
                int jx=(int)floorf(g->roads.xy[2*j]/GPS_JOIN_M),jy=(int)floorf(g->roads.xy[2*j+1]/GPS_JOIN_M),jz=(int)floorf(g->z[j]/GPS_JOIN_M);
                float limit=(lane_end[i]||lane_end[j])?GPS_LANE_END_M:GPS_JOIN_M;
                if(jx==x+dx && jy==y+dy && jz==z+dz && gap(g,i,j)<=limit) {
                    /* Authored joins are directional; do not invent reverse links within a file. */
                    if(g->roads.join_known && g->roads.join_known[i] && g->roads.join_known[j] &&
                       (!g->region || g->region[i]==g->region[j]) && !lane_end[i] && !lane_end[j])continue;
                    if(!(edge(g,i,j)&&edge(g,j,i))){ok=0;break;}
                }
            }
        }
        unsigned h=hash_cell(x,y,z,size-1);chain[i]=bucket[h];bucket[h]=i;
    }
    free(bucket);free(chain);free(lane_end);return ok;
}
void gps_graph_free(GpsGraph *g) {
    if(!g)return;
    ai_roads_free(&g->roads);free(g->z);free(g->head);free(g->to);free(g->next);free(g->region);memset(g,0,sizeof *g);
}
int gps_graph_load(GpsGraph *g,const char *root) {
    if(!g || !root)return 0;
    struct dirent **files=NULL;
    int nf=n2_dir_scan(root,&files);
    if(nf<0)return 0;
    int cap=0,loaded=0;
    for(int i=0;i<nf;i++) {
        if(!strncasecmp(files[i]->d_name,"ROUTES",6)) {
            char path[1024];snprintf(path,sizeof path,"%s/%s/RoutesFreeRoam.bin",root,files[i]->d_name);
            long len=0;unsigned char *data=n2_read_file(path,&len);
            if(data){
                int old=g->roads.n;
                if(ai_roads_append_3d(&g->roads,data,len,&cap,&g->z)>0) {
                    int *regions=realloc(g->region,(size_t)g->roads.n*sizeof *regions);
                    if(!regions){free(data);for(int j=i;j<nf;j++)free(files[j]);free(files);gps_graph_free(g);return 0;}
                    g->region=regions;for(int j=old;j<g->roads.n;j++)g->region[j]=loaded;
                    loaded++;
                }
                free(data);
            }
        }
        free(files[i]);
    }
    free(files);
    if(!loaded || !gps_graph_build(g)){gps_graph_free(g);return 0;}
    printf("GPS free-roam graph: %d nodes, %d directed edges, %d files\n",g->roads.n,g->edges,loaded);return g->roads.n;
}
int gps_graph_nearest(const GpsGraph *g,float x,float y,float z,int use_z,float *distance) {
    if(!g || !g->z)return -1;
    float best=INFINITY;int found=-1;
    for(int i=0;i<g->roads.n;i++) {
        float dx=x-g->roads.xy[2*i],dy=y-g->roads.xy[2*i+1],dz=use_z?z-g->z[i]:0,d=dx*dx+dy*dy+dz*dz;
        if(d<best){best=d;found=i;}
    }
    if(distance)*distance=sqrtf(best);
    return found;
}
int gps_graph_nearest_layer(const GpsGraph *g,float x,float y,float z,float max_height,float *distance) {
    if(!g || !g->z || max_height<0)return -1;
    float best=INFINITY;int found=-1;
    for(int i=0;i<g->roads.n;i++) {
        float dz=z-g->z[i];if(fabsf(dz)>max_height)continue;
        float dx=x-g->roads.xy[2*i],dy=y-g->roads.xy[2*i+1],d=dx*dx+dy*dy+dz*dz;
        if(d<best){best=d;found=i;}
    }
    if(distance)*distance=sqrtf(best);
    return found;
}
typedef struct {int node;float cost;} Entry;
static int gps_graph_search(const GpsGraph *g,const CareerRoads *roads,int start,int goal,int *path,int capacity,float *distance) {
    if(!g || !g->head || !path || start<0 || goal<0 || start>=g->roads.n || goal>=g->roads.n || capacity<=0)return 0;
    int n=g->roads.n,*prev=malloc((size_t)n*sizeof *prev),*heap_pos=malloc((size_t)n*sizeof *heap_pos);
    float *dist=malloc((size_t)n*sizeof *dist);Entry *heap=malloc((size_t)n*sizeof *heap);
    if(!prev || !heap_pos || !dist || !heap){free(prev);free(heap_pos);free(dist);free(heap);return 0;}
    for(int i=0;i<n;i++){dist[i]=INFINITY;prev[i]=-1;heap_pos[i]=-1;}
    int count=1;heap[0]=(Entry){start,0};heap_pos[start]=0;dist[start]=0;
    while(count) {
        int u=heap[0].node;heap_pos[u]=-2;count--;
        if(count){heap[0]=heap[count];heap_pos[heap[0].node]=0;int k=0;for(;;){int l=2*k+1,r=l+1,b=k;if(l<count && heap[l].cost<heap[b].cost)b=l;if(r<count && heap[r].cost<heap[b].cost)b=r;if(b==k)break;Entry t=heap[k];heap[k]=heap[b];heap[b]=t;heap_pos[heap[k].node]=k;heap_pos[heap[b].node]=b;k=b;}}
        if(u==goal)break;
        for(int e=g->head[u];e>=0;e=g->next[e]) {
            int v=g->to[e];if(heap_pos[v]==-2)continue;
            if(roads && career_roads_cross(roads,g->roads.xy+2*u,g->roads.xy+2*v))continue;
            float d=dist[u]+gap(g,u,v);
            if(d>=dist[v])continue;
            dist[v]=d;prev[v]=u;int k=heap_pos[v];if(k<0){k=count++;heap_pos[v]=k;}heap[k]=(Entry){v,d};
            while(k>0){int p=(k-1)/2;if(heap[p].cost<=heap[k].cost)break;Entry t=heap[k];heap[k]=heap[p];heap[p]=t;heap_pos[heap[k].node]=k;heap_pos[heap[p].node]=p;k=p;}
        }
    }
    int length=0;if(isfinite(dist[goal])){for(int at=goal;at>=0;at=prev[at]){if(length>=capacity){length=0;break;}path[length++]=at;if(at==start)break;}if(length && path[length-1]!=start)length=0;}
    for(int i=0;i<length/2;i++){int t=path[i];path[i]=path[length-1-i];path[length-1-i]=t;}
    if(distance)*distance=length?dist[goal]:0;
    free(prev);free(heap_pos);free(dist);free(heap);return length;
}

int gps_graph_route_closed(const GpsGraph *g,const CareerRoads *roads,int start,int goal,int *path,int capacity,float *distance) {
    int n=gps_graph_search(g,roads,start,goal,path,capacity,distance);
    return n || !roads ? n : gps_graph_search(g,NULL,start,goal,path,capacity,distance);
}
int gps_graph_route(const GpsGraph *g,int start,int goal,int *path,int capacity,float *distance) {
    return gps_graph_search(g,NULL,start,goal,path,capacity,distance);
}

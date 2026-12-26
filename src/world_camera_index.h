/* Private camera broad phase; included after the shared triangle helpers.
   Owned by the resident grid, built before activation, never owns geometry. */
#ifndef N2_WORLD_CAMERA_INDEX_H
#define N2_WORLD_CAMERA_INDEX_H

struct WCameraIndex {
    const float (*bounds)[4]; /* the resident's immutable caller bounds */
    int *start,*list,*large,nlarge,*candidates;
    unsigned *stamp,tick;
    WTriIndex **tri;          /* extra buckets; ground buckets are reused */
};

static void wci_free(WGroundGrid *g) {
    WCameraIndex *c=g->camera;if(!c)return;
    for(int i=0;c->tri && i<g->mesh_count;i++)for(int pass=0;pass<2;pass++) {
        WTriIndex *t=c->tri[2*(size_t)i+pass];
        if(t){free(t->start);free(t->list);free(t);}
    }
    free(c->tri);free(c->start);free(c->list);free(c->large);
    free(c->candidates);free(c->stamp);free(c);g->camera=NULL;
}
static int wci_solid(const N2Mesh *m) {
    return m->cat!=N2_SKY && m->cat!=N2_GLOW && !n2_world_effect_only(m);
}
static void wci_cells(const WGroundGrid *g,const float b[4],int cell[4]) {
    for(int k=0;k<4;k++)cell[k]=wg_tri_cell(b[k],k&1?g->y0:g->x0,1.0f/GCELL,k&1?g->gh:g->gw);
}
static void wci_build(WGroundGrid *g,const N2Scene *s,const float (*bounds)[4]) {
    const size_t count=(size_t)s->count,cells=(size_t)g->gw*g->gh;
    WCameraIndex *c=g->camera=calloc(1,sizeof *c);int *cursor=NULL;
    if(!c)return;
    c->bounds=bounds;c->start=calloc(cells+1,sizeof *c->start);
    c->large=malloc(count*sizeof *c->large);c->candidates=malloc(count*sizeof *c->candidates);
    c->stamp=calloc(count,sizeof *c->stamp);c->tri=calloc(2*count,sizeof *c->tri);
    if(!c->start || !c->large || !c->candidates || !c->stamp || !c->tri)goto fail;
    int refs=0;
    for(int i=0;i<s->count;i++) {
        const N2Mesh *m=s->meshes+i;if(!wci_solid(m))continue;
        const float *b=bounds[i];
        if(!isfinite(b[0]) || !isfinite(b[1]) || !isfinite(b[2]) || !isfinite(b[3]) ||
           b[0]>b[2] || b[1]>b[3])goto fail;
        int cell[4];wci_cells(g,b,cell);
        size_t span=(size_t)(cell[2]-cell[0]+1)*(cell[3]-cell[1]+1);
        if(span>64)c->large[c->nlarge++]=i;
        else {
            if(span>(size_t)(INT_MAX-refs))goto fail;
            refs+=(int)span;
            for(int y=cell[1];y<=cell[3];y++)for(int x=cell[0];x<=cell[2];x++)
                c->start[(size_t)y*g->gw+x+1]++;
        }
        /* Small meshes scan cheaply. Moving props must never use frozen
           triangle bounds. 512 is an implementation cost/memory choice. */
        if(m->prop_id)continue;
        for(int pass=0;pass<2;pass++) {
            const float *verts=pass?m->wall_verts:m->verts;
            const uint16_t *idx=pass?m->wall_idx:m->idx;
            int nidx=pass?m->wall_nidx:m->nidx;
            if(nidx/3<512 || (!pass && g->tri && g->tri[i].list))continue;
            WTriIndex *t=c->tri[2*(size_t)i+pass]=malloc(sizeof *t);
            if(t)wg_tri_index_build(t,verts,idx,nidx);
        }
    }
    for(size_t k=0;k<cells;k++)c->start[k+1]+=c->start[k];
    c->list=malloc((size_t)(refs?refs:1)*sizeof *c->list);cursor=malloc(cells*sizeof *cursor);
    if(!c->list || !cursor)goto fail;
    memcpy(cursor,c->start,cells*sizeof *cursor);
    for(int i=0;i<s->count;i++) {
        if(!wci_solid(s->meshes+i))continue;
        int cell[4];wci_cells(g,bounds[i],cell);
        if((size_t)(cell[2]-cell[0]+1)*(cell[3]-cell[1]+1)>64)continue;
        for(int y=cell[1];y<=cell[3];y++)for(int x=cell[0];x<=cell[2];x++)
            c->list[cursor[(size_t)y*g->gw+x]++]=i;
    }
    free(cursor);return;
fail:
    free(cursor);wci_free(g); /* Any failure retains the original full scan. */
}
static int wci_candidates(const WGroundGrid *g,const float q[4],const int **out) {
    WCameraIndex *c=g->camera;int cell[4];wci_cells(g,q,cell);
    if((size_t)(cell[2]-cell[0]+1)*(cell[3]-cell[1]+1)>64)return -1;
    if(++c->tick==0){memset(c->stamp,0,(size_t)g->mesh_count*sizeof *c->stamp);c->tick=1;}
    int n=0;
    for(int i=0;i<c->nlarge;i++) {
        int mesh=c->large[i];c->stamp[mesh]=c->tick;c->candidates[n++]=mesh;
    }
    for(int y=cell[1];y<=cell[3];y++)for(int x=cell[0];x<=cell[2];x++) {
        size_t k=(size_t)y*g->gw+x;
        for(int i=c->start[k];i<c->start[k+1];i++) {
            int mesh=c->list[i];if(c->stamp[mesh]==c->tick)continue;
            c->stamp[mesh]=c->tick;c->candidates[n++]=mesh;
        }
    }
    if(n>g->mesh_count/2)return -1;
    wg_int_sort(c->candidates,n);*out=c->candidates;return n;
}
static int wci_triangles(const WGroundGrid *g,const N2Mesh *m,int mesh,int pass,
                         const float q[4],const int **out) {
    if(!g || m->prop_id)return -1;
    const WTriIndex *ix=!pass && g->tri && g->tri[mesh].list?&g->tri[mesh]:
        g->camera->tri[2*(size_t)mesh+pass];
    return wg_tri_span_ix(ix,pass?m->wall_verts:m->verts,pass?m->wall_idx:m->idx,
                            pass?m->wall_nidx:m->nidx,q[0],q[1],q[2],q[3],out);
}
#endif

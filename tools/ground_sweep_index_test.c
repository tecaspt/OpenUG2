/* Compare complete sweep outputs and work against the same code without a grid. */
#include <assert.h>
#include <time.h>
static unsigned long visits;
#define WORLD_GROUND_TRI_VISIT() (++visits)
#include "../src/world.c"
PhysPropImpactHook g_phys_prop_impact_hook;
PhysWallBuriedHook g_phys_wall_buried_hook;

static unsigned seed=913;
static float rnd(void) {
    seed=1664525u*seed+1013904223u;
    return (seed>>8)/16777216.0f;
}
typedef struct { float from[3],to[3],fraction,road_z; int road; WGroundHit hit; } Query;

static void check(N2Scene *s,const char *label,int queries,int require_reduction) {
    float (*bounds)[4]=malloc((size_t)s->count*sizeof *bounds);
    Query *q=calloc((size_t)queries,sizeof *q);
    assert(bounds && q);
    for(int mi=0;mi<s->count;mi++) {
        N2Mesh *m=s->meshes+mi;float *b=bounds[mi];
        b[0]=b[1]=INFINITY;b[2]=b[3]=-INFINITY;
        for(int i=0;i<m->nidx;i++) {
            const float *v=m->verts+5*m->idx[i];
            b[0]=fminf(b[0],v[0]);b[1]=fminf(b[1],v[1]);
            b[2]=fmaxf(b[2],v[0]);b[3]=fmaxf(b[3],v[1]);
        }
    }
    WGroundGrid grid={0};assert(world_ground_grid_build(&grid,s,(const float (*)[4])bounds));
    for(int k=0;k<queries;k++) {
        const N2Mesh *m=s->meshes+k%s->count;
        int t=3*(k%(m->nidx/3));
        const float *a=m->verts+5*m->idx[t],*b=m->verts+5*m->idx[t+1],*c=m->verts+5*m->idx[t+2];
        for(int j=0;j<3;j++)q[k].from[j]=q[k].to[j]=(a[j]+b[j]+c[j])/3;
        q[k].from[2]+=4;q[k].to[2]-=4;
        if(k%4==0) { /* boundary, no-hit and multi-bucket oblique casts */
            q[k].from[0]=a[0];q[k].from[1]=a[1];
            q[k].to[0]+=rnd()*8-4;q[k].to[1]+=rnd()*8-4;
        }
        if(k%11==0)q[k].to[2]=q[k].from[2]+2;
        if(k%97==0) { /* deliberately wide span: full-scan fallback */
            q[k].from[0]=bounds[k%s->count][0]-2;
            q[k].to[0]=bounds[k%s->count][2]+2;
        }
    }
    WTriIndex *tri=grid.tri;grid.tri=NULL;
    world_ground_grid_activate(&grid);visits=0;clock_t start=clock();
    for(int k=0;k<queries;k++)q[k].fraction=world_ground_sweep(s,q[k].from,q[k].to,&q[k].hit);
    double before=1000.0*(clock()-start)/CLOCKS_PER_SEC;
    unsigned long full=visits;
    for(int k=0;k<queries;k++)q[k].road=wg_marker_road(s,q[k].from[0],q[k].from[1],q[k].from[2],&q[k].road_z);
    grid.tri=tri;visits=0;start=clock();
    for(int k=0;k<queries;k++) {
        WGroundHit hit;float f=world_ground_sweep(s,q[k].from,q[k].to,&hit);
        assert(f==q[k].fraction && !memcmp(&hit,&q[k].hit,sizeof hit));
    }
    double after=1000.0*(clock()-start)/CLOCKS_PER_SEC;
    for(int k=0;k<queries;k++) {
        float z=0;int road=wg_marker_road(s,q[k].from[0],q[k].from[1],q[k].from[2],&z);
        assert(road==q[k].road && z==q[k].road_z);
    }
    printf("%s: %d sweeps; triangles %lu -> %lu; CPU %.3f -> %.3f ms; identical outputs\n",
           label,queries,full,visits,before,after);fflush(stdout);
    if(require_reduction && visits>=full/4) {
        fputs("ground_sweep_index_test: FAIL (triangle work not reduced)\n",stderr);exit(1);
    }
    world_ground_grid_free(&grid);free(bounds);free(q);
}
static void local_data(const char *root) {
    if(!root || !*root){puts("local ground geometry: SKIP (set DATA)");return;}
    const char *names[]={"STREAML4RA","STREAML4RB","STREAML4RC"};
    for(unsigned r=0;r<sizeof names/sizeof *names;r++) {
        char path[1024];long len=0;
        snprintf(path,sizeof path,"%s/TRACKS/%s.BUN",root,names[r]);
        unsigned char *data=n2_read_file(path,&len);
        if(!data){printf("%s: SKIP (bundle unavailable)\n",names[r]);continue;}
        N2Scene scene={0};n2_load_scene(data,len,&scene,NULL,0);free(data);
        N2Mesh selected[16];int count=0;
        for(int i=0;i<scene.count;i++) {
            N2Mesh *m=scene.meshes+i;
            if((m->cat!=N2_ROAD && m->cat!=N2_TERRAIN) || m->nidx<3*WG_TRI_INDEX_MIN)continue;
            int at;
            if(count<16)at=count++;
            else { at=15;if(selected[at].nidx>=m->nidx)continue; }
            selected[at]=*m;
            while(at>0 && selected[at].nidx>selected[at-1].nidx) {
                N2Mesh swap=selected[at];selected[at]=selected[at-1];selected[--at]=swap;
            }
        }
        if(count) { N2Scene subset={selected,count,count};check(&subset,names[r],1600,0); }
        else printf("%s: SKIP (no large ground meshes)\n",names[r]);
        n2_free_scene(&scene);
    }
}
int main(int argc,char **argv) {
    enum { N=2000 };
    N2Mesh m={0};m.cat=N2_ROAD;m.nidx=m.nverts=3*N;
    m.verts=calloc((size_t)N*15,sizeof *m.verts);m.idx=malloc((size_t)N*3*sizeof *m.idx);
    assert(m.verts && m.idx);
    for(int i=0;i<N;i++)for(int k=0;k<3;k++) {
        int v=3*i+k;m.idx[v]=(uint16_t)v;
        m.verts[5*v]=5000+(i%40)*4+(k==1?3:0);
        m.verts[5*v+1]=-3000+(i/40)*4+(k==2?3:0);
        m.verts[5*v+2]=(i%7)*.2f+(k==1?.1f:0);
    }
    /* Equal triangles retain the first triangle's attribution. */
    for(int i=10;i<N;i+=10)memcpy(m.verts+i*15,m.verts+(i-1)*15,15*sizeof(float));
    N2Scene s={&m,1,1};check(&s,"synthetic",10000,1);
    m.cat=N2_TERRAIN;check(&s,"terrain",1000,1);
    m.ground_disabled=1;check(&s,"disabled",100,0);m.ground_disabled=0;
    /* Stale vertex/index storage must fall back, and disabled ground stays disabled. */
    WTriIndex ix;wg_tri_index_build(&ix,m.verts,m.idx,m.nidx);WGroundGrid grid={0};grid.tri=&ix;grid.mesh_count=1;
    world_ground_grid_activate(&grid);const int *out=NULL;N2Mesh stale=m;stale.nidx-=3;
    assert(wg_tri_cands(0,&stale,5001,-2999,&out)==-1);
    assert(wg_tri_cands(0,&m,NAN,0,&out)==-1);
    assert(wg_tri_span(0,&stale,5000,-3000,5008,-2992,&out)==-1);
    assert(wg_tri_span(-1,&m,5000,-3000,5008,-2992,&out)==-1);
    free(ix.start);free(ix.list);world_ground_grid_activate(NULL);
    free(m.verts);free(m.idx);
    local_data(argc>1?argv[1]:NULL);
    puts("ground_sweep_index_test: PASS");return 0;
}

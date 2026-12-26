/* Conservative camera search: exact fraction/eye data and work counters. */
#include <assert.h>
#include <time.h>
static unsigned long mesh_visits,tri_visits;
#define WORLD_CAMERA_MESH_VISIT() (++mesh_visits)
#define WORLD_CAMERA_TRI_VISIT() (++tri_visits)
#include "../src/world.c"
PhysPropImpactHook g_phys_prop_impact_hook;
PhysWallBuriedHook g_phys_wall_buried_hook;
typedef struct { float anchor[3],eye[3],result[3],fraction,radius; } Query;

static void same_clip(const N2Scene *s,const float (*bounds)[4],WGroundGrid *grid,float x) {
    float anchor[]={x+3,0,8},a[]={x-3,0,8},b[3];memcpy(b,a,sizeof a);
    world_ground_grid_activate(NULL);float fa=world_camera_clip(s,bounds,anchor,a,.55f);
    world_ground_grid_activate(grid);float fb=world_camera_clip(s,bounds,anchor,b,.55f);
    assert(fa<1 && fa==fb && !memcmp(a,b,sizeof a));
}
static void ownership(N2Scene *s,float (*bounds)[4],WGroundGrid *grid) {
    assert(grid->camera);
    N2Mesh *m=s->meshes+1;uint64_t prop=m->prop_id;m->prop_id=1;
    for(int i=0;i<m->nverts;i++)m->verts[i*5]+=1;
    same_clip(s,(const float (*)[4])bounds,grid,40);
    for(int i=0;i<m->nverts;i++)m->verts[i*5]-=1;
    m->prop_id=prop;
    uint16_t *old=m->idx,*fresh=malloc((size_t)m->nidx*sizeof *fresh);assert(fresh);
    memcpy(fresh,old,(size_t)m->nidx*sizeof *fresh);m->idx=fresh;
    const int *out=NULL;float q[]={37,-1,43,1};
    assert(wci_triangles(grid,m,1,0,q,&out)==-1);
    same_clip(s,(const float (*)[4])bounds,grid,40);m->idx=old;free(fresh);
    N2Mesh saved=s->meshes[2];m=s->meshes+2;
    m->cat=N2_COLLISION;m->wall_policy=2;m->wall_verts=m->verts;m->wall_idx=m->idx;
    m->wall_nidx=m->nidx;m->wall_nverts=m->nverts;
    same_clip(s,(const float (*)[4])bounds,grid,80);
    m->wall_policy=1;float anchor[]={83,0,8},eye[]={77,0,8};
    assert(world_camera_clip(s,(const float (*)[4])bounds,anchor,eye,.55f)==1);
    *m=saved;
    grid->camera->tick=UINT_MAX;wci_candidates(grid,q,&out);assert(grid->camera->tick==1);
    float (*copy)[4]=malloc((size_t)s->count*sizeof *copy);assert(copy);
    memcpy(copy,bounds,(size_t)s->count*sizeof *copy);
    same_clip(s,(const float (*)[4])copy,grid,40); /* foreign bounds fall back */
    WGroundGrid other={0};assert(world_ground_grid_build(&other,s,(const float (*)[4])bounds));
    assert(g_active_grid==grid);world_ground_grid_free(&other);assert(g_active_grid==grid);
    copy[s->count-1][0]=NAN;
    assert(world_ground_grid_build(&other,s,(const float (*)[4])copy));
    assert(!other.camera && g_active_grid==grid); /* failed optional index is detached */
    same_clip(s,(const float (*)[4])copy,&other,40);world_ground_grid_free(&other);
    world_ground_grid_activate(grid);same_clip(s,(const float (*)[4])bounds,grid,40);free(copy);
    puts("camera ownership: moving props, changed storage, compiled/removed walls, stamp wrap, foreign bounds, detached build/free and fallback PASS");
}
static size_t index_bytes(const WGroundGrid *g) {
    const WCameraIndex *c=g->camera;if(!c)return 0;
    size_t cells=(size_t)g->gw*g->gh;
    size_t bytes=sizeof *c+(cells+1+(size_t)c->start[cells])*sizeof(int)+
        (size_t)g->mesh_count*(2*sizeof(int)+sizeof(unsigned)+2*sizeof(WTriIndex *));
    for(int i=0;i<g->mesh_count;i++)for(int p=0;p<2;p++) {
        WTriIndex *t=c->tri[2*(size_t)i+p];if(!t)continue;
        bytes+=sizeof *t;
        if(t->start)bytes+=((size_t)t->nx*t->ny+1)*sizeof(int);
        if(t->list)bytes+=(size_t)t->start[t->nx*t->ny]*sizeof(int);
    }
    return bytes;
}

static void check(N2Scene *s,const char *label,int count,int require_reduction) {
    float (*bounds)[4]=malloc((size_t)s->count*sizeof *bounds);
    Query *q=calloc((size_t)count,sizeof *q);assert(bounds && q);
    for(int mi=0;mi<s->count;mi++) {
        N2Mesh *m=s->meshes+mi;float *b=bounds[mi];b[0]=b[1]=INFINITY;b[2]=b[3]=-INFINITY;
        for(int i=0;i<m->nidx;i++) {
            const float *v=m->verts+5*m->idx[i];
            b[0]=fminf(b[0],v[0]);b[1]=fminf(b[1],v[1]);
            b[2]=fmaxf(b[2],v[0]);b[3]=fmaxf(b[3],v[1]);
        }
    }
    WGroundGrid grid={0};assert(world_ground_grid_build(&grid,s,(const float (*)[4])bounds));
    for(int k=0;k<count;k++) {
        const N2Mesh *m=s->meshes+((unsigned)k*7919u)%(unsigned)s->count;
        int t=3*((unsigned)k*13u%(unsigned)(m->nidx/3));
        const float *a=m->verts+5*m->idx[t],*b=m->verts+5*m->idx[t+1],*c=m->verts+5*m->idx[t+2];
        float u[3],v[3],n[3];
        for(int j=0;j<3;j++){u[j]=b[j]-a[j];v[j]=c[j]-a[j];}
        n[0]=u[1]*v[2]-u[2]*v[1];n[1]=u[2]*v[0]-u[0]*v[2];n[2]=u[0]*v[1]-u[1]*v[0];
        float length=sqrtf(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
        if(length<1e-9f){n[0]=1;n[1]=n[2]=0;length=1;}
        for(int j=0;j<3;j++) {
            float center=(a[j]+b[j]+c[j])/3;
            q[k].anchor[j]=center+3*n[j]/length;q[k].eye[j]=center-3*n[j]/length;
        }
        q[k].radius=k%3==0?.05f:.55f;
        if(k%7==0)q[k].eye[1]+=8; /* oblique multi-cell casts */
        if(k%13==0)memcpy(q[k].anchor,a,3*sizeof(float)); /* starts on a face */
        if(k%97==0){q[k].anchor[0]=bounds[k%s->count][0]-200;q[k].eye[0]+=200;}
    }
    world_ground_grid_activate(NULL);mesh_visits=tri_visits=0;clock_t start=clock();
    for(int k=0;k<count;k++) {
        memcpy(q[k].result,q[k].eye,sizeof q[k].eye);
        q[k].fraction=world_camera_clip(s,(const float (*)[4])bounds,q[k].anchor,q[k].result,q[k].radius);
    }
    double before=1000.0*(clock()-start)/CLOCKS_PER_SEC;
    unsigned long full_mesh=mesh_visits,full_tri=tri_visits;
    world_ground_grid_activate(&grid);mesh_visits=tri_visits=0;start=clock();
    for(int k=0;k<count;k++) {
        float eye[3];memcpy(eye,q[k].eye,sizeof eye);
        float f=world_camera_clip(s,(const float (*)[4])bounds,q[k].anchor,eye,q[k].radius);
        assert(f==q[k].fraction && !memcmp(eye,q[k].result,sizeof eye));
    }
    double after=1000.0*(clock()-start)/CLOCKS_PER_SEC;
    printf("%s: %d clips; meshes %lu -> %lu; triangles %lu -> %lu; CPU %.3f -> %.3f ms; identical eye/fraction\n",
           label,count,full_mesh,mesh_visits,full_tri,tri_visits,before,after);fflush(stdout);
    printf("%s: camera index %zu bytes for %d meshes\n",label,index_bytes(&grid),s->count);
    if(require_reduction && (mesh_visits>=full_mesh/4 || tri_visits>=full_tri/4)) {
        fputs("camera_index_test: FAIL (camera work not reduced)\n",stderr);exit(1);
    }
    if(require_reduction)ownership(s,bounds,&grid);
    world_ground_grid_free(&grid);free(bounds);free(q);
}
static void local_data(const char *root) {
    const char *names[]={"STREAML4RA","STREAML4RB","STREAML4RC"};
    for(unsigned r=0;r<sizeof names/sizeof *names;r++) {
        char path[1024];long len=0;snprintf(path,sizeof path,"%s/TRACKS/%s.BUN",root,names[r]);
        unsigned char *data=n2_read_file(path,&len);
        if(!data){printf("%s: SKIP (bundle unavailable)\n",names[r]);continue;}
        N2Scene scene={0};n2_load_scene(data,len,&scene,NULL,0);free(data);
        if(scene.count)check(&scene,names[r],1600,0);
        else printf("%s: SKIP (no camera meshes)\n",names[r]);
        n2_free_scene(&scene);
    }
}
int main(int argc,char **argv) {
    enum { M=128,NX=32,NY=16,T=NX*NY*2 };
    N2Scene s={0};s.meshes=calloc(M+1,sizeof *s.meshes);s.count=s.cap=M+1;assert(s.meshes);
    float floor[]={-10,-50,-2,0,0, M*40+10,-50,-2,0,0,M*40+10,50,-2,0,0,-10,50,-2,0,0};
    uint16_t fi[]={0,1,2,0,2,3};
    s.meshes[0]=(N2Mesh){.verts=malloc(sizeof floor),.idx=malloc(sizeof fi),.nverts=4,.nidx=6,.cat=N2_ROAD};
    assert(s.meshes[0].verts && s.meshes[0].idx);
    memcpy(s.meshes[0].verts,floor,sizeof floor);memcpy(s.meshes[0].idx,fi,sizeof fi);
    for(int mi=1;mi<=M;mi++) {
        N2Mesh *m=s.meshes+mi;m->cat=N2_OTHER;m->scen=N2_SC_BUILDING;m->nidx=m->nverts=T*3;
        m->verts=calloc((size_t)T*15,sizeof *m->verts);m->idx=malloc((size_t)T*3*sizeof *m->idx);assert(m->verts && m->idx);
        for(int t=0;t<T;t++)for(int k=0;k<3;k++) {
            int v=3*t+k;float y=(t/2)%NX*2-32,z=(t/2)/NX;
            m->idx[v]=(uint16_t)v;m->verts[5*v]=mi*40;
            m->verts[5*v+1]=y+(t%2?(k!=2?2:0):(k==1?2:0));
            m->verts[5*v+2]=z+(t%2?(k?1:0):(k==2?1:0));
        }
    }
    check(&s,"synthetic",2000,1);n2_free_scene(&s);
    if(argc>1)local_data(argv[1]);else puts("local camera geometry: SKIP (set DATA)");
    puts("camera_index_test: PASS");return 0;
}

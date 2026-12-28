/* Compare indexed point queries with the original ordered scan. */
#include <assert.h>
#include "../src/world.c"
PhysPropImpactHook g_phys_prop_impact_hook;
PhysWallBuriedHook g_phys_wall_buried_hook;

static unsigned seed = 937;
static float rnd(void) { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0f; }
static void same_hit(const WGroundHit *a, const WGroundHit *b) {
    assert(a->mesh == b->mesh && a->tri == b->tri && a->cat == b->cat);
    if (a->cat) {
        assert(fabsf(a->z-b->z) < 1e-5f);
        for (int i=0;i<3;i++) assert(fabsf(a->normal[i]-b->normal[i]) < 1e-5f);
    }
}

/* Compare the complete outer grid, including mesh selection, with a scan. */
static void same_support(N2Scene *scene, WGroundGrid *grid, float x, float y,
                         float z, int expected, int mesh) {
    WGroundHit scanned={0}, indexed={0}, scan_near={0}, index_near={0};
    int scan_reason=-1, index_reason=-1;
    world_ground_grid_activate(NULL);
    int a=world_wheel_support(scene,x,y,z,1,1,&scanned,&scan_near,&scan_reason);
    world_ground_grid_activate(grid);
    int b=world_wheel_support(scene,x,y,z,1,1,&indexed,&index_near,&index_reason);
    assert(a==expected && a==b && scan_reason==index_reason);
    same_hit(&scanned,&indexed);
    same_hit(&scan_near,&index_near);
    if (expected) assert(indexed.mesh==mesh);
    WGroundHit ground_scan={0}, ground_index={0};
    world_ground_grid_activate(NULL);
    a=world_ground_hit(scene,x,y,z,&ground_scan);
    world_ground_grid_activate(grid);
    b=world_ground_hit(scene,x,y,z,&ground_index);
    assert(a==b);
    same_hit(&ground_scan,&ground_index);
}

static void outer_grid_test(void) {
    uint16_t indices[3]={0,1,2};
    float lower[15]={0,0,0,0,0, 63.9f,0,0,0,0, 63.9f,20,0,0,0};
    float upper[15]; memcpy(upper,lower,sizeof upper);
    for (int i=0;i<3;i++) upper[i*5+2]=8;
    N2Mesh meshes[3]={{0}};
    for (int i=0;i<2;i++) {
        meshes[i].cat=N2_ROAD; meshes[i].verts=i?upper:lower;
        meshes[i].nverts=3; meshes[i].idx=indices; meshes[i].nidx=3;
    }
    /* A distant empty terrain mesh anchors an actual 64 m cell boundary. */
    meshes[2].cat=N2_TERRAIN;
    float bounds[3][4]={{0,0,63.9f,20},{0,0,63.9f,20},{-64,-64,-64,-64}};
    N2Scene scene={meshes,3,3}; WGroundGrid grid={0};
    assert(world_ground_grid_build(&grid,&scene,(const float (*)[4])bounds));
    assert(grid.x0==-64 && grid.y0==-64);
    /* Collision and camera queries retain the original raw cells and bounds. */
    assert(grid.gw==2 && grid.gh==2 && grid.support_start);
    const int raw_start[]={0,1,1,1,3}, raw_list[]={2,0,1};
    assert(!memcmp(grid.start,raw_start,sizeof raw_start));
    assert(!memcmp(grid.list,raw_list,sizeof raw_list));
    for (int i=0;i<2;i++)
        assert(!memcmp(grid.bounds[i],bounds[i],sizeof bounds[i]));
    same_support(&scene,&grid,63.875f,10,0,WSURF_ROAD,0);
    same_support(&scene,&grid,64.03125f,10,0,WSURF_ROAD,0);
    same_support(&scene,&grid,64.03125f,10,8,WSURF_ROAD,1);
    same_support(&scene,&grid,64.03125f,10,4,WSURF_NONE,-1);
    same_support(&scene,&grid,64.8f,10,0,WSURF_NONE,-1);
    float z=-1;
    assert(wg_marker_road(&scene,64.03125f,10,8,&z) && z==8);
    /* A strict subset shares a base pointer but omits the upper deck. */
    N2Scene subset={meshes,1,1};
    same_support(&subset,&grid,64.03125f,10,8,WSURF_NONE,-1);
    /* Allocation or range refusal leaves the optional index absent. */
    int *saved=grid.support_start; grid.support_start=NULL;
    same_support(&scene,&grid,64.03125f,10,0,WSURF_ROAD,0);
    grid.support_start=saved;
    world_ground_grid_free(&grid);

    /* Make x=64 an internal seam. The raw collision cell has no road. */
    bounds[2][0]=bounds[2][2]=128; bounds[2][1]=bounds[2][3]=0;
    assert(world_ground_grid_build(&grid,&scene,(const float (*)[4])bounds));
    assert(grid.gw==3 && grid.start[1]==grid.start[2] && grid.support_start);
    same_support(&scene,&grid,64.03125f,10,0,WSURF_ROAD,0);
    same_support(&scene,&grid,64.03125f,10,8,WSURF_ROAD,1);
    world_ground_grid_free(&grid);

    /* The same seam across Y, with the upper deck absent. */
    bounds[2][0]=bounds[2][2]=0; bounds[2][1]=bounds[2][3]=128;
    for (int j=0;j<3;j++) {
        float tmp=lower[j*5]; lower[j*5]=lower[j*5+1]; lower[j*5+1]=tmp;
        tmp=upper[j*5]; upper[j*5]=upper[j*5+1]; upper[j*5+1]=tmp;
    }
    meshes[1].cat=N2_OTHER;
    bounds[0][2]=20; bounds[0][3]=63.9f;
    assert(world_ground_grid_build(&grid,&scene,(const float (*)[4])bounds));
    same_support(&scene,&grid,10,64.03125f,0,WSURF_ROAD,0);
    same_support(&scene,&grid,10,64.03125f,8,WSURF_NONE,-1);
    world_ground_grid_free(&grid);

    /* No anchor: both the original overall edge and the padded edge matter. */
    scene.count=1;
    assert(world_ground_grid_build(&grid,&scene,(const float (*)[4])bounds));
    same_support(&scene,&grid,10,64.03125f,0,WSURF_ROAD,0);
    same_support(&scene,&grid,0,-.2f,0,WSURF_ROAD,0);
    world_ground_grid_free(&grid);

    /* More candidates than the point-query scratch scene must scan all meshes. */
    enum { MANY=513 };
    N2Mesh *dense=calloc(MANY,sizeof *dense);
    float (*dense_bounds)[4]=calloc(MANY,sizeof *dense_bounds);
    assert(dense && dense_bounds);
    for (int i=0;i<MANY;i++) {
        dense[i]=meshes[0];
        dense[i].verts=i==MANY-1?lower:upper;
        memcpy(dense_bounds[i],bounds[0],sizeof dense_bounds[i]);
    }
    scene=(N2Scene){dense,MANY,MANY};
    assert(world_ground_grid_build(&grid,&scene,(const float (*)[4])dense_bounds));
    same_support(&scene,&grid,5,20,0,WSURF_ROAD,MANY-1);
    world_ground_grid_free(&grid);
    free(dense_bounds); free(dense);
    world_ground_grid_activate(NULL);
}

static void outer_grid_wide_triangle_test(void) {
    float upper[15]={-8192,63,1,0,0, 63.75f,63,1,0,0,
                     63.75f,63.99609375f,1,0,0};
    float lower[15]={-8192,0,0,0,0, -8192,128,0,0,0,
                     8192,64,0,0,0};
    uint16_t upper_idx[32*3]={0,1,2}, lower_idx[3]={0,1,2};
    N2Mesh meshes[2]={{0}};
    meshes[0].cat=N2_ROAD; meshes[0].verts=upper;
    meshes[0].nverts=3; meshes[0].idx=upper_idx; meshes[0].nidx=32*3;
    meshes[1].cat=N2_ROAD; meshes[1].verts=lower;
    meshes[1].nverts=3; meshes[1].idx=lower_idx; meshes[1].nidx=3;
    float bounds[2][4]={{-8192,63,63.75f,63.99609375f},
                        {-8192,0,8192,128}};
    const float probes[][2]={{64.25f,63.5f},{63.5f,64.002f},
                             {64.25f,64.002f},{-8257,63},
                             {63.875f,63.998f}};
    N2Scene scene={meshes,2,2}; WGroundGrid grid={0};
    assert(world_ground_grid_build(&grid,&scene,(const float (*)[4])bounds));
    assert(grid.support_start && grid.tri && grid.tri[0].list);
    for (size_t i=0;i<sizeof probes/sizeof probes[0];i++) {
        WGroundHit scanned={0}, indexed={0}, scan_near={0}, index_near={0};
        int scan_reason=-1, index_reason=-1;
        world_ground_grid_activate(NULL);
        int a=world_wheel_support(&scene,probes[i][0],probes[i][1],1,
                                  .25f,.18f,&scanned,&scan_near,&scan_reason);
        world_ground_grid_activate(&grid);
        int b=world_wheel_support(&scene,probes[i][0],probes[i][1],1,
                                  .25f,.18f,&indexed,&index_near,&index_reason);
        assert(a==WSURF_ROAD && a==b && scan_reason==index_reason);
        same_hit(&scanned,&indexed); same_hit(&scan_near,&index_near);
        assert(indexed.mesh==0 && indexed.tri==0 && fabsf(indexed.z-1)<1e-5f);
    }
    world_ground_grid_activate(NULL);
    world_ground_grid_free(&grid);
}

int main(void) {
    enum { N = 600, Q = 10000 };
    float *v = calloc(N*15, sizeof *v); uint16_t *idx = malloc(N*3*sizeof *idx);
    assert(v && idx);
    for (int t=0;t<N;t++) {
        float x=(int)(rnd()*30)*4, y=(int)(rnd()*30)*4, z=(int)(rnd()*4);
        for (int k=0;k<3;k++) {
            int j=t*3+k; idx[j]=(uint16_t)j;
            v[j*5]=x+(k==1 ? 2+rnd() : 0); v[j*5+1]=y+(k==2 ? 2+rnd() : 0);
            v[j*5+2]=z+(k==1 ? .2f*rnd() : 0);
        }
        if (t && t%10==0) memcpy(v+t*15,v+(t-1)*15,15*sizeof *v);
    }
    N2Mesh m={0}; m.verts=v; m.idx=idx; m.nverts=N*3; m.nidx=N*3; m.cat=N2_ROAD;
    N2Scene s={&m,1,1}; int map=0; long full=0, bucket=0;
#ifdef WG_TRI_INDEX_MIN
    WTriIndex ix; wg_tri_index_build(&ix,m.verts,m.idx,m.nidx); assert(ix.list);
    WGroundGrid grid={0}; grid.tri=&ix; grid.mesh_count=1; g_active_grid=&grid;
#endif
    for (int q=0;q<Q;q++) {
        int t=(int)(rnd()*N); float x=rnd()*122, y=rnd()*122;
        if (q%4==0) { x=v[t*15]; y=v[t*15+1]; }
        if (q%4==1) { x=(v[t*15]+v[t*15+5])*.5f; y=(v[t*15+1]+v[t*15+6])*.5f; }
        float z=rnd()*5, za=0,zb=0,na[3]={0},nb[3]={0};
        WGroundHit a={.mesh=-1,.tri=-1},b=a,c=a,d=a,an=a,bn=a;
        int ca=wg_pick(&s,NULL,x,y,z,&za,na,&a), cb=wg_pick(&s,&map,x,y,z,&zb,nb,&b);
        assert(ca==cb); same_hit(&a,&b); if(ca) { assert(za==zb); for(int k=0;k<3;k++) assert(na[k]==nb[k]); }
        float da=1e30f, db=1e30f;
        ca=wws_pick(&s,NULL,x,y,z,1,1,&c,&an,&da); cb=wws_pick(&s,&map,x,y,z,1,1,&d,&bn,&db);
        assert(ca==cb); same_hit(&c,&d); same_hit(&an,&bn); assert(da==db);
        full+=N;
#ifdef WG_TRI_INDEX_MIN
        const int *candidates=NULL; int n=wg_tri_cands(0,&m,x,y,&candidates); assert(n>=0); bucket+=n;
#else
        bucket+=N;
#endif
    }
    printf("triangles visited: full %ld, bucket %ld\n",full,bucket);
    assert(bucket < full/2);
#ifdef WG_TRI_INDEX_MIN
    { const int *candidates=NULL; N2Mesh changed=m; changed.idx=malloc(N*3*sizeof *idx); assert(changed.idx);
      assert(wg_tri_cands(0,&changed,1,1,&candidates)==-1); free(changed.idx); }
    free(ix.start); free(ix.list); g_active_grid=&g_empty_grid;
#endif
    free(v); free(idx);
    outer_grid_test();
    outer_grid_wide_triangle_test();
    return 0;
}

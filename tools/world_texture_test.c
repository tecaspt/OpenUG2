/* Asset-free integration test: real world loader, decoder and GL upload.
 * Break caught: missing common-library fallback, lost alpha/draw metadata,
 * or a shared texture overriding an existing region/master texture. */
#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include "world.h"
#include "world_resident.h"
#include "physics.h"
#include "rhi_gl.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

static const uint32_t KEY = 0x12345678u;
static SDL_threadID main_thread;
static int main_decodes,worker_decodes;
static uint64_t fixed_clock(void *unused) { (void)unused;return 0; }
static uint64_t advancing_clock(void *data) { uint64_t *value=data;*value+=5;return *value; }
static void observe_decode(void *unused) {
    (void)unused;
    if(SDL_ThreadID()==main_thread)main_decodes++;else worker_decodes++;
}
typedef struct { WTextureStage *stage; WorldNeighborhood *world; } StageWork;
static int prepare_stage(void *data) {
    StageWork *work=data;
    assert(SDL_GL_GetCurrentContext()==NULL);
    return world_texture_stage_prepare(work->stage,work->world);
}
static void assert_tex_equal(const N2Tex *a,const N2Tex *b) {
    assert(a->w==b->w && a->h==b->h && a->afmt==b->afmt && a->dxtlen==b->dxtlen && a->dxtfmt==b->dxtfmt);
    assert(a->order==b->order && a->usage==b->usage && a->blend==b->blend && a->wz==b->wz);
    size_t pixels=(size_t)a->w*(size_t)a->h;
    assert(!!a->rgb==!!b->rgb && !!a->alpha==!!b->alpha && !!a->dxt==!!b->dxt);
    if(a->rgb)assert(!memcmp(a->rgb,b->rgb,pixels*3));
    if(a->alpha)assert(!memcmp(a->alpha,b->alpha,pixels));
    if(a->dxt)assert(!memcmp(a->dxt,b->dxt,(size_t)a->dxtlen));
}
/* A real 1x1 texture for fixtures that only need distinct texture handles. */
static RhiTexture test_texture(void) {
    const unsigned char pixel[4] = {255, 255, 255, 255};
    RhiTexture t = rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D, RHI_FORMAT_RGBA8, 1, 1, RHI_TEXTURE_SAMPLED});
    assert(t.id && rhi_texture_upload(t, 0, 0, pixel, 0) == RHI_OK);
    return t;
}
/* A dead handle must stay dead after the generation field reaches its limit. */
static void test_texture_generation_retirement(void) {
    const unsigned char pixel[4] = {255, 255, 255, 255};
    RhiTexture stale = test_texture();
    rhi_texture_destroy(stale);
    for (int i = 0; i < 255; i++) {
        RhiTexture current = test_texture();
        rhi_texture_destroy(current);
    }
    RhiTexture live = test_texture();
    GLuint name = rhi_gl_texture_name(live);
    assert(!rhi_texture_is_live(stale) && !rhi_gl_texture_name(stale));
    assert(rhi_texture_upload(stale, 0, 0, pixel, 0) == RHI_ERR_INVALID);
    assert(rhi_texture_generate_mips(stale) == RHI_ERR_INVALID);
    rhi_texture_destroy(stale);
    assert(rhi_texture_is_live(live) && rhi_gl_texture_name(live) == name && glIsTexture(name));
    rhi_texture_destroy(live);
    assert(glGetError() == GL_NO_ERROR);
}
static void u32(unsigned char *p, uint32_t n) {
    for (int i=0;i<4;i++) p[i]=(unsigned char)(n>>(i*8));
}
/* One 4x4 DXT3 fixture. Even texels transparent, odd texels opaque.
 * RGB endpoint is red for common, green for the overriding source. */
static void write_tpk_record(FILE *f, uint32_t key, int green) {
    unsigned char d[8+124+8+16]={0};
    u32(d,0xb3310000u);u32(d+4,124);
    unsigned char *r=d+8;
    memcpy(r,"TEST_TEXTURE",12);u32(r+0x18,key);u32(r+0x2c,16);
    r[0x38]=r[0x3a]=4;r[0x3e]=0x24;
    r[0x45]=5;r[0x49]=2;r[0x4a]=1;r[0x4b]=0;
    u32(d+132,0x33320002u);u32(d+136,16);
    memset(d+140,0xf0,8);d[148]=green?0xe0:0;d[149]=green?0x07:0xf8;
    assert(fwrite(d,1,sizeof d,f)==sizeof d);
}
static void write_tpk(const char *path, uint32_t key, int green) {
    FILE *f=fopen(path,"wb");assert(f);
    write_tpk_record(f,key,green);assert(!fclose(f));
}
static void write_noise_tpk(const char *path,uint32_t key) {
    enum { W=64,H=64 };
    unsigned char header[8+124+8]={0};
    u32(header,0xb3310000u);u32(header+4,124);
    unsigned char *r=header+8;memcpy(r,"NOISE_TEXTURE",13);u32(r+0x18,key);
    u32(r+0x2c,W*H*4);r[0x38]=W;r[0x3a]=H;r[0x3e]=0x20;
    u32(header+132,0x33320002u);u32(header+136,W*H*4);
    FILE *f=fopen(path,"wb");assert(f && fwrite(header,1,sizeof header,f)==sizeof header);
    unsigned seed=12345u;
    for(int i=0;i<W*H;i++) {
        unsigned char rgb[3],bgra[4];
        for(int j=0;j<3;j++){seed=seed*1103515245u+12345u;rgb[j]=(unsigned char)(seed>>16);}
        bgra[0]=rgb[2];bgra[1]=rgb[1];bgra[2]=rgb[0];bgra[3]=255;
        assert(fwrite(bgra,1,4,f)==4);
    }
    assert(!fclose(f));
}

static void run_case_one(const char *tracks,const char *masterpath,
                         int want_count,int green,int consumer,int second_region,int staged) {
    World *w=calloc(1,sizeof *w);assert(w);
    /* The fixture contains textures, not retail models. Request one texture
     * on a test-owned mesh after the real loader establishes source paths. */
    assert(world_load(w,tracks,"STREAMTEST")==0);
    assert(w->neighborhood.nreg==1 && w->neighborhood.rgn[0].data);
    if(masterpath && !second_region) {
        w->neighborhood.master=n2_read_file(masterpath,&w->neighborhood.masterlen);assert(w->neighborhood.master);
        w->neighborhood.mastertpk=n2_tpk_open(w->neighborhood.master,w->neighborhood.masterlen);
    }
    if(second_region) {
        w->neighborhood.nreg=2;
        w->neighborhood.rgn[1].data=n2_read_file(masterpath,&w->neighborhood.rgn[1].len);assert(w->neighborhood.rgn[1].data);
        w->neighborhood.rgn[1].tpk=n2_tpk_open(w->neighborhood.rgn[1].data,w->neighborhood.rgn[1].len);
    }
    w->neighborhood.scene.meshes=calloc(2,sizeof *w->neighborhood.scene.meshes);assert(w->neighborhood.scene.meshes);
    w->neighborhood.scene.count=consumer==0?2:0;w->neighborhood.rgn[0].mesh1=w->neighborhood.scene.count;
    w->neighborhood.scene.meshes[0].texkey=w->neighborhood.scene.meshes[1].texkey=KEY;
    uint32_t requested=KEY;
    if(consumer==1) {
        w->neighborhood.vista.meshes=calloc(1,sizeof *w->neighborhood.vista.meshes);assert(w->neighborhood.vista.meshes);
        w->neighborhood.vista.count=1;w->neighborhood.vista.meshes[0].texkey=KEY;
    } else if(consumer==2) {w->neighborhood.nlights=1;requested=N2_TEX_SFX_FLARE_GLOWA;}
    uint32_t keys[4]={0};RhiTexture ids[4]={{0}};unsigned char modes[4]={0};
    WTextureBind binding={0};
    if(staged) {
        binding.stage=world_texture_stage_create();assert(binding.stage);
        main_decodes=worker_decodes=0;world_texture_test_observer(observe_decode,NULL);
        StageWork work={binding.stage,&w->neighborhood};
        SDL_Thread *thread=SDL_CreateThread(prepare_stage,"texture-test",&work);assert(thread);
        int ok=0;SDL_WaitThread(thread,&ok);assert(ok && !main_decodes && worker_decodes>0);
        for(int pass=0;pass<(w->neighborhood.common?2:1);pass++)for(int region=0;region<w->neighborhood.nreg;region++) {
            const N2Tex *prepared=NULL;int noise=0;const char *pack=NULL;
            int present=world_texture_stage_inspect(binding.stage,requested,region,pass,&prepared,&noise,&pack);
            if(present<0)continue;
            N2Tex reference={0};int expected_noise=0;char expected_pack[64];
            int expected=world_texture_test_decode(&w->neighborhood,requested,region,pass,&reference,&expected_noise,expected_pack,sizeof expected_pack);
            assert(present==expected && noise==expected_noise);
            assert(!strcmp(pack?pack:"",expected_pack));
            if(expected) {
                assert_tex_equal(prepared,&reference);
                free(reference.rgb);free(reference.alpha);free(reference.dxt);
            }
        }
        main_decodes=0;
    }
    assert(!world_bind_textures_step(w,keys,ids,modes,4,&binding,0));
    assert(!binding.build && !binding.count && w->neighborhood.rgn[0].data);
    int status=0;
    for(int calls=0;!status && calls<32;calls++) {
        status=world_bind_textures_step(w,keys,ids,modes,4,&binding,1);
        if(!status)assert(w->neighborhood.rgn[0].data);
    }
    assert(status==1);
    int n=binding.count;
    assert(world_bind_textures_step(w,keys,ids,modes,4,&binding,1)==1);
    assert(binding.count==n); /* completed cursor neither repeats nor re-emits */
    if(staged) { assert(!main_decodes);world_texture_test_observer(NULL,NULL);world_texture_stage_free(&binding.stage); }
    assert(n==want_count); /* RED before common-library support: 0 instead of 1. */
    assert(!w->neighborhood.common && !w->neighborhood.commontpk.blk && !w->neighborhood.commonlen && !w->neighborhood.commontpk.nblk);
    if(n) {
        assert(keys[0]==requested && modes[0]==N2_DRAW_BLEND);
        unsigned char rgba[4*4*4];glBindTexture(GL_TEXTURE_2D,rhi_gl_texture_name(ids[0]));
        glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
        assert(glGetError()==GL_NO_ERROR);
        for(int i=0;i<16;i++) {
            assert(rgba[i*4]==(green?0:255));assert(rgba[i*4+1]==(green?255:0));
            assert(rgba[i*4+2]==0);assert(rgba[i*4+3]==((i&1)?255:0));
        }
    }
    /* Each case rewrites the fixture archives under the same key, so the
       process-wide texture cache must not survive into the next one. */
    world_texture_cache_clear();
    /* The loader activates this owner's grid even for an empty scene. Use the
     * ownership teardown so later ground queries cannot see a freed grid. */
    world_neighborhood_free(&w->neighborhood);
    world_city_free(&w->city);
    free(w);
}
static void run_case(const char *tracks,const char *masterpath,
                     int want_count,int green,int consumer,int second_region) {
    run_case_one(tracks,masterpath,want_count,green,consumer,second_region,0);
    run_case_one(tracks,masterpath,want_count,green,consumer,second_region,1);
}

static void test_resident_resource_cleanup(void) {
    WorldResidentResources resources = {0};
    resources.texture_count = 2;
    resources.textures = calloc(2, sizeof *resources.textures);
    resources.texture_keys = calloc(2, sizeof *resources.texture_keys);
    resources.texture_modes = calloc(2, sizeof *resources.texture_modes);
    resources.ordinary_count = 2;
    resources.ordinary = calloc(2, sizeof *resources.ordinary);
    resources.debug_batches = calloc(2, sizeof *resources.debug_batches);
    resources.obstacle_count = 1;
    resources.obstacles = calloc(1, sizeof *resources.obstacles);
    resources.obstacle_z = calloc(1, sizeof *resources.obstacle_z);
    resources.obstacle_src = calloc(1, sizeof *resources.obstacle_src);
    assert(resources.textures && resources.texture_keys && resources.texture_modes &&
           resources.ordinary && resources.debug_batches && resources.obstacles &&
           resources.obstacle_z && resources.obstacle_src);

    for (int i = 0; i < 2; i++) {
        unsigned char pixel[4] = {255, 255, 255, 255};
        resources.textures[i] = test_texture();
        resources.ordinary[i].vbo = rhi_buffer_create(
            &(RhiBufferDesc){RHI_BUFFER_VERTEX, RHI_UPDATE_STATIC, 4, pixel});
        resources.ordinary[i].ibo = rhi_buffer_create(
            &(RhiBufferDesc){RHI_BUFFER_INDEX, RHI_UPDATE_STATIC, 4, pixel});
    }
    RhiTexture texture0 = resources.textures[0], texture1 = resources.textures[1];
    GLuint vbo0 = rhi_gl_buffer_name(resources.ordinary[0].vbo);
    GLuint ibo0 = rhi_gl_buffer_name(resources.ordinary[0].ibo);
    assert(rhi_texture_is_live(texture0) && glIsBuffer(vbo0) && glIsBuffer(ibo0));

    world_resident_resources_free(&resources);
    assert(!resources.textures && !resources.texture_keys && !resources.texture_modes &&
           !resources.ordinary && !resources.debug_batches && !resources.obstacles &&
           !resources.obstacle_z && !resources.obstacle_src);
    assert(resources.texture_count == 0 && resources.ordinary_count == 0 &&
           resources.obstacle_count == 0);
    assert(!glIsBuffer(vbo0) && !glIsBuffer(ibo0));
    /* World textures are borrowed from the process-wide key cache and shared
       with the other resident, so freeing one resident must NOT delete them. */
    assert(rhi_texture_is_live(texture0));
    rhi_texture_destroy(texture0);   /* this fixture's own, not the cache's */
    rhi_texture_destroy(texture1);
    world_resident_resources_free(&resources);
}

/* Returns the GL name bound for KEY, so the caller can prove a second build
 * reuses it instead of decoding and uploading the same record again. */
static GLuint test_resident_resource_build(const char *region_path) {
    WorldNeighborhood neighborhood = {0};
    neighborhood.nreg = 1;
    neighborhood.rgn[0].data = n2_read_file(region_path,
                                             &neighborhood.rgn[0].len);
    assert(neighborhood.rgn[0].data);
    neighborhood.rgn[0].tpk = n2_tpk_open(neighborhood.rgn[0].data,
                                           neighborhood.rgn[0].len);
    neighborhood.rgn[0].mesh0 = 0;
    neighborhood.rgn[0].mesh1 = 1;
    neighborhood.scene.meshes = calloc(1, sizeof *neighborhood.scene.meshes);
    neighborhood.scene.count = neighborhood.scene.cap = 1;
    N2Mesh *mesh = neighborhood.scene.meshes;
    mesh->verts = malloc(15 * sizeof *mesh->verts);
    mesh->idx = malloc(3 * sizeof *mesh->idx);
    assert(mesh->verts && mesh->idx);
    const float verts[15] = {
        0,0,0,0,0, 4,0,0,1,0, 0,4,0,0,1
    };
    memcpy(mesh->verts, verts, sizeof verts);
    mesh->idx[0]=0; mesh->idx[1]=1; mesh->idx[2]=2;
    mesh->nverts=3; mesh->nidx=3; mesh->cat=N2_ROAD;
    mesh->texkey=KEY; mesh->mat_exact=1;
    neighborhood.mbb = malloc(sizeof *neighborhood.mbb);
    assert(neighborhood.mbb);
    neighborhood.mbb[0][0]=0; neighborhood.mbb[0][1]=0;
    neighborhood.mbb[0][2]=4; neighborhood.mbb[0][3]=4;

    WorldResidentResources resources = {0};
    assert(world_resident_resources_build(&resources, &neighborhood, NULL));
    assert(resources.texture_count == 1 && resources.textures[0].id);
    assert(resources.mesh_count == 1 && resources.mesh_textures[0].id);
    assert(resources.ordinary_count > 0 && resources.ordinary[0].vbo.id &&
           resources.ordinary[0].ibo.id);
    assert(!neighborhood.rgn[0].data);
    GLuint bound = rhi_gl_texture_name(resources.textures[0]);
    world_resident_resources_free(&resources);
    assert(world_ground_grid_build(&neighborhood.grid,&neighborhood.scene,
                                   (const float (*)[4])neighborhood.mbb));
    WorldResident candidate={0};candidate.world=neighborhood;
    candidate.radius=candidate.world.radius=1400;
    for(int leave=0;leave<2;leave++) {
        assert(!world_resident_finish_step(&candidate,1,1,0,1,NULL));
        assert(candidate.resources.upload && !candidate.resources.ordinary);
        /* A supported start is insufficient: the last step must reject a
         * player who has since left this detached candidate's ground. */
        int status=world_resident_finish_step(&candidate,leave?1e8f:1,1,0,1,NULL);
        assert(status==(leave?-1:1));
        world_resident_resources_free(&candidate.resources);
    }
    world_neighborhood_free(&candidate.world);
    return bound;
}

/* Exercise vista material modes through the resident upload, including a
 * conservative association and a key which did not resolve. */
static void test_vista_modes(const char *region_path) {
    static const struct { unsigned char usage, blend, expected; } modes[]={
        {2,2,N2_DRAW_ADD}, {1,0,N2_DRAW_CUTOUT}, {2,1,N2_DRAW_BLEND}, {0,0,N2_DRAW_OPAQUE}
    };
    const float triangle[15]={0,0,0,0,0, 4,0,0,1,0, 0,4,0,0,1};
    for(size_t mode=0;mode<sizeof modes/sizeof modes[0];mode++) {
        WorldResident *r=calloc(1,sizeof *r);assert(r);
        WorldNeighborhood *w=&r->world; r->radius=w->radius=1400;
        w->nreg=1;w->rgn[0].data=n2_read_file(region_path,&w->rgn[0].len);
        assert(w->rgn[0].data && w->rgn[0].len >= 8+124);
        /* Exercise decoding through to the draw batch using the TPK fixture. */
        w->rgn[0].data[8+0x49]=modes[mode].usage;
        w->rgn[0].data[8+0x4a]=modes[mode].blend;
        w->rgn[0].tpk=n2_tpk_open(w->rgn[0].data,w->rgn[0].len);
        w->scene.count=w->scene.cap=1;w->scene.meshes=calloc(1,sizeof *w->scene.meshes);
        w->mbb=calloc(1,sizeof *w->mbb);assert(w->scene.meshes && w->mbb);
        w->rgn[0].mesh1=1;w->mbb[0][2]=w->mbb[0][3]=4;
        w->vista.count=w->vista.cap=3;w->vista.meshes=calloc(3,sizeof *w->vista.meshes);
        assert(w->vista.meshes);
        for(int i=0;i<4;i++) {
            N2Mesh *m=i?&w->vista.meshes[i-1]:&w->scene.meshes[0];
            m->verts=malloc(sizeof triangle);m->idx=malloc(3*sizeof *m->idx);
            assert(m->verts && m->idx);memcpy(m->verts,triangle,sizeof triangle);
            m->idx[0]=0;m->idx[1]=1;m->idx[2]=2;m->nverts=m->nidx=3;
            m->cat=N2_ROAD;m->texkey=i==3?KEY+1:KEY;m->mat_exact=i!=2;
        }
        assert(world_ground_grid_build(&w->grid,&w->scene,(const float (*)[4])w->mbb));
        assert(!world_resident_finish_step(r,1,1,0,1,NULL));
        assert(r->resources.texture_count==1 && r->resources.texture_keys[0]==KEY);
        assert(r->resources.texture_modes[0]==modes[mode].expected);
        int status=0;for(int calls=0;!status && calls<16;calls++)
            status=world_resident_finish_step(r,1,1,0,1,NULL);
        assert(status==1 && r->resources.vista_count==3);
        for(int i=0;i<3;i++) {
            int source=r->resources.vista_mesh[i];assert(source>=0 && source<3);
            N2Batch *b=&r->resources.vista[i];
            assert(b->drawmode==(source==0?modes[mode].expected:N2_DRAW_OPAQUE));
            assert(!!b->tex.id==(source!=2));
        }
        world_resident_free(r);world_texture_cache_clear();
    }
}

/* Collision slicing must preserve source order/bounds and keep the candidate
 * inactive until the last mesh, including the current-position support check. */
static void test_sliced_collision(void) {
    enum { N = 35 };
    WorldResident *r = calloc(1, sizeof *r); assert(r);
    WorldNeighborhood *w = &r->world;
    r->radius = w->radius = 1400;
    w->scene.count = w->scene.cap = N;
    w->scene.meshes = calloc(N, sizeof *w->scene.meshes);
    w->mbb = calloc(N, sizeof *w->mbb); assert(w->scene.meshes && w->mbb);
    for (int i = 0; i < N; i++) {
        N2Mesh *m = &w->scene.meshes[i];
        const float verts[15] = {0,0,0,0,0, 4,0,0,1,0, 0,4,0,0,1};
        m->verts = malloc(sizeof verts); m->idx = malloc(3 * sizeof *m->idx);
        assert(m->verts && m->idx); memcpy(m->verts, verts, sizeof verts);
        m->idx[0]=0; m->idx[1]=1; m->idx[2]=2;
        m->nverts=m->nidx=3; m->cat=N2_ROAD;
        m->scen = i % 3 ? N2_SC_BUILDING : N2_SC_NONE;
        w->mbb[i][2]=w->mbb[i][3]=4;
    }
    assert(world_ground_grid_build(&w->grid,&w->scene,(const float (*)[4])w->mbb));
    float bounds[N][4], heights[N][2]; int sources[N];
    int expected=phys_collect_walls(&w->scene,bounds,sources,heights,N);
    assert(expected==23);
    for (int leave=0; leave<3; leave++) {
        assert(!world_resident_finish_step(r,1,1,0,1,NULL));
        assert(!world_resident_finish_step(r,1,1,0,1,NULL));
        assert(r->resources.ordinary && r->resources.collision_mesh==16);
        assert(!world_resident_finish_step(r,1,1,0,1,NULL));
        assert(r->resources.collision_mesh==32);
        if (leave==2) {
            GLuint buffer=rhi_gl_buffer_name(r->resources.ordinary[0].vbo);
            assert(glIsBuffer(buffer)); world_resident_resources_free(&r->resources);
            assert(!glIsBuffer(buffer) && !r->resources.obstacles);
            continue;
        }
        assert(world_resident_finish_step(r,leave?1e8f:1,1,0,1,NULL)==(leave?-1:1));
        assert(r->resources.collision_mesh==N && r->resources.obstacle_count==expected);
        assert(!memcmp(bounds,r->resources.obstacles,(size_t)expected*sizeof bounds[0]));
        assert(!memcmp(heights,r->resources.obstacle_z,(size_t)expected*sizeof heights[0]));
        assert(!memcmp(sources,r->resources.obstacle_src,(size_t)expected*sizeof sources[0]));
        world_resident_resources_free(&r->resources);
    }
    /* INT_MAX synchronous finish uses the identical collector and ownership. */
    assert(world_resident_resources_build(&r->resources,w,NULL));
    assert(r->resources.obstacle_count==expected);
    assert(!memcmp(sources,r->resources.obstacle_src,(size_t)expected*sizeof sources[0]));
    world_resident_free(r);
}

static void test_failed_upload_retry(const char *region_path) {
    N2Mesh mesh={0};mesh.texkey=KEY;
    for(int attempt=0;attempt<2;attempt++) {
        World w={0};w.neighborhood.nreg=1;
        w.neighborhood.scene.meshes=&mesh;w.neighborhood.scene.count=1;
        WRegion *r=&w.neighborhood.rgn[0];r->mesh1=1;
        r->data=n2_read_file(region_path,&r->len);assert(r->data);
        r->tpk=n2_tpk_open(r->data,r->len);
        uint32_t key=0;RhiTexture id={0};unsigned char mode=0;
        if(!attempt)glEnable(0xdeadbeef); /* deterministic GL failure */
        int n=world_bind_textures(&w,&key,&id,&mode,1);
        assert(n==(attempt?1:-1));
        if(attempt)assert(id.id && glIsTexture(rhi_gl_texture_name(id)) && mode==N2_DRAW_BLEND);
        free(r->tpk.blk);
    }
    world_texture_cache_clear();
}

static void test_cache_snapshot_clear(const char *region_path) {
    N2Mesh mesh={0};mesh.texkey=KEY;
    World w={0};w.neighborhood.nreg=1;w.neighborhood.scene.meshes=&mesh;w.neighborhood.scene.count=1;
    WRegion *r=&w.neighborhood.rgn[0];r->mesh1=1;
    r->data=n2_read_file(region_path,&r->len);assert(r->data);
    r->tpk=n2_tpk_open(r->data,r->len);
    WTextureBind binding={0};binding.stage=world_texture_stage_create();assert(binding.stage);
    main_decodes=worker_decodes=0;world_texture_test_observer(observe_decode,NULL);
    StageWork work={binding.stage,&w.neighborhood};
    SDL_Thread *thread=SDL_CreateThread(prepare_stage,"snapshot-test",&work);assert(thread);
    int ok=0;SDL_WaitThread(thread,&ok);assert(ok && !worker_decodes);
    world_texture_cache_clear();
    uint32_t key=0;RhiTexture id={0};unsigned char mode=0;
    assert(world_bind_textures_step(&w,&key,&id,&mode,1,&binding,8)==1);
    assert(main_decodes==1 && binding.count==1 && key==KEY && id.id && mode==N2_DRAW_BLEND);
    world_texture_test_observer(NULL,NULL);world_texture_stage_free(&binding.stage);
    free(r->tpk.blk);world_texture_cache_clear();
}

static void test_stage_allocation_failure(const char *region_path) {
    N2Mesh mesh={0};mesh.texkey=KEY;
    WorldNeighborhood n={0};n.nreg=1;n.scene.meshes=&mesh;n.scene.count=1;
    WRegion *r=&n.rgn[0];r->mesh1=1;r->data=n2_read_file(region_path,&r->len);assert(r->data);
    r->tpk=n2_tpk_open(r->data,r->len);
    WTextureStage *stage=world_texture_stage_create();assert(stage);
    StageWork work={stage,&n};world_texture_test_fail_allocation_after(1);
    SDL_Thread *thread=SDL_CreateThread(prepare_stage,"failure-test",&work);assert(thread);
    int ok=1;SDL_WaitThread(thread,&ok);assert(!ok);
    world_texture_test_fail_allocation_after(-1);world_texture_stage_free(&stage);assert(!stage);
    free(r->data);free(r->tpk.blk);
}

typedef struct { SDL_sem *entered,*resume; int calls; } CancelFixture;
static void block_first_decode(void *data) {
    CancelFixture *f=data;
    if(++f->calls==1) { SDL_SemPost(f->entered);SDL_SemWait(f->resume); }
}
static void test_stage_cancel(const char *region_path) {
    N2Mesh meshes[2]={{0}};meshes[0].texkey=KEY;meshes[1].texkey=KEY+1;
    WorldNeighborhood n={0};n.nreg=1;n.scene.meshes=meshes;n.scene.count=2;
    WRegion *r=&n.rgn[0];r->mesh1=2;r->data=n2_read_file(region_path,&r->len);assert(r->data);
    r->tpk=n2_tpk_open(r->data,r->len);
    RhiTexture sentinel=test_texture();
    WTextureStage *stage=world_texture_stage_create();assert(stage);
    CancelFixture f={SDL_CreateSemaphore(0),SDL_CreateSemaphore(0),0};assert(f.entered && f.resume);
    world_texture_test_observer(block_first_decode,&f);
    StageWork work={stage,&n};
    SDL_Thread *thread=SDL_CreateThread(prepare_stage,"cancel-test",&work);assert(thread);
    SDL_SemWait(f.entered);
    world_texture_stage_cancel(stage);
    SDL_SemPost(f.resume);
    int ok=1;SDL_WaitThread(thread,&ok);assert(!ok && f.calls==1);
    const N2Tex *partial=NULL;
    assert(world_texture_stage_inspect(stage,KEY,0,0,&partial,NULL,NULL)==1 && partial->rgb);
    assert(rhi_texture_is_live(sentinel));
    world_texture_test_observer(NULL,NULL);
    world_texture_stage_free(&stage);assert(!stage);
    SDL_DestroySemaphore(f.entered);SDL_DestroySemaphore(f.resume);
    rhi_texture_destroy(sentinel);free(r->data);free(r->tpk.blk);
}

/* A literal JDLZ car-slot record exercises LOC4's retained compressed data. */
static size_t car_slot_fixture(unsigned char file[512]) {
    enum { P=0xc0, RAW=P+0x34 };
    unsigned char raw[RAW];memset(raw,0,sizeof raw);
    raw[2]=255;raw[3]=255;raw[4]=3;
    u32(raw+P,KEY);raw[P+0x20]=4;raw[P+0x22]=4;raw[P+0x26]=0x22;
    raw[P+0x31]=1;raw[P+0x33]=1;
    unsigned char compressed[400]={0};size_t n=16;
    memcpy(compressed,"JDLZ",4);u32(compressed+4,0x1002);u32(compressed+8,RAW);
    for(int i=0;i<RAW;i++) {
        if(i%8==0)compressed[n++]=0;
        if(i==0)compressed[n++]=0;
        compressed[n++]=raw[i];
    }
    u32(compressed+12,(uint32_t)n);
    memset(file,0,512);u32(file,0xb3310000u);u32(file+4,32);
    u32(file+8,0x33310003u);u32(file+12,24);
    u32(file+16,KEY);u32(file+20,40);u32(file+24,(uint32_t)n);u32(file+28,RAW);
    u32(file+32,RAW-P+0x88);memcpy(file+40,compressed,n);
    return 40+n;
}
static void test_loc4_dxt_stage(void) {
    unsigned char file[512],image[2][4*4*4];size_t length=car_slot_fixture(file);
    for(int staged=0;staged<2;staged++) {
        World w={0};N2Mesh mesh={0};mesh.texkey=KEY;
        w.neighborhood.scene.meshes=&mesh;w.neighborhood.scene.count=1;w.neighborhood.nreg=1;
        w.neighborhood.loc4=file;w.neighborhood.loc4len=(long)length;
        WRegion *r=&w.neighborhood.rgn[0];r->mesh1=1;r->data=calloc(1,1);assert(r->data);r->len=1;
        WTextureBind bind={0};
        if(staged) {
            bind.stage=world_texture_stage_create();assert(bind.stage);
            StageWork work={bind.stage,&w.neighborhood};
            SDL_Thread *thread=SDL_CreateThread(prepare_stage,"dxt-test",&work);assert(thread);
            int ok=0;SDL_WaitThread(thread,&ok);assert(ok);
            const N2Tex *prepared=NULL;int noise=0;const char *pack=NULL;
            assert(world_texture_stage_inspect(bind.stage,KEY,0,0,&prepared,&noise,&pack)==1);
            N2Tex reference={0};int reference_noise;char reference_pack[64];
            assert(world_texture_test_decode(&w.neighborhood,KEY,0,0,&reference,&reference_noise,reference_pack,sizeof reference_pack));
            assert(!noise && noise==reference_noise && pack && !strcmp(pack,reference_pack));
            assert(reference.dxt && reference.dxtlen>0);assert_tex_equal(prepared,&reference);
            free(reference.rgb);free(reference.alpha);free(reference.dxt);
        }
        uint32_t key=0;RhiTexture id={0};unsigned char mode=255;
        assert(world_bind_textures_step(&w,&key,&id,&mode,1,&bind,8)==1);
        assert(bind.count==1 && key==KEY && id.id && mode==N2_DRAW_OPAQUE);
        glBindTexture(GL_TEXTURE_2D,rhi_gl_texture_name(id));
        glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,image[staged]);
        assert(glGetError()==GL_NO_ERROR);
        world_texture_stage_free(&bind.stage);world_texture_cache_clear();
    }
    assert(!memcmp(image[0],image[1],sizeof image[0]));
}

/* Nine cold keys exceed one background texture slice. Geometry must not start
 * until binding completes; cancellation must keep cache-owned uploads alive. */
static void test_sliced_resident_textures(const char *path) {
    world_texture_test_clock(fixed_clock,NULL,1000);
    FILE *f=fopen(path,"wb");assert(f);
    for(int i=0;i<9;i++)write_tpk_record(f,KEY+(uint32_t)i,1);
    assert(!fclose(f));
    GLuint first=0;
    for(int attempt=0;attempt<4;attempt++) {
        if(attempt==1) {
            world_texture_cache_clear();assert(!glIsTexture(first));first=0;
        }
        WorldResident *r=calloc(1,sizeof *r);assert(r);
        WorldNeighborhood *w=&r->world;
        r->radius=w->radius=1400;w->nreg=1;
        w->rgn[0].data=n2_read_file(path,&w->rgn[0].len);assert(w->rgn[0].data);
        w->rgn[0].tpk=n2_tpk_open(w->rgn[0].data,w->rgn[0].len);
        w->rgn[0].mesh1=w->scene.count=w->scene.cap=9;
        w->scene.meshes=calloc(9,sizeof *w->scene.meshes);
        w->mbb=calloc(9,sizeof *w->mbb);assert(w->scene.meshes && w->mbb);
        for(int i=0;i<9;i++) {
            N2Mesh *m=&w->scene.meshes[i];
            const float verts[15]={0,0,0,0,0, 4,0,0,1,0, 0,4,0,0,1};
            m->verts=malloc(sizeof verts);m->idx=malloc(3*sizeof *m->idx);
            assert(m->verts && m->idx);memcpy(m->verts,verts,sizeof verts);
            m->idx[0]=0;m->idx[1]=1;m->idx[2]=2;
            m->nverts=m->nidx=3;m->cat=N2_ROAD;m->mat_exact=i&1;
            m->texkey=KEY+(uint32_t)i;w->mbb[i][2]=w->mbb[i][3]=4;
        }
        assert(world_ground_grid_build(&w->grid,&w->scene,(const float (*)[4])w->mbb));
        r->resources.texture_stage=world_texture_stage_create();assert(r->resources.texture_stage);
        StageWork work={r->resources.texture_stage,w};
        main_decodes=worker_decodes=0;world_texture_test_observer(observe_decode,NULL);
        SDL_Thread *thread=SDL_CreateThread(prepare_stage,"texture-slices",&work);assert(thread);
        int prepared=0;SDL_WaitThread(thread,&prepared);assert(prepared && !main_decodes);
        if(attempt==3)assert(!worker_decodes); /* all nine keys were cached */
        int status=world_resident_finish_step(r,1,1,0,1,NULL);
        assert(!status);
        if(attempt<2) {
            /* RED at M164: all nine keys upload and geometry starts at once. */
            assert(!r->resources.upload && w->rgn[0].data);
            assert(r->resources.texture_binding.count==8);
            first=rhi_gl_texture_name(r->resources.textures[0]);assert(first && glIsTexture(first));
            if(attempt==1) {
                glEnable(0xdeadbeef); /* fail the next slice, after eight uploads */
                assert(world_resident_finish_step(r,1,1,0,1,NULL)==-1);
                assert(!r->resources.mesh_count && !w->rgn[0].data);
            }
        } else {
            for(int calls=1;!status && calls<32;calls++)
                status=world_resident_finish_step(r,1,1,0,1,NULL);
            assert(status==1 && !w->rgn[0].data && r->resources.texture_count==9);
            assert(rhi_gl_texture_name(r->resources.textures[0])==first);
            for(int i=0;i<9;i++) {
                assert(r->resources.texture_keys[i]==KEY+(uint32_t)i);
                assert(r->resources.mesh_textures[i].id==r->resources.textures[i].id);
                assert(r->resources.mesh_modes[i]==n2_world_draw_mode(
                    &w->scene.meshes[i],N2_DRAW_BLEND));
                assert(r->resources.mesh_batch[i]>=0);
            }
        }
        assert(!main_decodes);world_texture_test_observer(NULL,NULL);
        world_resident_free(r);assert(glIsTexture(first));
    }
    world_texture_cache_clear();assert(!glIsTexture(first));
    world_texture_test_clock(NULL,NULL,0);
}

static void test_staged_upload_budget(const char *path) {
    uint32_t keys[2][9]={{0}};unsigned char modes[2][9]={{0}},images[2][9][64];
    for(int staged=0;staged<2;staged++) {
        N2Mesh meshes[9]={{0}};World w={0};w.neighborhood.nreg=1;
        w.neighborhood.scene.meshes=meshes;w.neighborhood.scene.count=9;
        WRegion *r=&w.neighborhood.rgn[0];r->mesh1=9;
        r->data=n2_read_file(path,&r->len);assert(r->data);r->tpk=n2_tpk_open(r->data,r->len);
        for(int i=0;i<9;i++)meshes[i].texkey=KEY+(uint32_t)i;
        RhiTexture ids[9]={{0}};WTextureBind bind={0};uint64_t clock=0;
        if(staged) {
            bind.stage=world_texture_stage_create();assert(bind.stage);
            StageWork work={bind.stage,&w.neighborhood};
            SDL_Thread *thread=SDL_CreateThread(prepare_stage,"budget-test",&work);assert(thread);
            int ok=0;SDL_WaitThread(thread,&ok);assert(ok);
            world_texture_test_clock(advancing_clock,&clock,1000);
        }
        int status=0,calls=0;
        while(!status) {
            int before=bind.count;
            status=world_bind_textures_step(&w,keys[staged],ids,modes[staged],9,&bind,8);
            if(staged)assert(bind.count-before<=1);
            assert(++calls<32);
        }
        assert(status==1 && bind.count==9);
        if(staged)assert(calls>=9);
        world_texture_test_clock(NULL,NULL,0);
        for(int i=0;i<9;i++) {
            glBindTexture(GL_TEXTURE_2D,rhi_gl_texture_name(ids[i]));
            glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,images[staged][i]);
            assert(glGetError()==GL_NO_ERROR);
        }
        world_texture_stage_free(&bind.stage);free(r->tpk.blk);world_texture_cache_clear();
    }
    assert(!memcmp(keys[0],keys[1],sizeof keys[0]));
    assert(!memcmp(modes[0],modes[1],sizeof modes[0]));
    assert(!memcmp(images[0],images[1],sizeof images[0]));
}

static void assert_same_buffer(GLenum target, RhiBuffer ha, RhiBuffer hb) {
    GLuint a=rhi_gl_buffer_name(ha),b=rhi_gl_buffer_name(hb);
    GLint na=0,nb=0;
    glBindBuffer(target,a);glGetBufferParameteriv(target,GL_BUFFER_SIZE,&na);
    glBindBuffer(target,b);glGetBufferParameteriv(target,GL_BUFFER_SIZE,&nb);
    assert(na>0 && na==nb);
    void *pa=malloc((size_t)na),*pb=malloc((size_t)nb);assert(pa && pb);
    glBindBuffer(target,a);glGetBufferSubData(target,0,na,pa);
    glBindBuffer(target,b);glGetBufferSubData(target,0,nb,pb);
    assert(!memcmp(pa,pb,(size_t)na));free(pa);free(pb);
}

static void test_sliced_batches(void) {
    N2Mesh meshes[7]={{0}};N2Scene scene={meshes,7,7};
    float verts[7][15],bounds[7][4];uint16_t indices[3]={0,1,2};
    unsigned char colors[7][12],modes[7]={0};
    RhiTexture t3=test_texture(),t2=test_texture();
    RhiTexture textures[7]={t3,t3,t3,t2,t3,t3,t3};int direct_map[7],sliced_map[7];
    const uint32_t texkeys[7]={3,3,3,2,3,3,3};
    const float triangle[15]={0,0,0,0,0, 4,0,0,1,0, 0,4,0,0,1};
    for(int i=0;i<7;i++) {
        memcpy(verts[i],triangle,sizeof triangle);memset(colors[i],i+20,12);
        for(int v=0;v<3;v++)verts[i][v*5+2]=(float)i;
        bounds[i][0]=bounds[i][1]=0;bounds[i][2]=bounds[i][3]=4;
        meshes[i].verts=verts[i];meshes[i].idx=indices;meshes[i].vcol=colors[i];
        meshes[i].nverts=3;meshes[i].nidx=3;meshes[i].cat=N2_ROAD;
        meshes[i].texkey=texkeys[i];meshes[i].mat_exact=i>=2;
        sliced_map[i]=-99;
    }
    meshes[4].cat=N2_SKY;meshes[5].cat=N2_GLOW;modes[6]=N2_DRAW_CUTOUT;
    N2Batch *direct=NULL,*sliced=NULL;int count=-99;
    int nd=upload_world_batches(&scene,bounds,textures,(RhiTexture){0},&direct,NULL,direct_map,modes);
    assert(nd==4 && direct_map[0]==direct_map[1] && direct_map[2]!=direct_map[0]);
    assert(direct_map[6]!=direct_map[2] && direct_map[4]==-1 && direct_map[5]==-1);
    WorldBatchUpload *job=upload_world_batches_begin(&scene,bounds,textures,(RhiTexture){0},NULL,modes);
    assert(job && !upload_world_batches_step(&job,0,&sliced,&count,sliced_map));
    for(int step=1;step<=nd;step++) {
        assert(upload_world_batches_step(&job,1,&sliced,&count,sliced_map)==(step==nd));
        if(step<nd) {
            assert(job && !sliced && count==-99);
            for(int i=0;i<7;i++)assert(sliced_map[i]==-99);
        }
    }
    assert(!job && count==nd && !memcmp(direct_map,sliced_map,sizeof direct_map));
    for(int i=0;i<nd;i++) {
        assert_same_buffer(GL_ARRAY_BUFFER,direct[i].vbo,sliced[i].vbo);
        assert_same_buffer(GL_ELEMENT_ARRAY_BUFFER,direct[i].ibo,sliced[i].ibo);
        N2Batch a=direct[i],b=sliced[i];a.vbo=a.ibo=b.vbo=b.ibo=(RhiBuffer){0};
        assert(!memcmp(&a,&b,sizeof a));
    }
    render_batch_array_free(&direct,&nd);render_batch_array_free(&sliced,&count);
    /* On each partial stage, cancel and prove the latest emitted GL pair died.
     * Immediate GL failure must also cancel and leave complete outputs alone. */
    for(int stop=0;stop<4;stop++) {
        job=upload_world_batches_begin(&scene,bounds,textures,(RhiTexture){0},NULL,modes);assert(job);
        GLint vbo=0,ibo=0;
        for(int step=0;step<stop;step++)
            assert(!upload_world_batches_step(&job,1,&sliced,&count,NULL));
        if(stop) {
            glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&vbo);
            glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING,&ibo);
            assert(glIsBuffer((GLuint)vbo) && glIsBuffer((GLuint)ibo));
        }
        if(stop==2) {
            glEnable(0xdeadbeefu);
            assert(upload_world_batches_step(&job,1,&sliced,&count,NULL)==-1);
            assert(!job && !sliced && count==0);
        } else upload_world_batches_cancel(&job);
        assert(!job && !glIsBuffer((GLuint)vbo) && !glIsBuffer((GLuint)ibo));
        upload_world_batches_cancel(&job);
    }
    rhi_texture_destroy(t3);rhi_texture_destroy(t2);
    assert(glGetError()==GL_NO_ERROR);
}

/* Compare a standalone upload with the matching range in a shared page. */
static void assert_same_buffer_range(GLenum target, RhiBuffer standalone,
                                     RhiBuffer shared, size_t offset) {
    GLuint a=rhi_gl_buffer_name(standalone), b=rhi_gl_buffer_name(shared);
    GLint na=0, nb=0;
    glBindBuffer(target,a);glGetBufferParameteriv(target,GL_BUFFER_SIZE,&na);
    glBindBuffer(target,b);glGetBufferParameteriv(target,GL_BUFFER_SIZE,&nb);
    assert(na>0 && offset<=(size_t)nb && (size_t)na<=(size_t)nb-offset);
    void *pa=malloc((size_t)na),*pb=malloc((size_t)na);assert(pa && pb);
    glBindBuffer(target,a);glGetBufferSubData(target,0,na,pa);
    glBindBuffer(target,b);glGetBufferSubData(target,(GLintptr)offset,na,pb);
    assert(!memcmp(pa,pb,(size_t)na));free(pa);free(pb);
}

static void test_packed_batches(void) {
    enum { N=8 };
    N2Mesh meshes[N]={{0}};N2Scene scene={meshes,N,N};
    float verts[N][15],bounds[N][4];uint16_t indices[3]={0,1,2};
    unsigned char colors[N][12],modes[N]={0};
    RhiTexture tex=test_texture(),textures[N];int direct_map[N],packed_map[N];
    const float triangle[15]={0,0,0,0,0,4,0,0,1,0,0,4,0,0,1};
    for(int i=0;i<N;i++) {
        memcpy(verts[i],triangle,sizeof triangle);memset(colors[i],i+20,12);
        for(int v=0;v<3;v++)verts[i][v*5]+=(float)i*300;
        bounds[i][0]=(float)i*300;bounds[i][1]=0;
        bounds[i][2]=bounds[i][0]+4;bounds[i][3]=4;
        meshes[i].verts=verts[i];meshes[i].idx=indices;meshes[i].vcol=colors[i];
        meshes[i].nverts=3;meshes[i].nidx=3;meshes[i].cat=N2_ROAD;
        meshes[i].texkey=3;textures[i]=tex;packed_map[i]=-99;
    }
    meshes[3].prop_id=1; /* Mutable geometry keeps its own buffers. */
    N2Batch *direct=NULL,*packed=NULL;int count=-99;
    int nd=upload_world_batches(&scene,bounds,textures,(RhiTexture){0},&direct,NULL,direct_map,modes);
    assert(nd==N);
    WorldBatchUpload *job=upload_world_batches_begin(&scene,bounds,textures,(RhiTexture){0},NULL,modes);
    assert(job && !upload_world_batches_packed_step(&job,0,&packed,&count,packed_map));
    assert(!upload_world_batches_packed_step(&job,3,&packed,&count,packed_map));
    assert(job && !packed && count==-99);
    for(int i=0;i<N;i++)assert(packed_map[i]==-99);
    assert(!upload_world_batches_packed_step(&job,3,&packed,&count,packed_map));
    assert(job && !packed && count==-99);
    for(int i=0;i<N;i++)assert(packed_map[i]==-99);
    assert(upload_world_batches_packed_step(&job,3,&packed,&count,packed_map)==1);
    assert(!job && count==nd && !memcmp(direct_map,packed_map,sizeof direct_map));
    for(int i=0;i<N;i++) {
        int a=direct_map[i],b=packed_map[i];
        assert_same_buffer_range(GL_ARRAY_BUFFER,direct[a].vbo,packed[b].vbo,packed[b].vertex_offset);
        assert_same_buffer_range(GL_ELEMENT_ARRAY_BUFFER,direct[a].ibo,packed[b].ibo,
                                 (size_t)packed[b].first_index*sizeof(uint16_t));
        const N2Batch *x=direct+a,*y=packed+b;
        assert(x->index_count==y->index_count && x->texkey==y->texkey && x->tex.id==y->tex.id);
        assert(x->unresolved==y->unresolved && x->wettable==y->wettable && x->drawmode==y->drawmode);
        assert(x->nmesh==y->nmesh && x->emit_idx==y->emit_idx && x->nprops==y->nprops);
        assert(!memcmp(x->scen_count,y->scen_count,sizeof x->scen_count));
        assert(!memcmp(x->bbox_min,y->bbox_min,sizeof x->bbox_min));
        assert(!memcmp(x->bbox_max,y->bbox_max,sizeof x->bbox_max));
        for(int j=0;j<x->nprops;j++) {
            assert(x->props[j].mesh==y->props[j].mesh && x->props[j].vertex==y->props[j].vertex);
            assert(x->props[j].revision==y->props[j].revision);
        }
    }
    N2Batch *p0=&packed[packed_map[0]],*p1=&packed[packed_map[1]],*p2=&packed[packed_map[2]];
    N2Batch *prop=&packed[packed_map[3]],*p4=&packed[packed_map[4]],*p5=&packed[packed_map[5]];
    N2Batch *p6=&packed[packed_map[6]],*p7=&packed[packed_map[7]];
    assert(p0->buffer_refs && p0->buffer_refs==p1->buffer_refs && p1->buffer_refs==p2->buffer_refs);
    assert(p0->vbo.id==p1->vbo.id && p0->ibo.id==p2->ibo.id);
    assert(p1->vertex_offset && p1->first_index && p2->vertex_offset>p1->vertex_offset);
    assert(!prop->buffer_refs && !prop->vertex_offset && !prop->first_index);
    assert(p4->buffer_refs && p4->buffer_refs==p5->buffer_refs && p4->buffer_refs!=p0->buffer_refs);
    assert(p6->buffer_refs && p6->buffer_refs==p7->buffer_refs && p6->buffer_refs!=p4->buffer_refs);
    render_batch_array_free(&direct,&nd);

    /* Cancel an upload and inject an allocation error after a completed page.
     * No partial output may escape and all earlier page handles must die. */
    for(int failure=0;failure<2;failure++) {
        N2Batch *out=NULL;int n=-99;
        job=upload_world_batches_begin(&scene,bounds,textures,(RhiTexture){0},NULL,modes);assert(job);
        assert(!upload_world_batches_packed_step(&job,6,&out,&n,NULL));
        assert(job && !out && n==-99);
        GLint vbo=0,ibo=0;glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&vbo);
        glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING,&ibo);
        assert(glIsBuffer((GLuint)vbo) && glIsBuffer((GLuint)ibo));
        if(failure) {
            glEnable(0xdeadbeefu);
            assert(upload_world_batches_packed_step(&job,3,&out,&n,NULL)==-1);
            assert(!job && !out && n==-99);
        } else upload_world_batches_cancel(&job);
        assert(!job && !glIsBuffer((GLuint)vbo) && !glIsBuffer((GLuint)ibo));
        upload_world_batches_cancel(&job);
    }

    /* A page stays alive until its last referencing batch is retired. */
    WorldResident *r=calloc(1,sizeof *r);assert(r);
    r->resources.ordinary=packed;r->resources.ordinary_count=count;
    GLuint vbo[N],ibo[N];
    for(int i=0;i<N;i++) {
        vbo[i]=rhi_gl_buffer_name(packed[i].vbo);ibo[i]=rhi_gl_buffer_name(packed[i].ibo);
        assert(glIsBuffer(vbo[i]) && glIsBuffer(ibo[i]));
    }
    for(int left=N-1;left>=0;left--) {
        assert(world_resident_retire_step(&r,1)==(left==0));
        for(int i=0;i<N;i++) {
            int alive=0;
            for(int j=0;j<left;j++)if(vbo[i]==vbo[j])alive=1;
            assert(!!glIsBuffer(vbo[i])==alive);
            alive=0;
            for(int j=0;j<left;j++)if(ibo[i]==ibo[j])alive=1;
            assert(!!glIsBuffer(ibo[i])==alive);
        }
        if(left)assert(r && r->resources.ordinary_count==left);
        else assert(!r);
    }
    rhi_texture_destroy(tex);assert(glGetError()==GL_NO_ERROR);
}

/* A batch is "missing art" only when EVERY member asked for a texture. The old
   gate read the FIRST member's texkey, so in a cell that mixes an authored
   untextured mesh with one whose texture failed to resolve, whether the whole
   batch drew or vanished depended on sort order. No shipped bundle produces
   such a mix today (measured: 68 wholly-unresolved batches across five, zero
   mixed), which is exactly why this needs a fixture rather than a screenshot. */
static void test_unresolved_batch_needs_every_member(void) {
    const float triangle[15]={0,0,0,0,0, 4,0,0,1,0, 0,4,0,0,1};
    uint16_t indices[3]={0,1,2};
    /* `untex` picks WHICH member is the authored-untextured one, because the old
       rule read the first member in sort order -- so the bug only shows when the
       named member happens to sort first. Both orders must give the same answer. */
    for (int untex = -1; untex < 2; untex++) {
        N2Mesh meshes[2]={{0}}; N2Scene scene={meshes,2,2};
        float verts[2][15],bounds[2][4]; unsigned char colors[2][12];
        unsigned char modes[2]={0};
        RhiTexture textures[2]={{0},{0}};      /* neither resolved to a texture */
        for (int i=0;i<2;i++) {
            memcpy(verts[i],triangle,sizeof triangle); memset(colors[i],i+20,12);
            bounds[i][0]=bounds[i][1]=0; bounds[i][2]=bounds[i][3]=4;
            meshes[i].verts=verts[i]; meshes[i].idx=indices; meshes[i].vcol=colors[i];
            meshes[i].nverts=3; meshes[i].nidx=3; meshes[i].cat=N2_ROAD;
            meshes[i].mat_exact=0;             /* same material group -> one batch */
            meshes[i].texkey=0x1000u+(uint32_t)i;
        }
        if (untex >= 0) meshes[untex].texkey=0;   /* -1 = nobody, wholly unresolved */
        N2Batch *bat=NULL; int map[2];
        int n=upload_world_batches(&scene,bounds,textures,(RhiTexture){0},&bat,NULL,map,modes);
        assert(n==1 && map[0]==map[1]);        /* they really do share a batch */
        assert(!bat[0].tex.id);
        assert(bat[0].unresolved == (untex >= 0 ? 0 : 1));
        render_batch_array_free(&bat,&n);
    }
    /* and a batch that DID resolve is never "missing art" */
    {
        N2Mesh meshes[1]={{0}}; N2Scene scene={meshes,1,1};
        float verts[15],bounds[1][4]; unsigned char colors[12]={0};
        unsigned char modes[1]={0}; RhiTexture textures[1]={test_texture()};
        memcpy(verts,triangle,sizeof triangle);
        bounds[0][0]=bounds[0][1]=0; bounds[0][2]=bounds[0][3]=4;
        meshes[0].verts=verts; meshes[0].idx=indices; meshes[0].vcol=colors;
        meshes[0].nverts=3; meshes[0].nidx=3; meshes[0].cat=N2_ROAD;
        meshes[0].texkey=0x2000u;
        N2Batch *bat=NULL; int map[1];
        int n=upload_world_batches(&scene,bounds,textures,(RhiTexture){0},&bat,NULL,map,modes);
        assert(n==1 && !bat[0].unresolved);
        render_batch_array_free(&bat,&n);rhi_texture_destroy(textures[0]);
    }
    assert(glGetError()==GL_NO_ERROR);
}

static void test_sliced_u16_limit(void) {
    N2Mesh meshes[3]={{0}};N2Scene scene={meshes,3,3};
    float bounds[3][4]={{0,0,4,4},{0,0,4,4},{0,0,4,4}};
    RhiTexture tex=test_texture(),textures[3]={tex,tex,tex};int map[3],counts[3]={40000,25535,3};
    uint16_t indices[3][3];
    for(int i=0;i<3;i++) {
        meshes[i].nverts=counts[i];meshes[i].nidx=3;meshes[i].cat=N2_ROAD;
        meshes[i].verts=calloc((size_t)counts[i]*5,sizeof(float));assert(meshes[i].verts);
        indices[i][0]=0;indices[i][1]=1;indices[i][2]=(uint16_t)(counts[i]-1);
        meshes[i].idx=indices[i];
    }
    WorldBatchUpload *job=upload_world_batches_begin(&scene,bounds,textures,(RhiTexture){0},NULL,NULL);
    N2Batch *out=NULL;int count=0;assert(job);
    assert(!upload_world_batches_step(&job,1,&out,&count,map));
    assert(upload_world_batches_step(&job,1,&out,&count,map)==1);
    assert(count==2 && map[0]==map[1] && map[2]!=map[0]);
    GLint bytes=0;uint16_t packed[6];
    glBindBuffer(GL_ARRAY_BUFFER,rhi_gl_buffer_name(out[map[0]].vbo));
    glGetBufferParameteriv(GL_ARRAY_BUFFER,GL_BUFFER_SIZE,&bytes);
    assert(bytes==65535*(int)sizeof(BatchedVertex));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,rhi_gl_buffer_name(out[map[0]].ibo));
    glGetBufferSubData(GL_ELEMENT_ARRAY_BUFFER,0,sizeof packed,packed);
    assert(packed[2]==39999 && packed[3]==40000 && packed[5]==65534);
    render_batch_array_free(&out,&count);

    /* A full 65,535-vertex run stays dedicated even with another run in
     * the same step. A page's byte cap includes the index data as well. */
    job=upload_world_batches_begin(&scene,bounds,textures,(RhiTexture){0},NULL,NULL);
    assert(job && upload_world_batches_packed_step(&job,3,&out,&count,map)==1);
    assert(count==2 && !out[0].buffer_refs && !out[1].buffer_refs);
    render_batch_array_free(&out,&count);
    for(int i=1;i<3;i++) {
        bounds[i][0]=300.0f*i;
        bounds[i][2]=bounds[i][0]+4;
    }
    job=upload_world_batches_begin(&scene,bounds,textures,(RhiTexture){0},NULL,NULL);
    assert(job && upload_world_batches_packed_step(&job,3,&out,&count,map)==1);
    assert(count==3 && !out[map[0]].buffer_refs);
    assert(out[map[1]].buffer_refs && out[map[1]].buffer_refs==out[map[2]].buffer_refs);
    assert(out[map[2]].first_index==3 && out[map[2]].vertex_offset==25535*sizeof(BatchedVertex));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,rhi_gl_buffer_name(out[map[1]].ibo));
    glGetBufferSubData(GL_ELEMENT_ARRAY_BUFFER,0,sizeof packed,packed);
    assert(packed[2]==25534 && packed[3]==0 && packed[5]==2);
    render_batch_array_free(&out,&count);rhi_texture_destroy(tex);
    for(int i=0;i<3;i++)free(meshes[i].verts);
}

static void test_incremental_retirement(void) {
    for(int steps=1;steps<=5;steps++) {
        WorldResident *r=calloc(1,sizeof *r);assert(r);
        r->resources.ordinary_count=2;
        r->resources.ordinary=calloc(2,sizeof *r->resources.ordinary);
        r->world.scene.count=2;r->world.vista.count=1;
        r->world.scene.meshes=calloc(2,sizeof *r->world.scene.meshes);
        r->world.vista.meshes=calloc(1,sizeof *r->world.vista.meshes);
        assert(r->resources.ordinary && r->world.scene.meshes && r->world.vista.meshes);
        GLuint ids[2]={0,0};
        for(int i=0;i<2;i++) {
            r->resources.ordinary[i].vbo=rhi_buffer_create(
                &(RhiBufferDesc){RHI_BUFFER_VERTEX,RHI_UPDATE_STATIC,4,ids});
            ids[i]=rhi_gl_buffer_name(r->resources.ordinary[i].vbo);
            r->world.scene.meshes[i].verts=malloc(4);
            r->world.scene.meshes[i].idx=malloc(2);
            r->world.scene.meshes[i].vcol=malloc(4);
        }
        r->world.vista.meshes[0].verts=malloc(4);
        assert(!world_resident_retire_step(&r,0));
        assert(!world_resident_retire_step(&r,1));
        assert(r->resources.ordinary_count==1 && r->world.scene.count==2);
        assert(glIsBuffer(ids[0]) && !glIsBuffer(ids[1]));
        /* Cancel after every partial stage, including partially freed CPU
         * meshes, or finish all two batches and three meshes in five calls. */
        for(int call=2;call<=steps;call++)
            assert(world_resident_retire_step(&r,1)==(call==5));
        if(steps<5) {assert(r);world_resident_free(r);r=NULL;}
        else assert(!r);
        assert(!glIsBuffer(ids[0]) && !glIsBuffer(ids[1]));
        assert(world_resident_retire_step(&r,1));
    }
}

/* The contrast-only reject rule discarded 17 of the 21 textures it caught on
   STREAML4RA -- neon shop signs, a letter panel, a badge, a roof tile -- and
   those signs then rendered without a face. n2_tex_noise must keep rejecting a
   mis-decoded surface while keeping high-contrast art. The bar fixtures use a
   4-pixel bar so x and x+4 -- the contrast term's own sample pair -- always
   straddle an edge: all three fixtures trip that term, so only the hue and
   palette terms decide the verdict. */
static void test_noise_rejects_only_mis_decodes(void) {
    enum { W = 64, H = 64 };
    static unsigned char px[W*H*3];
    N2Tex t = {0}; t.w = W; t.h = H; t.rgb = px;

    /* A wrong swizzle: every channel independent, so edges have no shared
       direction and the palette is huge. */
    unsigned seed = 12345u;
    for (int i = 0; i < W*H*3; i++) { seed = seed*1103515245u + 12345u; px[i] = (unsigned char)(seed >> 16); }
    assert(n2_tex_noise(&t));

    /* Sign art: hard black/white vertical bars on the sample stride. Maximum
       contrast, but every edge moves all three channels the same way and the
       palette is two colours. */
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            unsigned char v = (unsigned char)(((x >> 2) & 1) ? 250 : 5);
            unsigned char *p = px + ((long)y*W + x)*3;
            p[0] = p[1] = p[2] = v;
        }
    assert(!n2_tex_noise(&t));

    /* Coloured sign art (a neon letter on black): still one hue direction. */
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int on = ((x >> 2) & 1);
            unsigned char *p = px + ((long)y*W + x)*3;
            p[0] = (unsigned char)(on ? 255 : 0);
            p[1] = (unsigned char)(on ? 210 : 2);
            p[2] = (unsigned char)(on ?  40 : 0);
        }
    assert(!n2_tex_noise(&t));
}

/* The chunk before the records names the pack. The tail of its path looks like
   a record name; reading it as one must not cost the first record. */
static void test_keys_survive_pack_path(void) {
    unsigned char h[8 + 0x7c + 8 + 2 * 0x7c];
    memset(h, 0, sizeof h);
    u32(h, 0x33310001u); u32(h + 4, 0x7c);
    memcpy(h + 8 + 0x40, "TRACKS\\PACK_0123456789ABCDEF.TPK", 32);
    unsigned char *rec = h + 8 + 0x7c;
    u32(rec, 0x33310004u); u32(rec + 4, 2 * 0x7c); rec += 8;
    for (uint32_t i = 0; i < 2; i++, rec += 0x7c) {
        memcpy(rec + 0x0c, "WALL", 4);
        u32(rec + 0x24, KEY + i);
    }
    N2TpkBlk block = {0, (long)sizeof h, 0};
    N2Tpk pack = {&block, 1};
    uint32_t keys[8];
    assert(n2_tpk_keys(h, pack, keys, 8) == 2);
    assert(keys[0] == KEY && keys[1] == KEY + 1);
    assert(n2_tpk_keys(h, pack, keys, 1) == 1 && keys[0] == KEY);
    /* A record chunk that claims more than the block holds is not read. */
    u32(h + 8 + 0x7c + 4, 0x7fffffffu);
    assert(n2_tpk_keys(h, pack, keys, 8) <= 8);
}

int main(void) {
    test_keys_survive_pack_path();
    char root[]="build/world-texture-XXXXXX";assert(mkdtemp(root));
    char tracks[160],global[160],region[192],common[192],master[192];
    snprintf(tracks,sizeof tracks,"%s/TRACKS",root);
    snprintf(global,sizeof global,"%s/GLOBAL",root);
    assert(!mkdir(tracks,0700)&&!mkdir(global,0700));
    snprintf(region,sizeof region,"%s/STREAMTEST.BUN",tracks);
    snprintf(common,sizeof common,"%s/InGameCommon.bun",global);
    snprintf(master,sizeof master,"%s/master-fixture.bun",root);
    /* Texture-only fixtures have no collision table or polygons. */
    assert(world_collision_init_source(WCOLLISION_LEGACY));
    assert(SDL_Init(SDL_INIT_VIDEO)==0);
    main_thread=SDL_ThreadID();
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,1);
    SDL_Window *win=SDL_CreateWindow("world-texture-test",0,0,32,32,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN);
    assert(win);SDL_GLContext ctx=SDL_GL_CreateContext(win);assert(ctx);
    test_texture_generation_retirement();
    test_noise_rejects_only_mis_decodes();
    test_resident_resource_cleanup();
    test_sliced_batches();
    test_packed_batches();
    test_sliced_collision();
    test_unresolved_batch_needs_every_member();
    test_sliced_u16_limit();
    test_incremental_retirement();
    test_sliced_resident_textures(master);
    test_staged_upload_budget(master);
    test_loc4_dxt_stage();
    /* No regional match: common supplies exact key, RGBA and draw mode once. */
    write_tpk(region,KEY+1,1);write_tpk(common,KEY,0);
    run_case(tracks,NULL,1,0,0,0);
    run_case(tracks,NULL,1,0,1,0);
    write_tpk(common,N2_TEX_SFX_FLARE_GLOWA,0);run_case(tracks,NULL,1,0,2,0);
    write_tpk(common,KEY,0);
    /* A decoded noisy region image must still let the common image win. */
    write_noise_tpk(region,KEY);run_case(tracks,NULL,1,0,0,0);
    /* Existing region and master matches must win over the common red image. */
    write_tpk(region,KEY,1);
    test_vista_modes(region);
    test_stage_allocation_failure(region);
    test_stage_cancel(region);
    test_failed_upload_retry(region);
    /* A district swap rebuilds the same keys: the second build must reuse the
       first build's GL name (no re-decode, no re-upload, no second copy in
       VRAM), and the name must outlive the resident that first requested it
       until the cache itself is cleared. */
    GLuint first=test_resident_resource_build(region);
    assert(glIsTexture(first)); /* verify ownership BEFORE a new name can be reused */
    GLuint again=test_resident_resource_build(region);
    assert(first && first==again && glIsTexture(first));
    test_cache_snapshot_clear(region);
    world_texture_cache_clear();
    assert(!glIsTexture(first));
    run_case(tracks,NULL,1,1,0,0);
    write_tpk(region,KEY+1,1);write_tpk(master,KEY,1);run_case(tracks,master,1,1,0,0);
    /* Common in region A must not preempt the existing region-B vista copy. */
    run_case(tracks,master,1,1,1,1);
    /* A present but unrelated common library must not invent a match. */
    write_tpk(common,KEY+2,0);run_case(tracks,NULL,0,0,0,0);
    /* A TPK-only unrelated region must not change the old source policy. */
    run_case(tracks,master,0,0,0,1);
    assert(!unlink(common));run_case(tracks,NULL,0,0,0,0);
    assert(!unlink(region)&&!unlink(master));
    assert(!rmdir(tracks)&&!rmdir(global)&&!rmdir(root));
    SDL_GL_DeleteContext(ctx);SDL_DestroyWindow(win);SDL_Quit();
    puts("world_texture_test: PASS");return 0;
}

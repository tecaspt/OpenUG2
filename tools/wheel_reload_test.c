/* Exercise the production transaction without a window or game assets.
 * Parser/upload boundaries inject failures; scene preparation and teardown run
 * normally. Include main.c to reach its shared static wheel loader. */
#include "render.h"
#include "rhi_gl.h"   /* before the stubs below rename its functions */
#include <assert.h>

static int test_stage, live_buffers, live_textures;
static int test_body_kit;
static int test_real_assets;
static GLuint next_handle = 1;
static unsigned char handles[65536];
static GLuint new_handle(int type) {
    assert(next_handle < sizeof handles);
    handles[next_handle] = (unsigned char)type;
    if (type == 1) live_buffers++; else live_textures++;
    return next_handle++;
}
static void drop_handle(GLuint id, int type) {
    if (!id) return;
    assert(id < next_handle && handles[id] == type);
    handles[id] = 0;
    if (type == 1) live_buffers--; else live_textures--;
}
static int test_load_car(const unsigned char *d, long len, N2Scene *s,
                         const uint32_t *keys, int nk, const N2CarConfig *cfg) {
    if(test_real_assets)return n2_load_car(d,len,s,keys,nk,cfg);
    (void)d; (void)len; (void)keys; (void)nk;
    s->count = s->cap = 2;
    s->meshes = calloc(2, sizeof *s->meshes);
    for (int i = 0; i < 2; i++) {
        N2Mesh *m = &s->meshes[i];
        const float v[] = {-1,0,-1,0,0, 1,0,-1,1,0, 1,0,1,1,1, -1,0,1,0,1};
        const uint16_t idx[] = {0,1,2,0,2,3};
        m->verts = malloc(sizeof v); memcpy(m->verts, v, sizeof v);
        m->idx = malloc(sizeof idx); memcpy(m->idx, idx, sizeof idx);
        m->nverts = 4; m->nidx = 6; m->texkey = 7;
        m->tierid = test_stage == 2 ? 0 : 1;
        m->vkind = test_stage == 3 ? 0 : 2; m->vnum = cfg->hood_style;
        if(test_body_kit) {
            m->cat=N2_CAR_BODY;m->texkey=8;m->famkey=test_stage==2?99:42;
            m->vkind=test_stage==3?0:1;m->vnum=cfg->body_kit;
            m->verts[1]=m->verts[6]=-.5f;m->verts[11]=m->verts[16]=.5f;
        }
        if (test_stage == 4) memset(m->verts, 0, sizeof v);
    }
    return test_stage == 1 ? 0 : s->count; /* partial parse must be released */
}
static int test_load_car_colored(const unsigned char *d, long len, N2Scene *s,
                                const uint32_t *keys, int nk,
                                const N2CarConfig *cfg, int prelight) {
    if (test_real_assets)
        return n2_load_car_colored(d,len,s,keys,nk,cfg,prelight);
    return test_load_car(d,len,s,keys,nk,cfg);
}
static int test_load_texture(const unsigned char *d, long len, uint32_t key, N2Tex *t) {
    if(test_real_assets)return n2_load_car_tex_by_key(d,len,key,t);
    (void)d; (void)len; (void)key;
    t->w = t->h = 1;
    t->rgb = malloc(3); memset(t->rgb, 127, 3);
    return test_stage != 5; /* partial decode must also be released */
}
static void test_free_scene_gpu(GpuMesh *gm, int n);
static GpuMesh *test_upload_scene(N2Scene *s) {
    if (test_stage == 6) return NULL;
    GpuMesh *gm = calloc(s->count, sizeof *gm);
    for (int i = 0; i < s->count; i++) {
        gm[i].vbo.id = new_handle(1); gm[i].nbo.id = new_handle(1);
        if (test_stage != 7) gm[i].ibo.id = new_handle(1);
    }
    /* The device runs out part-way: upload_scene releases what it made. */
    if (test_stage == 8) { test_free_scene_gpu(gm, s->count); return NULL; }
    return gm;
}
static void test_free_scene_gpu(GpuMesh *gm, int n) {
    if (!gm) return;
    for (int i = 0; i < n; i++) {
        drop_handle(gm[i].vbo.id, 1); drop_handle(gm[i].nbo.id, 1); drop_handle(gm[i].ibo.id, 1);
    }
    free(gm);
}
static RhiTexture test_upload_texture(const N2Tex *t) {
    (void)t;
    if (test_stage == 9) return (RhiTexture){0};
    RhiTexture made = {new_handle(2)};
    /* An upload the device rejects: the texture is released, {0} returned. */
    if (test_stage == 10) { drop_handle(made.id, 2); return (RhiTexture){0}; }
    return made;
}
static void test_destroy_texture(RhiTexture t) {
    drop_handle(t.id, 2);
}
static GLuint test_texture_name(RhiTexture t) {
    return t.id;   /* simulated: there is no GL texture behind the handle */
}
static void test_tex_parameter(GLenum target, GLenum name, GLint value) {
    (void)target; (void)name; (void)value;
}
static UG2Params wheel_draw_params;
static int wheel_draws;
static void capture_wheel_draw(const RProg *rp,GpuMesh *mesh,RhiTexture tex,int mode) {
    (void)mesh; (void)tex; (void)mode;
    wheel_draw_params=*rp->p;
    wheel_draws++;
}
#define render_wheel_mesh capture_wheel_draw
#define n2_load_car test_load_car
#define n2_load_car_colored test_load_car_colored
#define n2_load_car_tex_by_key test_load_texture
#define upload_scene test_upload_scene
#define free_scene_gpu test_free_scene_gpu
#define upload_tpk_texture_to_gpu test_upload_texture
#define upload_tex test_upload_texture
#define upload_tpk_keyed(key, name, t) test_upload_texture(t)
#define upload_tex_keyed(key, name, t) test_upload_texture(t)
#define rhi_texture_destroy test_destroy_texture
#define rhi_gl_texture_name test_texture_name
#define render_texture_clamp(t) ((void)(t))   /* simulated textures have no sampler */
#define glTexParameteri test_tex_parameter
#define main openug_application_main
#include "../src/main.c"
#undef main
#undef render_wheel_mesh

static void test_wheel_support(void) {
    GpuMesh wheel[]={
        {.nidx=6,.cat=N2_CAR_TIRE,.car_material=N2_MAT_MAGGUNMETAL},
        {.nidx=6,.cat=N2_CAR_BODY,.car_material=N2_MAT_RUBBER},
        {.nidx=6,.cat=N2_CAR_TIRE,.car_material=N2_MAT_INTERIOR}
    };
    /* With just one support slice present only the other is borrowed. */
    for(int mask=0;mask<4;mask++){
        wheel[1].nidx=(mask&1)?6:0;
        wheel[2].nidx=(mask&2)?6:0;
        assert(wheel_has_support(wheel,3,N2_CAR_TIRE)==!!(mask&1));
        assert(wheel_has_support(wheel,3,N2_CAR_INTERIOR)==!!(mask&2));
    }
    wheel[0].car_material=N2_MAT_ALUMINUM;
    assert(!wheel_support(&wheel[0]));
    wheel[0].car_material=0;
    assert(wheel_support(&wheel[0])==N2_CAR_TIRE);
    wheel[0].cat=N2_CAR_INTERIOR;
    assert(wheel_support(&wheel[0])==N2_CAR_INTERIOR);
}

static void test_wheel_lighting(void) {
    const uint32_t metal=N2_MAT_MAGGUNMETAL;
    ClMaterial materials[]={{.hash=metal,.f={1,.25f}},{.hash=123,.f={1,.75f}}};
    ClData previous=g_cfx;
    int was_on=g_cfx_on,was_loaded=g_cfx_loaded;
    g_cfx=(ClData){.mats=materials,.nmats=2};
    g_cfx_on=g_cfx_loaded=1;
    CdPaint paint={.rgb={0,255,0},.material=123,.gloss=77};
    GpuMesh face={.car_material=metal,.car_material_flags=N2_CAR_MAT_GATES};
    const float identity[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    const float eye[]={2,3,4},silver[]={.85f,.88f,.92f};
    const UG2Params initial={.uAlpha=.75f,.uPoolOn=1,.uColor={1,1,1}};
    UG2Params params=initial;
    RProg rp={.p=&params};
    for(int i=0;i<6;i++) {
        if(i==2)paint.material=456;       /* missing paint material */
        if(i==3)face.cbo.id=1;           /* prelit */
        if(i==4){face.cbo.id=0;g_cfx_on=0;}
        if(i==5){g_cfx_on=1;face.car_material=N2_MAT_RUBBER;}
        wheel_draws=0;
        road_wheel_draw(&rp,&face,(RhiTexture){1},N2_DRAW_OPAQUE,identity,identity,eye,i?&paint:NULL,silver);
        assert(wheel_draws==1 && !memcmp(&params,&initial,sizeof params));
        assert(wheel_draw_params.uCarModel==(i<3?1.f:0.f));
        if(i<3)assert(wheel_draw_params.uCarMat[0][0]==(i==1?.75f:.25f));
        if(i==0 || i==5) {
            assert(wheel_draw_params.uRimTint==0);
            assert(!memcmp(wheel_draw_params.uColor,initial.uColor,sizeof initial.uColor));
        } else {
            assert(wheel_draw_params.uRimTint==1 && wheel_draw_params.uColor[1]==1);
            assert(wheel_draw_params.uColor[0]==0 && wheel_draw_params.uColor[2]==0);
            assert(wheel_draw_params.uAlpha==77/255.f);
        }
    }
    g_cfx=previous;g_cfx_on=was_on;g_cfx_loaded=was_loaded;
}

/* Optional local-data census; GPU handles remain simulated, no window needed. */
static void car_archive_path(char *path, size_t cap, const char *root, const char *name, const char *archive) {
    int n = snprintf(path, cap, "%s/CARS/%s/%s", root, name, archive);
    if (n < 0 || (size_t)n >= cap) {
        fprintf(stderr, "car census: archive path too long\n");
        abort();
    }
}

static void test_kit_archive(const char *root,const char *name) {
    char path[1024];long len=0,tlen=0;
    car_archive_path(path,sizeof path,root,name,"GEOMETRY.BIN");
    unsigned char *data=n2_read_file(path,&len);assert(data);
    car_archive_path(path,sizeof path,root,name,"TEXTURES.BIN");
    unsigned char *tex=n2_read_file(path,&tlen);assert(tex);
    uint32_t keys[512],cached[128];RhiTexture cached_tex[128];int ncached=0,first_cache=0;
    int nk=n2_car_tex_keys(tex,tlen,keys,512),kits[100];
    int n=n2_car_variant_numbers(data,len,1,kits,100);
    if(!n || kits[0]!=0) {
        assert(n<100);
        memmove(kits+1,kits,(size_t)n*sizeof *kits);kits[0]=0;n++;
    }
    test_real_assets=1;test_stage=0;
    BodyKitCandidate active={0};
    assert(n2_load_car(data,len,&active.scene,keys,nk,NULL)>0);
    for(int pass=0;pass<2;pass++) {
        for(int k=0;k<n;k++) {
            N2CarConfig cfg={.body_kit=kits[k]};BodyKitCandidate candidate={0};
            if(!prepare_body_kit(&candidate,data,len,keys,nk,&cfg,tex,tlen,
                                 &active.scene,cached,ncached,root, NULL, NULL, 0, NULL)) {
                fprintf(stderr,"KIT CENSUS FAILED %s KIT%02d\n",name,kits[k]);abort();
            }
            for(int j=0;j<candidate.ntextures;j++) {
                cached[ncached]=candidate.keys[j];cached_tex[ncached++]=candidate.textures[j];
            }
            candidate.ntextures=0;
            body_kit_release(&active);active=candidate;
            assert(live_buffers==active.scene.count*3 && live_textures==ncached);
        }
        if(!pass)first_cache=ncached;else assert(ncached==first_cache);
    }
    body_kit_release(&active);for(int i=0;i<ncached;i++)test_destroy_texture(cached_tex[i]);
    assert(!live_buffers && !live_textures);
    free(data);free(tex);test_real_assets=0;
    printf("KIT CENSUS PASS %s: %d kits, two complete cycles, %d cached textures, no growing handle count\n",name,n,ncached);
}

static void test_parts_archive(const char *root,const char *name) {
    char path[1024];long len=0,tlen=0;
    car_archive_path(path,sizeof path,root,name,"GEOMETRY.BIN");
    unsigned char *data=n2_read_file(path,&len);assert(data);
    car_archive_path(path,sizeof path,root,name,"TEXTURES.BIN");
    unsigned char *tex=n2_read_file(path,&tlen);assert(tex);
    uint32_t keys[512];int nk=n2_car_tex_keys(tex,tlen,keys,512);
    test_real_assets=1;test_stage=0;
    N2Scene stock={0};assert(n2_load_car(data,len,&stock,keys,nk,NULL)>0);
    static N2PartMenu menus[N2_PART_COUNT];n2_mod_catalog(root,data,len,&stock,menus);
    N2CarConfig mixed={0};int count=0;
    for(int p=0;p<N2_PART_COUNT;p++)for(int o=1;o<menus[p].count;o++) {
        N2CarConfig cfg={0};cfg.parts[p]=menus[p].options[o].value;
        BodyKitCandidate candidate={0};next_handle=1;
        if(!prepare_body_kit(&candidate,data,len,keys,nk,&cfg,tex,tlen,&stock,NULL,0,root, NULL, NULL, 0, NULL)) {
            fprintf(stderr,"PART CENSUS FAILED %s %s %s (%d)\n",name,n2_part_labels[p],menus[p].options[o].label,cfg.parts[p]);abort();
        }
        /* Every other local selection remains stock. Exhaust attachment may
         * move with a rear bumper, but its style must remain unchanged. */
        for(int i=0;i<candidate.scene.count;i++) {
            N2Mesh *m=candidate.scene.meshes+i;
            if(m->car_part && m->car_part!=p+1)assert(m->vnum==0);
        }
        mixed.parts[p]=cfg.parts[p];count++;
        body_kit_release(&candidate);assert(!live_buffers && !live_textures);
    }
    for(int pass=0;pass<2;pass++) {
        BodyKitCandidate candidate={0};next_handle=1;
        if(!prepare_body_kit(&candidate,data,len,keys,nk,&mixed,tex,tlen,&stock,NULL,0,root, NULL, NULL, 0, NULL)) {
            fprintf(stderr,"MIXED PARTS FAILED %s\n",name);abort();
        }
        N2CarConfig reset={0};BodyKitCandidate restored={0};
        assert(prepare_body_kit(&restored,data,len,keys,nk,&reset,tex,tlen,
                               &candidate.scene,NULL,0,root, NULL, NULL, 0, NULL));
        body_kit_release(&restored);
        body_kit_release(&candidate);assert(!live_buffers && !live_textures);
    }
    n2_free_scene(&stock);free(data);free(tex);test_real_assets=0;
    printf("PART CENSUS PASS %s: %d independent choices, mixed assembly and stock restoration\n",name,count);fflush(stdout);
}

static void test_car_switch_archive(const char *root) {
    char cars[64][64];int selected=0;
    int count=res_list_cars(root,cars,64,"",&selected);assert(count>0);
    long len=0;unsigned char *global=load_global_car_data(root,&len);assert(global && len>0);
    test_real_assets=1;test_stage=0;int factory=0,shared_windows=0,traffic=0;
    for(int i=0;i<count;i++) {
        next_handle=1;CarSwitchCandidate candidate={0};
        assert(prepare_car_switch(&candidate,root,cars[i],NULL));
        int plates=0;
        for(int m=0;m<candidate.scene.count;m++)if(candidate.scene.meshes[m].car_material==N2_MAT_LICENSEPLATE) {
            N2Mesh *mesh=candidate.scene.meshes+m;int bound=0;
            for(int t=0;t<candidate.ntextures;t++)if(candidate.tex_keys[t]==mesh->texkey)bound=1;
            assert(mesh->texkey==N2_TEX_LICENSEPLATE && bound && mesh->car_mount==N2_MOUNT_BODY);
            for(int v=0;v<mesh->nverts;v++) {
                const float *p=mesh->verts+v*5;
                if(!strcmp(cars[i],"4DR_SEDAN02") || !strcmp(cars[i],"TAXI02"))assert(p[2]>.083f && p[2]<.229f);
                if(!strcmp(cars[i],"MINIVAN"))assert(p[2]>.279f && p[2]<.514f);
                if(!strcmp(cars[i],"PANELVAN"))assert(p[1]<-.068f && p[1]>-.518f);
            }
            plates++;
        }
        assert(plates==1);
        if(candidate.prelight)traffic++;
        if(candidate.prelight)for(int m=0;m<candidate.scene.count;m++)
            if(candidate.scene.meshes[m].cat==N2_CAR_GLASS){
                uint32_t key=candidate.scene.meshes[m].texkey;
                int bound=0;
                for(int t=0;t<candidate.ntextures;t++)if(candidate.tex_keys[t]==key)bound=1;
                assert(key==0x008a6835u && bound);
                shared_windows++;
            }
        if(candidate.prelight) {
            int skin=0,wheel_skin=0;
            for(int m=0;m<candidate.scene.count;m++) {
                N2Mesh *mesh=&candidate.scene.meshes[m];
                if(mesh->car_material!=0x19e0ecbeu && mesh->cat!=N2_CAR_TIRE)continue;
                assert(mesh->texkey && mesh->vcol);
                int bound=0;
                for(int t=0;t<candidate.ntextures;t++)if(candidate.tex_keys[t]==mesh->texkey)bound=1;
                assert(bound);
                if(mesh->cat==N2_CAR_TIRE)wheel_skin++;else skin++;
            }
            assert(skin && wheel_skin);
            BodyKitCandidate rebuilt={0};
            assert(prepare_body_kit(&rebuilt,candidate.data,candidate.len,
                candidate.keys,candidate.nkeys,&candidate.config,candidate.texdata,
                candidate.texlen,&candidate.scene,candidate.tex_keys,candidate.ntextures,root, NULL, NULL, 0, NULL));
            assert(rebuilt.scene.count==candidate.scene.count && rebuilt.ntextures==0);
            for(int m=0;m<rebuilt.scene.count;m++) {
                assert(!!rebuilt.scene.meshes[m].vcol==!!candidate.scene.meshes[m].vcol);
                assert(rebuilt.scene.meshes[m].texkey==candidate.scene.meshes[m].texkey);
            }
            body_kit_release(&rebuilt);
        }
        int stock=candidate.stock_wheel;
        assert(stock>=0 && stock<candidate.scene.count);
        assert(candidate.scene.meshes[stock].car_mount==N2_MOUNT_WHEEL);
        int from_global=0;
        VehicleWheelConfig expected=wheel_config_for(cars[i],&candidate.profile,global,len,&from_global);
        factory+=from_global;
        printf("CAR SWITCH %s stance=%s\n",cars[i],from_global?"factory":"body fallback");
        assert(fabsf(candidate.wheel.front_axle-expected.front_axle)<1e-6f);
        assert(fabsf(candidate.wheel.rear_axle-expected.rear_axle)<1e-6f);
        assert(fabsf(candidate.wheel.front_track-expected.front_track)<1e-6f);
        assert(fabsf(candidate.wheel.rear_track-expected.rear_track)<1e-6f);
        N2CarShapeAttr shape;
        if(n2_global_car_shape(global,len,cars[i],&shape))for(int k=0;k<4;k++){
            assert(candidate.wheel.visual_radius_scale[k]==1.f);
            assert(candidate.wheel.visual_width_scale[k]==1.f);
            assert(candidate.wheel.fitted_radius[k]==shape.wheel[k].radius);
            assert(candidate.wheel.fitted_mount_z[k]==shape.wheel[k].z);
        }
        /* Same car, zero travel: AI body bottom vs the Stage5 player body
           bottom. Only the tyre-mesh vs source radius may separate them. */
        CtCar contact;
        if(stage5_car_read(global,len,cars[i],&contact)) {
            float floor=car_body_floor(&candidate.scene,candidate.bb[2]),bottom=0;
            for(int k=0;k<4;k++)bottom+=(contact.mount[k][2]-contact.radius[k])*.25f;
            float ride=candidate.profile.ride;
            float player=-bottom+body_ride_height(ride,floor,0)-ride+floor;
            float ai=ai_body_ride(&candidate.profile,floor,&candidate.wheel,1)+floor;
            float drag=legacy_body_ride(body_ride_height(ride,floor,g_dbg.body_drop),&candidate.wheel,1)+floor;
            assert(fabsf(drag-ai)<1e-6f);
            printf("CAR SWITCH %s body bottom: AI %.3f player %.3f\n",cars[i],ai,player);
            assert(fabsf(ai-player)<.06f);
        }
        Stage1Drive untouched=g_stage1;
        publish_performance_source(candidate.has_physics?&candidate.physics:NULL,global,len,cars[i]);
        ResCar stock_air;
        float mph=stage2_car_read(global,len,cars[i],&stock_air)?stock_air.limit_mph:0;
        assert(g_shake_vmax==cam_shake_limit(mph));
        assert(!memcmp(&untouched,&g_stage1,sizeof untouched));
        if(!strcmp(cars[i],"CIVIC")||!strcmp(cars[i],"A3")){
            assert(g_dbg.perf_stock_available&&g_dbg.perf_mass==shape.mass_tonnes);
            assert(g_dbg.perf_radius[0]==shape.wheel[0].radius&&g_dbg.perf_width[2]==shape.wheel[2].width);
        }
        car_switch_release(&candidate);
        assert(!live_buffers && !live_textures);
    }
    printf("CAR SWITCH shared traffic windows: %d\n",shared_windows);
    assert(factory>0 && traffic>0 && shared_windows==traffic);test_real_assets=0;free(global);
    printf("CAR SWITCH PASS: all %d cars retain stock wheels and startup stance (%d factory); no leaked handles\n",count,factory);
}

static void test_vinyl_selection(void) {
    clear_car_vinyl();g_vinyl_data=calloc(1,1);g_vinyl_len=1;
    g_dbg.vinyl_count=2;g_dbg.vinyl_catalog_ready=1;
    g_vinyl_keys[0]=7;g_vinyl_keys[1]=8;test_stage=0;
    assert(select_car_vinyl(1));RhiTexture before=g_car_vinyl_tex;
    const int failures[]={5,9,10};
    for(int i=0;i<3;i++) {
        test_stage=failures[i];assert(!select_car_vinyl(2));
        assert(g_car_vinyl_tex.id==before.id && g_dbg.vinyl_current==1 && live_textures==1);
    }
    assert(!select_car_vinyl(-1) && !select_car_vinyl(3));
    test_stage=0;assert(select_car_vinyl(2));
    assert(g_car_vinyl_tex.id!=before.id && !handles[before.id] && live_textures==1);
    assert(select_car_vinyl(0) && !g_car_vinyl_tex.id && !live_textures);
    assert(select_car_vinyl(1));clear_car_vinyl();
    assert(!g_vinyl_data && !g_car_vinyl_tex.id && !g_dbg.vinyl_count &&
           !g_dbg.vinyl_catalog_ready && g_dbg.vinyl_request==-1 && !live_textures);
    puts("VINYL PASS: selection, replacement, removal, failed decode/upload rollback, car reset");
}

static void test_vinyl_archives(const char *root) {
    const char *cars[]={"MIATA","GOLF"};test_real_assets=1;test_stage=0;
    for(int c=0;c<2;c++) {
        clock_t start=clock();load_vinyl_catalog(root,cars[c]);
        assert(g_dbg.vinyl_count>1000 && g_dbg.vinyl_catalog_ready);
        for(int i=0;i<g_dbg.vinyl_count;i++)assert(g_vinyl_keys[i] && g_vinyl_names[i][0]);
        unsigned char *data=g_vinyl_data;load_vinyl_catalog(root,cars[c]);
        assert(data==g_vinyl_data); /* cached until the next car */
        assert(select_car_vinyl(1) && select_car_vinyl(g_dbg.vinyl_count));
        printf("VINYL ARCHIVE PASS %s: %d named entries, %.2f CPU seconds\n",
               cars[c],g_dbg.vinyl_count,(double)(clock()-start)/CLOCKS_PER_SEC);
        clear_car_vinyl();assert(!live_textures);
    }
    load_vinyl_catalog("/nonexistent-openug2-test-data","MISSING");
    assert(!g_dbg.vinyl_count && g_dbg.vinyl_catalog_ready && select_car_vinyl(0));
    clear_car_vinyl();test_real_assets=0;
}

/* Synthetic source sizes must affect only wheel geometry, never hubs/brakes. */
static void test_source_wheel_visual_fit(void) {
    unsigned char data[16+N2_GLOBAL_CAR_STRIDE]={0};
    uint32_t tag=0x34600,bytes=sizeof data-8;memcpy(data,&tag,4);memcpy(data+4,&bytes,4);memset(data+8,0x11,8);
    unsigned char *row=data+16;strcpy((char*)row,"FITCAR");strcpy((char*)row+0x40,"CARS\\FITCAR\\GEOMETRY.BIN");
    float value;
#define FIT_F(at,v) do{value=(v);memcpy(row+(at),&value,4);}while(0)
    FIT_F(0x220,1);FIT_F(0x224,4);FIT_F(0x228,2);FIT_F(0x22c,1.5f);
    FIT_F(0x230,1);FIT_F(0x244,1);FIT_F(0x258,1);
    for(uint32_t i=0;i<4;i++){int w=0x120+0x30*i;
        FIT_F(w,i<2?1.2f:-1.3f);FIT_F(w+4,(i&1)?-.8f:.8f);FIT_F(w+8,.15f);
        FIT_F(w+0x10,i<2?.3f:.32f);FIT_F(w+0x14,i<2?.24f:.26f);memcpy(row+w+0x18,&i,4);}
#undef FIT_F
    N2CarProfile profile={.wheel_r=.4f,.wheel_w=.2f,.ride=.4f};int source=0;
    VehicleWheelConfig wheel=wheel_config_for("FITCAR",&profile,data,sizeof data,&source);assert(source);
    PhysRideState ride={0};ride.compression[0]=.02f;
    float actual[4][16],brake[4][16];ai_wheel_matrices(&wheel,1,.3f,.2f,&ride,actual,brake);
    for(int i=0;i<4;i++){
        float radius=sqrtf(actual[i][0]*actual[i][0]+actual[i][1]*actual[i][1]+actual[i][2]*actual[i][2])*.4f;
        float width=sqrtf(actual[i][4]*actual[i][4]+actual[i][5]*actual[i][5]+actual[i][6]*actual[i][6])*.2f;
        assert(fabsf(radius-.4f)<1e-6f);assert(fabsf(width-.2f)<1e-6f);
        assert(actual[i][12]==brake[i][12]&&actual[i][13]==brake[i][13]&&actual[i][14]==brake[i][14]);
        assert(fabsf(sqrtf(brake[i][0]*brake[i][0]+brake[i][1]*brake[i][1])-1)<1e-6f);
    }
    assert(profile.wheel_r==.4f&&profile.wheel_w==.2f&&ride.compression[0]==.02f);
    {
        RaceIntroMotion motion={.phase={.2f,-.3f,.6f,-.8f},.delta={.1f,.2f,-.4f,.6f}};
        float animated[4][16],animated_brake[4][16],reference[4][16],reference_brake[4][16];
        const float alphas[]={0,.25f,1};
        for(int a=0;a<3;a++) {
            float alpha=alphas[a];
            ai_wheel_matrices_motion(&wheel,1,.3f,.2f,&ride,&motion,alpha,animated,animated_brake);
            for(int k=0;k<4;k++) {
                float offset=motion.phase[k]-(1-alpha)*motion.delta[k];
                ai_wheel_matrices(&wheel,1,.3f+offset,.2f,&ride,reference,reference_brake);
                for(int j=0;j<16;j++) {
                    assert(fabsf(animated[k][j]-reference[k][j])<1e-6f);
                    assert(fabsf(animated_brake[k][j]-brake[k][j])<1e-6f);
                }
            }
        }
        ai_wheel_matrices_motion(&wheel,1,.3f,.2f,&ride,NULL,.25f,animated,animated_brake);
        assert(!memcmp(animated,actual,sizeof actual));
        assert(!memcmp(animated_brake,brake,sizeof brake));
    }
    /* With recorded faces the wheel hangs inward from them, wider with a wide kit, and the brake follows
       the wheel's marker with its outer side out. Neither side is mirrored. */
    {
        for(uint32_t i=0;i<4;i++){float o=i<2?.85f:.9f,wide=.95f;if(i==1||i==2){o=-o;wide=-wide;}
            memcpy(row+0x120+0x30*i+0x1c,&o,4);memcpy(row+0x120+0x30*i+0x20,&wide,4);}
        int from=0;VehicleWheelConfig w=wheel_config_for("FITCAR",&profile,data,sizeof data,&from);
        assert(from&&w.outer_valid);
        N2Mesh m={.car_mount=N2_MOUNT_WHEEL,.wheel_face=.09f,.wheel_brake=.012f};N2Scene one={.meshes=&m,.count=1};
        wheel_config_mount(&w,&one,0,0);ai_wheel_matrices(&w,1,0,0,NULL,actual,brake);
        const float centre[4]={.76f,-.76f,.81f,-.81f};
        for(int i=0;i<4;i++){
            float side=i&1?-1.f:1.f;
            assert(fabsf(actual[i][13]-centre[i])<1e-6f&&fabsf(brake[i][13]-centre[i]-side*.012f)<1e-6f);
            assert(actual[i][0]==side&&actual[i][5]==side&&brake[i][0]==1&&brake[i][5]==-side);
        }
        wheel_config_mount(&w,&one,0,2);ai_wheel_matrices(&w,1,0,0,NULL,actual,brake);
        assert(fabsf(actual[0][13]-.86f)<1e-6f&&fabsf(actual[3][13]+.86f)<1e-6f);
    }
    /* AI body sits the source mount height below its rest hub, as the Stage5
       player body does; it must not take the tyre-mesh hub as its origin. */
    ai_wheel_matrices(&wheel,1,0,0,NULL,actual,brake);
    for(int i=0;i<4;i++)
        assert(fabsf(profile.ride+actual[i][14]-ai_body_ride(&profile,-.1f,&wheel,1)-.15f)<1e-6f);
    float base=body_ride_height(profile.ride,-.1f,0);
    assert(fabsf(legacy_body_ride(base,&wheel,1)-ai_body_ride(&profile,-.1f,&wheel,1))<1e-6f);
    assert(legacy_body_ride(base,&wheel,0)==base);
    const struct { int active,kind,stage1,mount; } cases[]={
        {1,N2_RACE_DRAG,0,1}, {1,N2_RACE_DRIFT,0,1},
        {1,N2_RACE_DRIFT,1,0}, {1,N2_RACE_DRAG,1,0},
        {0,N2_RACE_DRAG,0,0}, {0,N2_RACE_DRIFT,0,0},
        {1,N2_RACE_CIRCUIT,0,0}, {1,N2_RACE_CIRCUIT,1,0}
    };
    for(size_t i=0;i<sizeof cases/sizeof cases[0];i++) {
        int mount=legacy_player_body_mount(cases[i].active,cases[i].kind,cases[i].stage1);
        assert(mount==cases[i].mount);
        float expected=cases[i].mount?base+wheel.ride_y-wheel.hub_body_z:base;
        assert(fabsf(legacy_body_ride(base,&wheel,mount)-expected)<1e-6f);
    }
    wheel=wheel_config_for("FITCAR",&profile,NULL,0,&source);assert(!source);
    for(size_t i=0;i<sizeof cases/sizeof cases[0];i++)
        assert(legacy_body_ride(base,&wheel,legacy_player_body_mount(cases[i].active,cases[i].kind,cases[i].stage1))==base);
    assert(legacy_body_ride(base,&wheel,1)==base);
    assert(legacy_body_ride(base,&wheel,0)==base);
    assert(ai_body_ride(&profile,-.1f,&wheel,1)==body_ride_height(.4f,-.1f,0));
    ai_wheel_matrices(&wheel,1,0,0,NULL,actual,brake);assert(actual[0][0]==1&&actual[0][5]==1&&actual[0][10]==1);
    assert(g_dbg.body_drop==0);
    g_shake_vmax=cam_shake_limit(130);
    publish_performance_source(NULL,NULL,0,"missing");assert(!g_dbg.perf_source_available&&!g_dbg.perf_stock_available);
    assert(g_shake_vmax==CAM_SHAKE_DEFAULT_MPS);
    puts("stock wheel fit: authored mesh scale, unchanged hubs/brakes/physics, missing-source fallback PASS");
}
/* Exercise exact catalogue models using real archives and simulated GPU handles. */
static uint64_t rim_geometry_hash(const N2Scene *scene) {
    uint64_t h=UINT64_C(14695981039346656037);
    for(int i=0;i<scene->count;i++) {
        const N2Mesh *m=&scene->meshes[i];
        const unsigned char *p=(const unsigned char *)m->verts;
        for(size_t j=0;j<(size_t)m->nverts*5*sizeof(float);j++) h=(h^p[j])*UINT64_C(1099511628211);
        h=(h^(unsigned)m->nverts)*UINT64_C(1099511628211);
    }
    return h;
}
static void test_rim_sizes(const char *root) {
    char path[1024]; long glen=0,tlen=0;
    car_archive_path(path,sizeof path,root,"WHEELS","GEOMETRY_BBS.BIN");
    unsigned char *geometry=n2_read_file(path,&glen); assert(geometry && glen>0);
    car_archive_path(path,sizeof path,root,"WHEELS","TEXTURES.BIN");
    unsigned char *texture=n2_read_file(path,&tlen); assert(texture && tlen>0);
    uint32_t keys[512]; int nk=n2_car_tex_keys(texture,tlen,keys,512); assert(nk>0);
    CareerData *cd=calloc(1,sizeof *cd); assert(cd && cd_load(cd,root));
    assert(cd_rim_outer(cd,"CIVIC")==24);
    uint32_t models[3];
    for(int i=0;i<3;i++) {
        char name[64]; snprintf(name,sizeof name,"BBS_STYLE01_%d_24",16+i);
        const CdVisualPart *part=cd_visual_part(cd,cd_hash(name));
        CdRimIdentity identity;
        assert(part && cd_rim_identity(part,&identity));
        assert(!strcmp(identity.brand,"BBS") && identity.style==1 && identity.inner==16+i);
        assert(part->slot==28 && part->group==cd_hash("BBS") && part->outer_radius==24 &&
               part->inner_radius==16+i && part->model_a[0]);
        models[i]=part->model_a[0];
        for(int j=0;j<i;j++) assert(models[j]!=models[i]);
    }
    N2Scene scene={0}; GpuMesh *gm=NULL; int n=0,mode=-1; RhiTexture tex={0};
    uint64_t fitted[3]; test_real_assets=1; test_stage=0;
    for(int i=0;i<3;i++) {
        assert(load_rim_style(geometry,glen,keys,nk,1,models[i],&scene,&gm,&n,
                              texture,tlen,&tex,&mode,.35f));
        assert(scene.count>0 && n==scene.count && gm && tex.id);
        assert(live_buffers==n*3 && live_textures==1);
        fitted[i]=rim_geometry_hash(&scene);
        for(int j=0;j<i;j++) assert(fitted[i]!=fitted[j]);
    }
    N2Scene before=scene; GpuMesh *old_gm=gm; RhiTexture old_tex=tex;
    int old_n=n,old_mode=mode,old_buffers=live_buffers; uint64_t old_hash=rim_geometry_hash(&scene);
    /* Zero cannot request an exact model, so choose a key absent from the archive. */
    uint32_t missing=1;
    for(;;missing++) {
        N2Scene probe={0};
        ShowroomObject object={.key=missing,.walk={.scene=&probe,.exact_object=1,.keys=keys,.nkeys=nk}};
        int walked=asset_chunks_walk(geometry,0,glen,showroom_load_object,&object);
        int found=probe.count; n2_free_scene(&probe); assert(walked);
        if(!found) break;
        assert(missing!=UINT32_MAX);
    }
    for(int failure=0;failure<4;failure++) {
        test_stage=failure==2?8:failure==3?10:0;
        assert(!load_rim_style(geometry,glen,keys,nk,1,failure==0?missing:models[0],
                               &scene,&gm,&n,failure==1?NULL:texture,failure==1?0:tlen,
                               &tex,&mode,.35f));
        assert(!memcmp(&scene,&before,sizeof scene) && rim_geometry_hash(&scene)==old_hash);
        assert(gm==old_gm && n==old_n && tex.id==old_tex.id && mode==old_mode);
        assert(handles[tex.id] && live_buffers==old_buffers && live_textures==1);
    }
    test_stage=0; test_real_assets=0;
    test_free_scene_gpu(gm,n); n2_free_scene(&scene); test_destroy_texture(tex);
    assert(!live_buffers && !live_textures);
    free(cd); free(geometry); free(texture);
    puts("RIM SIZES PASS: BBS CH 16/17/18 exact models, fitted geometry and rollback");
}
/* Keep the actual loaded carrier and face alive throughout garage previews. */
static void test_spinner_preview_restore(const char *root,const CareerData *cd,
                                         const unsigned char *geometry,long glen,
                                         const unsigned char *texture,long tlen) {
    const CdVisualPart *parts[2]={0}; CdRimIdentity identity[2]={0};
    for(int i=0;i<cd->nvisual_part && !parts[1];i++) {
        const CdVisualPart *p=cd->visual_part+i; CdRimIdentity a;
        if(!p->spinner || !cd_rim_identity(p,&a))continue;
        for(int j=i+1;j<cd->nvisual_part;j++) {
            const CdVisualPart *q=cd->visual_part+j; CdRimIdentity b;
            if(!q->spinner || !cd_rim_identity(q,&b))continue;
            if(q->outer_radius==p->outer_radius && b.style==a.style &&
               !strcmp(b.brand,a.brand) && b.inner!=a.inner) {
                parts[0]=p; parts[1]=q; identity[0]=a; identity[1]=b; break;
            }
        }
    }
    assert(parts[0] && parts[1]);
    GarageConfig fit[2]={0};
    for(int i=0;i<2;i++) { fit[i].rim_style=identity[i].style; fit[i].rim_id=identity[i].index+1; }
    assert(fit[0].rim_id!=fit[1].rim_id);
    RimSet live={0},candidate={0}; RimPreview edit={0};
    for(int cycle=0;cycle<3;cycle++) {
        int which=cycle==0?0:1;
        RimSet *set=cycle==0?&live:&candidate;
        set->brand=1; set->style=fit[which].rim_style; set->id=fit[which].rim_id;
        set->data=malloc(1); assert(set->data); set->len=1;
        set->scene.count=set->scene.cap=1;
        set->scene.meshes=calloc(1,sizeof *set->scene.meshes); assert(set->scene.meshes);
        set->count=1; set->gpu=test_upload_scene(&set->scene); assert(set->gpu);
        set->texture=(RhiTexture){new_handle(2)};
        assert(spinner_load(&set->spinner,parts[which],root,texture,tlen,.35f,geometry,glen));
        assert(set->spinner.spin_first>0 && set->spinner.spin_first<set->spinner.scene.count);
        assert(set->spinner.gpu && handles[set->spinner.texture[0].id] && handles[set->spinner.texture[1].id]);
        if(cycle==0)continue;
        if(cycle==1) {
            RimSet original=live;
            rim_preview_apply(&live,&edit,&candidate,1);
            assert(edit.valid && edit.fitted.data==original.data && edit.fitted.gpu==original.gpu);
            assert(edit.fitted.spinner.gpu==original.spinner.gpu);
            /* Failed save/Back must restore the parked set without loading anything. */
            test_stage=10; GLuint next=next_handle;
            RimSet empty={0}; RimSet *source=rim_preview_source(&edit,1,&fit[0],&empty);
            assert(source==&edit.fitted && next_handle==next);
            rim_preview_apply(&live,&edit,source,0);
            assert(!edit.valid && live.data==original.data && live.gpu==original.gpu);
            assert(live.texture.id==original.texture.id && live.spinner.gpu==original.spinner.gpu);
            assert(live.spinner.texture[0].id==original.spinner.texture[0].id &&
                   live.spinner.texture[1].id==original.spinner.texture[1].id && next_handle==next);
            assert(handles[live.texture.id] && handles[live.spinner.texture[0].id] && handles[live.spinner.texture[1].id]);
            test_stage=0;
        } else {
            rim_preview_apply(&live,&edit,&candidate,1);
            assert(edit.valid);
            /* A successive preview replaces only the candidate, retaining A. */
            RimSet replacement={0};
            RimSet *source=rim_preview_source(&edit,1,&fit[1],&replacement);
            assert(source==&replacement);
            replacement.data=malloc(1); assert(replacement.data); replacement.len=1;
            assert(spinner_load(&replacement.spinner,parts[1],root,texture,tlen,.35f,geometry,glen));
            rim_preview_apply(&live,&edit,&replacement,1);
            assert(edit.valid && live.spinner.key==parts[1]->key);
            rim_preview_end(&edit); /* successful Keep releases the parked original */
            assert(!edit.valid && live.spinner.gpu);
        }
    }
    rim_set_clear(&live); rim_preview_end(&edit);
    assert(!live_buffers && !live_textures);
}

/* Both pieces of a spinner must be usable before the car can wear it. */
static void test_spinner_sizes(const char *root) {
    char path[1024]; long glen=0,tlen=0;
    car_archive_path(path,sizeof path,root,"WHEELS","GEOMETRY_SPINNER.BIN");
    unsigned char *geometry=n2_read_file(path,&glen);assert(geometry && glen>0);
    car_archive_path(path,sizeof path,root,"WHEELS","TEXTURES.BIN");
    unsigned char *texture=n2_read_file(path,&tlen);assert(texture && tlen>0);
    CareerData *cd=calloc(1,sizeof *cd);assert(cd && cd_load(cd,root));
    SpinnerWheel wheel={0};
    CdVisualPart first={0};
    test_real_assets=1;test_stage=0;
    int rows=0,faces=0;
    for(int i=0;i<cd->nvisual_part;i++) {
        const CdVisualPart *part=&cd->visual_part[i];
        if(part->slot!=28 || !part->spinner)continue;
        if(!rows)first=*part;
        assert(spinner_update(&wheel,part,root,texture,tlen,.35f,geometry,glen));
        assert(wheel.key==part->key && wheel.spin_first>0 && wheel.spin_first<wheel.scene.count);
        assert(wheel.gpu && handles[wheel.texture[0].id] && handles[wheel.texture[1].id]);
        assert(live_textures==2 && live_buffers==3*wheel.scene.count);
        float box[6];n2_mesh_bbox(wheel.scene.meshes,box);
        assert(fabsf(.25f*(box[1]-box[0]+box[5]-box[4])-.35f)<1e-5f);
        assert(wheel.scene.meshes->wheel_face>0 && isfinite(wheel.scene.meshes->wheel_brake));
        for(int j=0;j<wheel.scene.count;j++) {
            const N2Mesh *m=&wheel.scene.meshes[j];
            assert(m->texkey==(j<wheel.spin_first ? cd_hash_continue(part->texture,"_WHEEL") :
                                                   part->spinner_texture));
            assert(m->nverts>0 && m->nidx>0);
            for(int v=0;v<m->nverts;v++)for(int k=0;k<3;k++)assert(isfinite(m->verts[v*5+k]));
        }
        GpuMesh *same=wheel.gpu;
        assert(spinner_update(&wheel,part,root,texture,tlen,.35f,NULL,0) && wheel.gpu==same);
        rows++;faces+=wheel.scene.count-wheel.spin_first;
    }
    assert(rows>1 && wheel.key!=first.key);
    GpuMesh *prior=wheel.gpu;
    uint32_t key=wheel.key;
    int prior_buffers=live_buffers;
    /* A rejected model, texture or partial upload cannot disturb a fitted pair. */
    for(int fail=0;fail<5;fail++) {
        CdVisualPart bad=first;
        if(fail==0)bad.model_a[1]=1;
        if(fail==1)bad.spinner_texture=1;
        float radius=.35f+.01f*fail;
        test_stage=fail==2?7:fail==3?8:fail==4?10:0;
        assert(!spinner_update(&wheel,&bad,root,texture,tlen,radius,geometry,glen));
        assert(wheel.gpu==prior && wheel.key==key && wheel.radius==.35f);
        assert(live_textures==2 && live_buffers==prior_buffers);
    }
    test_stage=0;
    assert(spinner_update(&wheel,&first,root,texture,tlen,.35f,NULL,0));
    spinner_clear(&wheel);
    assert(!live_textures && !live_buffers);
    test_spinner_preview_restore(root,cd,geometry,glen,texture,tlen);
    test_real_assets=0;free(cd);free(geometry);free(texture);
    printf("SPINNER SIZES PASS: %d pairs, %d face slices and five rollback cases\n",rows,faces);
}

int main(int argc,char **argv) {
    /* A rejected decode must preserve all three selectors without a reload. */
    CarSkinBinding original_skin=car_skin_current();
    CarSkinBinding before={.slot=101,.atlas=102,.name="ACTIVE"};
    car_skin_select(&before);
    CarSwitchCandidate rejected={0};
    assert(!prepare_car_switch(&rejected,"/dev/null","MISSING",NULL));
    assert(g_car_skin_slot==101 && g_car_skin_atlas==102 && !strcmp(g_car_skin_name,"ACTIVE"));
    car_skin_select(&original_skin);
    test_wheel_support();
    test_wheel_lighting();
    test_source_wheel_visual_fit();
    RhiTexture roaming_tex={new_handle(2)}, player_tex={new_handle(2)};
    RhiTexture texmap[]={roaming_tex,player_tex};
    car_texture_map_clear(texmap,2,&roaming_tex,1);
    assert(handles[roaming_tex.id] && !handles[player_tex.id] && live_textures==1);
    car_texture_map_clear(&roaming_tex,1,NULL,0);
    assert(!live_textures);
    /* 2 cm of body-shell clearance is kept; the drop is clamped to what the
       model allows and never lifts the car. */
    assert(fabsf(body_ride_height(.35f,-.20f,.06f)-.29f)<1e-6f);   /* room to spare */
    assert(fabsf(body_ride_height(.35f,-.29f,.06f)-.31f)<1e-6f);   /* clamped to 4 cm */
    assert(fabsf(body_ride_height(.35f,-.33f,.06f)-.35f)<1e-6f);   /* already on the deck */
    assert(fabsf(body_ride_height(.35f,-.20f,-.1f)-.35f)<1e-6f);   /* negative drop ignored */
    assert(body_ride_height(.05f,.20f,.12f)>=.05f);
    const unsigned char archive[] = {0};
    N2Scene scene = {0}; GpuMesh *gm = NULL;
    int n = 0, mode = -1; RhiTexture tex = {0};
    assert(load_rim_style(archive, 1, NULL, 0, 1, 0, &scene, &gm, &n,
                          archive, 1, &tex, &mode, .35f));
    for (int round = 0; round < 20; round++) {
        N2Scene before = scene; GpuMesh *old_gm = gm; RhiTexture old_tex = tex;
        int old_mode = mode;
        float vertices[20]; memcpy(vertices, scene.meshes[0].verts, sizeof vertices);
        for (test_stage = 1; test_stage <= 10; test_stage++) {
            assert(!load_rim_style(archive, 1, NULL, 0, 2, 0, &scene, &gm, &n,
                                   archive, 1, &tex, &mode, .35f));
            assert(!memcmp(&scene, &before, sizeof scene));
            assert(!memcmp(vertices, scene.meshes[0].verts, sizeof vertices));
            assert(gm == old_gm && tex.id == old_tex.id && mode == old_mode && n == 2);
            assert(live_buffers == 6 && live_textures == 1);
        }
        assert(!load_rim_style(NULL, 0, NULL, 0, 2, 0, &scene, &gm, &n,
                               archive, 1, &tex, &mode, .35f));
        assert(!load_rim_style(archive, 1, NULL, 0, 2, 0, &scene, &gm, &n,
                               NULL, 0, &tex, &mode, .35f));
        test_stage = 0;
        assert(load_rim_style(archive, 1, NULL, 0, round % 2 + 1, 0, &scene, &gm, &n,
                              archive, 1, &tex, &mode, .35f));
        assert(tex.id != old_tex.id && handles[old_tex.id] == 0);
        assert(live_buffers == 6 && live_textures == 1);
    }
    test_free_scene_gpu(gm, n); n2_free_scene(&scene); test_destroy_texture(tex);
    assert(!live_buffers && !live_textures);
    puts("wheel_reload_test: PASS (rollback at 10 boundaries; 20 repeated swaps)");
    test_body_kit=1;
    N2Mesh original={.famkey=42,.vkind=0,.texkey=7};
    N2Scene active={.meshes=&original,.count=1};
    N2CarConfig config={.body_kit=1};
    for(int round=0;round<20;round++) {
        for(test_stage=1;test_stage<=10;test_stage++) {
            BodyKitCandidate candidate={0};
            assert(!prepare_body_kit(&candidate,archive,1,NULL,0,&config,
                                     archive,1,&active,NULL,0,NULL, NULL, NULL, 0, NULL));
            assert(!candidate.scene.meshes && !candidate.gpu && !candidate.ntextures);
            assert(!live_buffers && !live_textures && original.texkey==7);
        }
        test_stage=0;
        BodyKitCandidate candidate={0};
        assert(prepare_body_kit(&candidate,archive,1,NULL,0,&config,
                                archive,1,&active,NULL,0,NULL, NULL, NULL, 0, NULL));
        assert(candidate.scene.count==2 && candidate.ntextures==1);
        assert(candidate.bb[0]==-1 && candidate.bb[3]==1 && candidate.bb[1]==-.5f && candidate.bb[4]==.5f);
        assert(live_buffers==6 && live_textures==1);
        body_kit_release(&candidate);
        uint32_t cached=8;
        assert(prepare_body_kit(&candidate,archive,1,NULL,0,&config,
                                archive,1,&active,&cached,1,NULL, NULL, NULL, 0, NULL));
        assert(candidate.ntextures==0 && live_textures==0); /* preserves painted/vinyl texture */
        body_kit_release(&candidate);
        assert(!live_buffers && !live_textures);
    }
    puts("body_kit_reload_test: PASS (rollback at 10 boundaries; 20 repeated preparations; cached textures retained)");
    test_vinyl_selection();
    if(argc>2 && !strcmp(argv[2],"--rim-sizes")) {
        test_rim_sizes(argv[1]);
    } else if(argc>2 && !strcmp(argv[2],"--spinner-sizes")) {
        test_spinner_sizes(argv[1]);
    } else if(argc>2 && !strcmp(argv[2],"--vinyls")) {
        test_vinyl_archives(argv[1]);
    } else if(argc>2 && !strcmp(argv[2],"--car-switches")) {
        test_car_switch_archive(argv[1]);
    } else if(argc>2 && (!strcmp(argv[2],"--all-cars") || !strcmp(argv[2],"--all-parts"))) {
        char cars[64][64];int selected=0;
        int count=res_list_cars(argv[1],cars,64,"",&selected);assert(count>0);
        for(int i=0;i<count;i++) {
            next_handle=1;
            if(!strcmp(argv[2],"--all-parts"))test_parts_archive(argv[1],cars[i]);
            else test_kit_archive(argv[1],cars[i]);
        }
        printf("CENSUS PASS: all %d catalog cars\n",count);
    } else if(argc>1)test_kit_archive(argv[1],argc>2?argv[2]:"MIATA");
    return 0;
}

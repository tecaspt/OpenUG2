/* Synthetic checks for the showroom's display stance: the body/wheel pair comes from
 * the world car pass, and the platform lift keeps the authored arch gap. */
#include <stdio.h>
#include <string.h>
#include "fe_showroom_car.h"

static int near(float a, float b) { return fabsf(a - b) < 1e-5f; }
static int checks;

#define CHECK(cond) do { checks++; if (!(cond)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); fails++; } } while (0)

static int retail_panels(const char *root,const CareerData *cd) {
    int fails=0;
    char path[1024];
    long len=0;
    snprintf(path,sizeof path,"%s/CARS/350Z/PARTS_ANIMATIONS.bin",root);
    unsigned char *data=n2_read_file(path,&len);
    CHECK(data && len>0);
    if(!data)return fails;
    CarPanelAnimation animation;
    car_panel_load(&animation,data,(size_t)len,"350Z",2,1,0,0);
    CHECK(animation.clip[CAR_HOOD].frames==31);
    CHECK(animation.clip[CAR_HOOD_LEFT].frames==31);
    CHECK(near(animation.clip[CAR_HOOD_LEFT].pivot[0],.70054275f));
    CHECK(near(animation.clip[CAR_HOOD_RIGHT].pivot[0],2.05382967f));
    CHECK(animation.clip[CAR_TRUNK].frames==27);
    CHECK(near(animation.clip[CAR_TRUNK].pivot[0],-.74885559f));
    CHECK(animation.clip[CAR_DOOR_LEFT].translations==28);
    CHECK(near(animation.clip[CAR_DOOR_RIGHT].t[0][1],-.83358997f));
    const CdVisualPart *scissor=cd_extra_visual_part(cd,160,cd_hash("SCISSOR"));
    const CdVisualPart *suicide=cd_extra_visual_part(cd,160,cd_hash("SUICIDE"));
    CHECK(scissor && scissor->anim_style==1 && suicide && suicide->anim_style==2);
    car_panel_load(&animation,data,(size_t)len/2,"350Z",2,1,0,0);
    CHECK(!animation.clip[CAR_TRUNK].frames);
    free(data);
    snprintf(path,sizeof path,"%s/CARS/GOLF/PARTS_ANIMATIONS.bin",root);
    data=n2_read_file(path,&len);
    CHECK(data && len>0);
    if(data) {
        car_panel_load(&animation,data,(size_t)len,"GOLF",0,0,0,0);
        const CarPanelClip *trunk=&animation.clip[CAR_TRUNK];
        CHECK(trunk->frames==27 && near(trunk->q[0][3],1.f));
        CHECK(near(trunk->q[26][1],.587786f) && near(trunk->q[26][3],.809016f));
        free(data);
    }
    return fails;
}

static int retail_audio(const char *root,const CareerData *cd,const unsigned char *data,long len) {
    int fails=0;
    N2Scene scene={0};
    N2CarConfig config={0};
    config.parts[N2_PART_AUDIO]=3;
    config.parts[N2_PART_HOOD]=122;
    CHECK(n2_load_car(data,len,&scene,NULL,0,&config)>0);
    float frame[16];
    for(unsigned i=0;i<FE_AUDIO_COUNT;i++)
        CHECK(showroom_audio_frame(data,len,0xec108,i,frame)==(i<4));
    const CdVisualPart *speaker=cd_extra_visual_part(cd,35,0x556149afu);
    CHECK(speaker && speaker->model_a[0]==cd_hash("AUDIO_COMP_SPEAKER0_8_A"));
    CHECK(speaker && speaker->model_a[1]==cd_hash("AUDIO_COMP_SPEAKER0_8_PAINT_A"));
    uint32_t keys[FE_AUDIO_COUNT]={0};
    if(speaker)keys[0]=speaker->model_a[1];
    showroom_split_undersides(data,len,"350Z",122,&scene,NULL,0);
    int undersides=0;
    for(int i=0;i<scene.count;i++) {
        const N2Mesh *mesh=scene.meshes+i;
        if(!mesh->car_under)continue;
        char name[64];
        n2_car_source_name(data,len,mesh,name);
        CHECK(showroom_panel(name,1)>=CAR_HOOD_LEFT && showroom_panel(name,1)<=CAR_HOOD_RIGHT);
        undersides++;
    }
    CHECK(undersides>=2);
    int first=scene.count;
    showroom_attach_audio(root,data,len,keys,1,&scene);
    int paint=0,skin=0;
    for(int i=first;i<scene.count;i++) {
        const N2Mesh *mesh=scene.meshes+i;
        CHECK(mesh->car_part==N2_PART_AUDIO+1 && mesh->car_source==0);
        paint+=mesh->car_material==N2_MAT_CARSKIN;
        skin+=mesh->texkey==FE_AUDIO_SKIN;
    }
    CHECK(first<scene.count && paint>0 && skin>0);
    n2_free_scene(&scene);
    return fails;
}

static int retail_lookups(const char *root) {
    int fails=0;
    static CareerData cd;
    CHECK(cd_load(&cd,root));
    if(fails)return fails;
    fails+=retail_panels(root,&cd);
    const CdVisualPart *red=cd_extra_visual_part(&cd,154,0x05054a89u);
    const CdVisualPart *pulse=cd_extra_visual_part(&cd,154,0x5fb0f3d1u);
    CHECK(red && red->neon.rgba[0]==128 && red->neon.rgba[1]==0 && red->neon.rgba[2]==0);
    CHECK(red && red->neon.rgba[3]==64 && red->neon.rgba2[3]==64);
    CHECK(pulse && pulse->neon.rgba[3]==16 && pulse->neon.rgba2[3]==64);
    const CdVisualPart *blue_bulb=cd_extra_visual_part(&cd,159,0x136707);
    const CdVisualPart *blue_gauge=cd_extra_visual_part(&cd,164,0x136707);
    const CdVisualPart *invader=cd_extra_visual_part(&cd,163,0xc344e9a8);
    CHECK(blue_bulb && !memcmp(blue_bulb->rgb,(uint8_t[]){80,80,125},3));
    CHECK(blue_gauge && !memcmp(blue_gauge->rgb,(uint8_t[]){0,128,192},3));
    CHECK(invader && invader->hud_index==8);
    const CdVisualPart *hydraulics=cd_extra_visual_part(&cd,161,0x7f9d4638);
    CHECK(hydraulics && hydraulics->level==3);
    int suspension=0;
    for(int i=0;i<cd.nstock_paint;i++) {
        if(cd.stock_paint[i].car!=cd_hash("350Z"))continue;
        CHECK(near(cd.stock_paint[i].suspension[0],.0225f));
        CHECK(near(cd.stock_paint[i].suspension[1],.023f));
        suspension++;
    }
    CHECK(suspension==1);
    char asset_path[1024];
    long asset_length=0;
    snprintf(asset_path,sizeof asset_path,"%s/GLOBAL/GLOBALB.BUN",root);
    unsigned char *asset=n2_read_file(asset_path,&asset_length);
    CHECK(asset);
    if(asset) {
        N2Tpk tpk=n2_tpk_open(asset,asset_length);
        N2Tex flare={0};
        CHECK(n2_tpk_decode(asset,asset_length,tpk,0x3394fe62,&flare));
        CHECK(flare.w>0 && flare.h>0);
        free(flare.rgb);free(flare.alpha);free(flare.dxt);
        free(tpk.blk);free(asset);
    }
    static const struct { const char *car; uint32_t family, model; } cases[]={
        {"350Z",0x657b0fd2u,0x072ac7bau},
        {"MUSTANGGT",0x657b0fd2u,0x072ac7bau},
        {"MIATA",0x6573609au,0xfd7eaf82u},
        {"NAVIGATOR",0x9678254au,0x82609492u},
        {"HUMMER",0x9e3e3b7au,0x9e725da2u}
    };
    const CdVisualPart *carbon=cd_mirror_part(&cd,"350Z",0x536dc380u);
    CHECK(carbon && carbon->carbon && carbon->family==0x657b0fd2u);
    for(unsigned i=0;i<sizeof cases/sizeof *cases;i++) {
        const char *car=cases[i].car;
        CHECK(cd_mirror_family(&cd,car)==cases[i].family);
        const CdVisualPart *mirror=cd_mirror_part(&cd,car,0x99728718u);
        CHECK(mirror && mirror->family==cases[i].family && mirror->model_a[0]==cases[i].model);
        char path[1024];long len=0;
        snprintf(path,sizeof path,"%s/CARS/%s/GEOMETRY.BIN",root,car);
        unsigned char *data=n2_read_file(path,&len);
        CHECK(data);
        if(!data)continue;
        N2Scene scene={0};
        N2CarConfig config={0};
        CHECK(n2_load_car(data,len,&scene,NULL,0,&config)>0);
        long base=fe_showroom_base_object(data,len,&scene);
        float left[16]={0},right[16]={0};
        CHECK(fe_showroom_mirror_frame(data,len,base,0,left));
        CHECK(fe_showroom_mirror_frame(data,len,base,1,right));
        if(!strcmp(car,"350Z")) {
            fails+=retail_audio(root,&cd,data,len);
            for(int rear=0;rear<2;rear++)for(int side=0;side<2;side++) {
                float lamp[16]={0};
                CHECK(fe_showroom_lamp_frame(data,len,&scene,rear,side,lamp)==1);
                CHECK(near(lamp[8],rear?-1.f:1.f));
                CHECK(near(lamp[12],rear?-1.8f:1.74f));
            }
            CHECK(near(left[13],.75336462f) && near(right[13],-.75335991f) && near(right[5],1.f));
            FeNeonMarkers markers=fe_showroom_neon_markers(data,len,&scene,0,3);
            CHECK(markers.count[FE_NEON_UNDER]==6 && markers.count[FE_NEON_CABIN]==6);
            CHECK(markers.count[FE_NEON_ENGINE]==0 && markers.count[FE_NEON_TRUNK]==0);
            CHECK(!fe_showroom_neon_markers(data,len,&scene,0,0).count[FE_NEON_CABIN]);
            snprintf(path,sizeof path,"%s/CARS/%s/TEXTURES.BIN",root,car);
            long texture_len=0;
            unsigned char *textures=n2_read_file(path,&texture_len);
            N2Tex sheet={0};
            CHECK(textures && n2_load_car_tex_by_key(textures,texture_len,0x621fbee0u,&sheet));
            CHECK(sheet.w==128 && sheet.h==64);
            free(sheet.rgb);free(sheet.alpha);free(sheet.dxt);
            free(textures);
        }
        if(!strcmp(car,"MUSTANGGT")) CHECK(near(left[12],.50064331f));
        CHECK(showroom_attach_mirrors(root,data,len,mirror,&scene));
        int left_mesh=0,right_mesh=0;
        for(int j=0;j<scene.count;j++) {
            const N2Mesh *mesh=scene.meshes+j;
            CHECK(!fe_showroom_stock_mirror(data,len,mesh));
            if(mesh->car_part!=FE_SHOWROOM_MIRROR_PART)continue;
            if(mesh->verts[1]>0)left_mesh++;
            else right_mesh++;
        }
        CHECK(left_mesh>0 && right_mesh>0);
        if(!strcmp(car,"350Z")) {
            N2Scene wide={0};
            config.widebody=2; /* KITW01 */
            CHECK(n2_load_car(data,len,&wide,NULL,0,&config)>0);
            CHECK(fe_showroom_neon_markers(data,len,&wide,config.widebody,1).count[FE_NEON_UNDER]==6);
            CHECK(showroom_attach_mirrors(root,data,len,carbon,&wide));
            int weave=0;
            for(int j=0;j<wide.count;j++)
                if(wide.meshes[j].car_part==FE_SHOWROOM_MIRROR_PART &&
                   wide.meshes[j].texkey==N2_TEX_CARBONFIBRE)weave++;
            CHECK(weave>0);
            n2_free_scene(&wide);
        }
        free(data);
        n2_free_scene(&scene);
    }
    return fails;
}

static int specialty_preview(void)
{
    int fails=0;
    uint8_t rgb[3];
    fe_showroom_bulb_rgb(NULL,0,rgb);
    CHECK(!memcmp(rgb,(uint8_t[]){144,170,144},3));
    fe_showroom_bulb_rgb(NULL,1,rgb);
    CHECK(!memcmp(rgb,(uint8_t[]){100,95,75},3));
    const CdVisualPart colour={.rgb={180,120,120}};
    fe_showroom_bulb_rgb(&colour,1,rgb);
    CHECK(!memcmp(rgb,colour.rgb,3));
    CHECK(near(showroom_hydraulic_wave(0),0));
    CHECK(near(showroom_hydraulic_wave(M_PI*.5),1.f));
    CHECK(near(showroom_hydraulic_wave(-M_PI*.5),-1.f));
    float suspension[2]={0},wheel_lift[4];
    FeShowroomHydraulics state={0};
    float first=showroom_hydraulics_step(&state,1,suspension,.1f,wheel_lift);
    CHECK(near(first,.02045f));
    CHECK(state.level==1 && near(state.corner[0],.04f) && near(state.corner[2],.0009f));
    CHECK(near(wheel_lift[0],0) && near(wheel_lift[1],0));
    float wheel[4][16]={{0}};
    for(int i=0;i<4;i++){wheel[i][12]=i<2?1.f:-1.f;wheel[i][13]=i%2==0?1.f:-1.f;}
    float up[3]={0,0,1};
    showroom_hydraulic_up(&state,(const float (*)[16])wheel,0,up);
    CHECK(up[0]<0 && near(up[1],0) && up[2]>.99f);
    CHECK(near(showroom_hydraulics_step(&state,3,suspension,.1f,wheel_lift),0));
    CHECK(near(showroom_hydraulics_step(&state,3,suspension,.1f,wheel_lift),0));
    CHECK(state.level==3);
    CHECK(near(showroom_hydraulics_step(&state,0,suspension,.1f,wheel_lift),0));
    CHECK(state.level==0);
    CHECK(near(showroom_hydraulics_step(&state,2,suspension,.1f,wheel_lift),.0109f));
    CHECK(state.level==2 && fabs(state.phase-.5)<1e-6);
    CHECK(near(state.corner[0],state.corner[3]));
    return fails;
}

int main(void) {
    int fails = specialty_preview();
    CHECK(fe_showroom_career_look(0,0,0));
    CHECK(!fe_showroom_career_look(1,0,1));
    CHECK(!fe_showroom_career_look(1,1,0));
    CHECK(fe_showroom_career_look(1,1,1));
    /* A 350Z-shaped car: 0.333 m tyre, body shell reaching 0.317 m below its origin
       (the scene bounds carry that as the minimum, -0.317), hub at the radius. */
    const float body_bottom = -0.317f;
    float nominal = fe_showroom_body_ride(0.333f, body_bottom, 0.02f);
    /* The rule is the world pass's (src/main.c body_ride_height with no drop): the hub
       height the tyre sets, less how far the shell reaches below the origin and the
       2 cm clearance, with the same floor guard. This shell wants -4 mm and is clamped. */
    CHECK(near(nominal, 0.05f));
    CHECK(near(fe_showroom_body_ride(0.40f, 0.05f, 0.02f), 0.43f));   /* origin above the tyre plane */
    CHECK(near(fe_showroom_body_ride(0.40f, -0.20f, 0.02f), 0.18f));
    CHECK(near(fe_showroom_body_ride(0.01f, -0.9f, 0.02f), 0.05f));   /* both guards at once */

    /* The parked pair keeps the body/wheel relationship the geometry implies, and the
       lift puts the authored tyre underside on the platform plane. */
    FeShowroomStance s = fe_showroom_stance(nominal, 0.333f, body_bottom, -0.333f);
    CHECK(s.exact);
    CHECK(near(s.body - s.wheels, nominal - 0.333f));
    CHECK(near(s.wheels, 0.333f));
    CHECK(near(s.body, 0.050f));

    /* A shell that hangs no lower than its origin rides the full tyre height. */
    CHECK(near(fe_showroom_body_ride(0.333f, 0.0f, 0.02f), 0.313f));
    /* A shell that reaches the contact plane clamps the body instead of clipping. */
    CHECK(near(fe_showroom_body_ride(0.333f, -0.5f, 0.02f), 0.05f));

    /* Uneven hubs measure off the lowest tyre, so no wheel hangs above the platform.
       Vertices are the renderer's stride: pos.xyz then uv. */
    float verts[] = {0,0,-0.4f,0,0, 0,0,0.4f,0,0, 1,0,0,0,0};
    uint16_t idx[] = {0,1,2};
    N2Mesh mesh; memset(&mesh, 0, sizeof mesh);
    mesh.verts = verts; mesh.idx = idx; mesh.nverts = 3; mesh.nidx = 3;
    mesh.car_mount = N2_MOUNT_WHEEL; mesh.tierid = 42;
    N2Scene scene; memset(&scene, 0, sizeof scene); scene.meshes = &mesh; scene.count = 1;
    float wheel[4][16]; memset(wheel, 0, sizeof wheel);
    for (int k = 0; k < 4; k++) { wheel[k][0] = wheel[k][5] = wheel[k][10] = wheel[k][15] = 1; wheel[k][14] = 0.05f * k; }
    CHECK(near(fe_showroom_tyre_lowest(&scene, 0, (const float (*)[16])wheel), -0.4f));

    /* Unequal source radii set one level body height; mounts remain individual. */
    const float radii[4]={.265f,.265f,.334f,.334f};
    const float mounts[4]={.275f,.275f,.275f,.275f};
    float fitted_body=fe_showroom_fitted_body_z(radii,mounts);
    CHECK(near(fitted_body,.1845f));
    for(int k=0;k<4;k++)CHECK(near(fitted_body+mounts[k],.4595f));
    /* Direct Eclipse draw heights and the older lot PEUGOT matrix capture. */
    const float eclipse_r[4]={.3234f,.3234f,.3234f,.3234f};
    const float eclipse_z[4]={.18f,.18f,.17f,.17f};
    fitted_body=fe_showroom_fitted_body_z(eclipse_r,eclipse_z);
    CHECK(near(fitted_body,.3084f));
    for(int k=0;k<4;k++)CHECK(near(fitted_body+eclipse_z[k],k<2?.4884f:.4784f));
    const float peugot_r[4]={.29545f,.29545f,.29545f,.29545f};
    const float peugot_z[4]={.09754f,.09754f,.09754f,.09754f};
    fitted_body=fe_showroom_fitted_body_z(peugot_r,peugot_z);
    CHECK(near(fitted_body,.35791f));
    CHECK(near(fitted_body+peugot_z[0],.45545f));
    /* A pitched/rolled road pose receives only a world-Z render translation. */
    float tilted[16]={.8f,.3f,.2f,0, -.2f,.9f,.3f,0, .3f,-.2f,.9f,0, 4,5,6,1};
    float lifted[16];memcpy(lifted,tilted,sizeof lifted);n2_car_render_lift(lifted);
    for(int k=0;k<16;k++)CHECK(near(lifted[k],tilted[k]+(k==14?.01f:0)));

    /* A wheel tier with nothing to draw cannot seat the car. */
    mesh.nidx = 0;
    CHECK(fe_showroom_tyre_lowest(&scene, 0, (const float (*)[16])wheel) > 1e29f);
    mesh.nidx = 3;
    /* The tier selection measures the drawn tyre only: an unrelated lower mesh is not
       allowed to lift the car. */
    N2Mesh other; memset(&other, 0, sizeof other);
    float low_verts[] = {0,0,-9.0f,0,0, 0,0,-8.0f,0,0, 1,0,-8.5f,0,0};
    other.verts = low_verts; other.idx = idx; other.nverts = 3; other.nidx = 3;
    other.car_mount = N2_MOUNT_WHEEL; other.tierid = 7;
    N2Mesh pair[2]; pair[0] = mesh; pair[1] = other;
    scene.meshes = pair; scene.count = 2;
    CHECK(near(fe_showroom_tyre_lowest(&scene, 0, (const float (*)[16])wheel), -0.4f));
    pair[0].tierid = 7;   /* now the low slice is part of the selected tier */
    CHECK(near(fe_showroom_tyre_lowest(&scene, 1, (const float (*)[16])wheel), -9.0f));
    pair[0].tierid = 42;
    scene.meshes = &mesh; scene.count = 1;

    /* A rim library (tier -1) measures every slice it draws -- those are tagged as body
       meshes -- and a stock tier selection never measures them. */
    mesh.car_mount = N2_MOUNT_BODY;
    CHECK(near(fe_showroom_tyre_lowest(&scene, -1, (const float (*)[16])wheel), -0.4f));
    CHECK(fe_showroom_tyre_lowest(&scene, 0, (const float (*)[16])wheel) > 1e29f);

    /* A car scene with no tyre geometry at all is reported, not measured as 0. */
    mesh.car_mount = N2_MOUNT_WHEEL;
    mesh.nidx = 0;
    CHECK(fe_showroom_tyre_lowest(&scene, 0, (const float (*)[16])wheel) > 1e29f);
    mesh.nidx = 3;

    /* Invalid geometry is reported, not averaged into a wrong stance. */
    idx[0] = 9;                                       /* index past the vertex count */
    CHECK(fe_showroom_tyre_lowest(&scene, 0, (const float (*)[16])wheel) > 1e29f);
    idx[0] = 0;
    wheel[2][10] = NAN;
    CHECK(fe_showroom_tyre_lowest(&scene, 0, (const float (*)[16])wheel) > 1e29f);
    wheel[2][10] = 1.0f;
    CHECK(near(fe_showroom_tyre_lowest(&scene, 0, (const float (*)[16])wheel), -0.4f));
    CHECK(fe_showroom_tyre_lowest(&scene, 9, (const float (*)[16])wheel) > 1e29f);
    CHECK(fe_showroom_tyre_lowest(NULL, 0, (const float (*)[16])wheel) > 1e29f);

    /* Without tyre geometry the body still cannot sink into the platform. */
    FeShowroomStance gap = fe_showroom_stance(nominal, 0.333f, body_bottom, 1e30f);
    CHECK(!gap.exact);
    CHECK(gap.body > 0.0f && gap.wheels > 0.0f);

    /* A caller stance that does not match this geometry lifts the whole car onto the
       plane: the authored tyre still meets it and nothing floats. */
    FeShowroomStance drop = fe_showroom_stance(0.10f, 0.333f, body_bottom, -0.333f);
    CHECK(!drop.exact);
    CHECK(near(drop.wheels, 0.333f) && near(drop.body, 0.100f));   /* the pair lifts whole */

    const CdNeonColour steady={{128,0,0,64},{128,0,0,64}};
    const CdNeonColour pulse={{128,0,0,16},{128,0,0,64}};
    float rgb[3];
    int alpha;
    fe_showroom_neon_colour(&steady,0,rgb,&alpha);
    CHECK(near(rgb[0],128.f/255.f) && near(rgb[1],0) && near(rgb[2],0) && alpha==64);
    fe_showroom_neon_colour(&pulse,0,rgb,&alpha);
    CHECK(alpha==16);
    fe_showroom_neon_colour(&pulse,1.57079633f/4.7f,rgb,&alpha);
    CHECK(alpha>=63 && alpha<=65);

    CHECK(showroom_panel("350Z_KITW01_DOOR_PANEL_RIGH",0)==CAR_DOOR_RIGHT);
    CHECK(showroom_panel("350Z_KIT00_DOOR_SILL_LEFT_A",0)==-1);
    CHECK(showroom_panel("350Z_KIT00_TRUNK_A",0)==CAR_TRUNK);
    CHECK(showroom_panel("350Z_KIT02_TRUNK_AUDIO_A",0)==-1);
    CHECK(showroom_panel("350Z_KIT00_TRUNK_UNDER_A",0)==CAR_TRUNK);
    CHECK(showroom_panel("350Z_KIT23_HOOD_UNDER_LEFT_",2)==CAR_HOOD_LEFT);
    CHECK(showroom_open_panels(36)==1u<<CAR_TRUNK);
    CHECK(showroom_open_panels(160)==((1u<<CAR_DOOR_LEFT)|(1u<<CAR_DOOR_RIGHT)));
    CHECK(showroom_open_panels(CD_VISUAL_SLOTS)==0);
    CHECK(showroom_open_panels(CR_VIS_LEGACY+N2_PART_HOOD)==0);
    CHECK(showroom_open_panels(9)!=0);
    CHECK(showroom_open_panels(68)==showroom_open_panels(9));
    CHECK(showroom_open_panels(94)==0 && showroom_open_panels(96)==0);
    CHECK(showroom_audio_empty(2,1)==cd_hash("AUDIO_COMP_EMPTY_MEDIUM_PAINT_A"));
    CarPanelClip clip={.frames=2,.pivot={2,0,0},.q={{0,0,0,1},{0,0,1,0}}};
    float elapsed=0, matrix[16];
    CHECK(car_panel_step(&clip,&elapsed,1,1.f/60.f,matrix) && near(elapsed,.5f));
    CHECK(car_panel_step(&clip,&elapsed,1,1.f/60.f,matrix) && near(elapsed,1.f));
    CHECK(near(matrix[0],-1) && near(matrix[12],4));
    CHECK(car_panel_step(&clip,&elapsed,0,1.f/60.f,matrix) && near(elapsed,.5f));
    CHECK(!car_panel_step(&clip,&elapsed,0,1.f/60.f,matrix) && near(elapsed,0));

    const char *root=getenv("OPENUG2_DATA");
    if(root && *root)fails+=retail_lookups(root);
    if (fails) { fprintf(stderr, "fe_showroom_car_test: %d of %d checks FAILED\n", fails, checks); return 1; }
    printf("fe_showroom_car_test: %d checks PASS\n", checks);
    return 0;
}

static int menu4_unused_game_main(int, char **);
#define main menu4_unused_game_main
#include "../src/main.c"
#undef main
#include <png.h>
#include <assert.h>

/* Installed rewards use a different key from a shop purchase. Start at the
   actual choice list so a synthetic full artwork key cannot mask this bug. */
static void check_award_vinyl(const char *root, const char *car) {
    CareerState *s=&g_career.st;
    const CareerData *cd=&g_career.cd;
    static FeVinylShop shop;
    static CareerState before;
    static unsigned char bytes[65536];
    FeMenu *menu=fem_create("/nonexistent",NULL,1);
    assert(menu);
    g_career.active=1;
    cr_new(s,cd,car);
    load_vinyl_catalog(root,car);
    /* Seed two different ordinary, colourable designs from this car's shop. */
    career_vinyl_shop(&shop,0);
    assert(shop.ncolor>0 && shop.color[0].paint.key);
    uint32_t colour=shop.color[0].paint.key;
    assert(cd_find_paint(cd,colour)>=0);
    int picked=0, first_part=-1;
    for(int i=0;i<shop.ndesign && picked<2;i++) {
        FeVinylDesign *d=&shop.design[i];
        int index=car_vinyl_index(d->token);
        int part=index ? showroom_vinyl_part(0,g_vinyl_keys[index-1]) : -1;
        if(d->full || !d->colors || part<0 || !g_vinyl_parts[part].remap)continue;
        if(part==first_part)continue;
        if(!picked)first_part=part;
        int layer=picked ? 2 : 0;
        s->vinyl[s->active][layer]=(CrVinyl){.design=cr_vinyl_hash(d->token),.colour={colour}};
        picked++;
    }
    assert(picked==2);
    assert(career_car_vinyl_want(root,car,NULL)>=0);
    FeShowroomVinyl baseline=g_showroom_vinyl;
    assert(baseline.slot[0].artwork && baseline.slot[2].artwork);
    const CdPaint *paint=&cd->paint[cd_find_paint(cd,colour)];
    for(int k=0;k<CR_VINYL_LAYERS;k+=2) {
        assert(!memcmp(baseline.slot[k].colors[0],paint->rgb,3));
        assert(baseline.slot[k].colors[0][3]==paint->gloss);
    }
    int seen=0;
    for(int i=0;i<cd->nunique;i++) {
        const CdUniqueOpportunity *r=&cd->unique[i];
        s->stage=r->stage;s->outrun_wins[r->stage]=r->wins;
        CrUniqueChoice choices[CR_UNIQUE_CHOICES];
        int n=cr_unique_choices(s,cd,i,choices);
        CrAwardFlow flow={.award={CR_AWARD_UNIQUE,i},.page=CR_AWARD_CHOOSE};
        for(int j=0;j<n;j++) {
            if(choices[j].slot!=64)continue;
            fem_open_award(menu,&flow,s,cd);
            for(int k=0;k<j;k++) {
                SDL_Event e={.type=SDL_KEYDOWN};
                e.key.keysym.sym=SDLK_RIGHT;
                fem_event(menu,&e,NULL);
                assert(fem_update(menu,1.f/30).kind==FEM_REQ_NONE);
            }
            before=*s;
            unsigned slot=0;
            uint32_t key=0;
            assert(fem_visual_preview(menu,&slot,&key) && slot==64 && key==choices[j].key);
            assert(career_car_vinyl_want(root,car,menu)>=0);
            uint32_t art=g_showroom_vinyl.slot[0].artwork;
            assert(art && art!=key && g_vinyl_want_authored);
            assert(!memcmp(&before,s,sizeof before));
            if(!seen) {
                /* An invalid profile is rejected by cr_path before any file access,
                   after the host has applied the award in memory. */
                char profile[sizeof g_career.profile];
                memcpy(profile,g_career.profile,sizeof profile);
                int race=g_career.race;
                g_career.profile[0]=0;
                g_career.race=-1;
                CrAwardFlow unchanged=flow;
                SDL_Event e={.type=SDL_KEYDOWN};
                e.key.keysym.sym=SDLK_RETURN;
                fem_event(menu,&e,NULL);
                FemRequest req=fem_update(menu,1.f/30);
                assert(req.kind==FEM_REQ_AWARD_CONFIRM && req.event_id==j);
                assert(!ch_award_confirm(&g_career,&flow,req.event_id));
                assert(strstr(g_career.last,"career: save failed"));
                assert(!memcmp(&before,s,sizeof before));
                assert(!memcmp(&unchanged,&flow,sizeof flow));
                slot=0; key=0;
                assert(fem_visual_preview(menu,&slot,&key) && slot==64 && key==choices[j].key);
                assert(career_car_vinyl_want(root,car,menu)>=0);
                assert(g_showroom_vinyl.slot[0].artwork==art && g_vinyl_want_authored);
                memcpy(g_career.profile,profile,sizeof profile);
                g_career.race=race;
                e.key.keysym.sym=SDLK_ESCAPE;
                fem_event(menu,&e,NULL);
                assert(fem_update(menu,1.f/30).kind==FEM_REQ_AWARD_CLOSE);
            }
            fem_close(menu);
            assert(!fem_is_open(menu));
            assert(career_car_vinyl_want(root,car,menu)>=0);
            assert(!memcmp(g_showroom_vinyl.slot,baseline.slot,sizeof baseline.slot));
            assert(!memcmp(&before,s,sizeof before));
            CrAwardFlow accept=flow;
            assert(cr_award_confirm(&accept,s,cd,j) && s->bank==before.bank);
            CrVinyl expected={.design=key};
            CrVinyl saved[CR_VINYL_LAYERS];
            memcpy(saved,before.vinyl[before.active],sizeof saved);
            saved[0]=expected;
            assert(!memcmp(s->vinyl[s->active],saved,sizeof saved));
            size_t len=cr_serialize(s,bytes,sizeof bytes);
            assert(len && cr_parse(s,bytes,len)==ST_OK && s->active==before.active);
            assert(!memcmp(s->vinyl[s->active],saved,sizeof saved));
            assert(career_car_vinyl_want(root,car,NULL)>=0);
            assert(g_showroom_vinyl.slot[0].artwork==art && g_vinyl_want_authored);
            career_vinyl_shop(&shop,j%CR_VINYL_LAYERS);
            assert(shop.full_worn && shop.current[0] && cr_vinyl_hash(shop.current)==art);
            for(int k=0;k<CR_VINYL_LAYERS;k++) assert(!strcmp(shop.worn[k],shop.current));
            int matches=0;
            for(int k=0;k<shop.ndesign;k++) if(shop.design[k].owned) {
                assert(!shop.design[k].open && shop.design[k].full);
                matches++;
            }
            assert(matches==1);
            assert(!memcmp(&g_showroom_vinyl.slot[2],&baseline.slot[2],sizeof baseline.slot[2]));
            if(!seen) {
                /* A missing picture in this archive must not hide a different
                   layer, or make the saved award impossible to take off. */
                int part=showroom_vinyl_part(key,key);
                int ix=car_vinyl_index(shop.current)-1;
                assert(part>=0 && ix>=0 && g_vinyl_keys[ix]==art && g_vinyl_part_mask[part]);
                uint32_t mask=g_vinyl_part_mask[part];
                g_vinyl_part_mask[part]=0;
                g_vinyl_keys[ix]=g_vinyl_hash[ix]=0;
                assert(career_car_vinyl_want(root,car,NULL)>=0);
                assert(!g_showroom_vinyl.slot[0].artwork && !g_vinyl_want_token[0]);
                assert(!memcmp(&g_showroom_vinyl.slot[2],&baseline.slot[2],sizeof baseline.slot[2]));
                career_vinyl_shop(&shop,2);
                assert(shop.full_worn && cr_vinyl_hash(shop.current)==art);
                for(int k=0;k<shop.ndesign;k++) assert(!shop.design[k].owned);
                g_vinyl_keys[ix]=g_vinyl_hash[ix]=art;
                g_vinyl_part_mask[part]=mask;
            }
            int store=cd_find_shop(cd,cd_hash("CC_GRAPHICS"));
            assert(store>=0);
            int z=cd_find_zone(cd,cd->shop[store].zone_hash);
            assert(z>=0);
            float height=0;
            cr_shop_height(cd,store,&height);
            cr_shop_discover(s,cd,cd->zone[z].cx,cd->zone[z].cy,height);
            assert(cr_vinyl_shop_open(s,cd,store));
            uint32_t clear[CR_VINYL_COLORS]={0};
            int32_t cost=-1;
            assert(cr_vinyl_buy(s,cd,store,shop.layer,car,shop.current,clear,&cost)==CR_PERF_E_LOCKED);
            static CareerState installed;
            installed=*s;
            for(int k=0;k<CR_VINYL_LAYERS;k++) {
                *s=installed;
                assert(cr_vinyl_buy(s,cd,store,k,car,"",clear,&cost)==CR_PERF_OK);
                assert(!cost && s->bank==before.bank && cr_vinyl_full_layer(s,cd)<0);
                assert(!memcmp(&s->vinyl[s->active][2],&before.vinyl[before.active][2],sizeof expected));
                assert(career_car_vinyl_want(root,car,NULL)>=0);
                assert(!memcmp(&g_showroom_vinyl.slot[2],&baseline.slot[2],sizeof baseline.slot[2]));
                career_vinyl_shop(&shop,2);
                assert(shop.current[0] && !shop.full_worn);
                assert(!memcmp(shop.current_colour,before.vinyl[before.active][2].colour,sizeof shop.current_colour));
            }
            *s=before;
            seen++;
        }
        if(seen)break;
        if(n)assert(cr_award_confirm(&flow,s,cd,0));
    }
    assert(seen>0);
    printf("award vinyl: %s %d choices, preview, restore, save, shop and removal PASS\n",car,seen);
    fem_destroy(menu);
    g_career.active=0;
    clear_car_vinyl();
}

/* Exercise the resolver after the same cache reset used by a successful car
   swap. The host's screen-transition loop itself is outside this harness. */
static void check_same_model_transition(const char *root, uint32_t loan_art) {
    static CareerState saved;
    static GameCatalog catalog;
    static FeVinylShop shop;
    const char *car="350Z";
    int was_active=g_career.active;
    FeMenu *saved_menu=g_car_menu;
    const PresetCar *saved_preset=g_frontend_preset;
    saved=g_career.st;
    memset(&catalog,0,sizeof catalog);
    catalog.ncar=1;
    snprintf(catalog.car[0].name,sizeof catalog.car[0].name,"%s",car);
    FeMenu *menu=fem_create(root,&catalog,0);
    assert(menu);
    g_car_menu=menu;
    g_career.active=1;
    cr_new_stage0(&g_career.st,&g_career.cd,0);
    g_career.st.intro_done=1;
    snprintf(g_career.st.car,sizeof g_career.st.car,"%s",car);
    fem_open(menu,FEM_SCR_MAIN);
    g_frontend_preset=frontend_preset(root);
    assert(g_frontend_preset && !strcmp(g_frontend_preset->car,car));
    clear_car_vinyl();
    assert(career_car_vinyl_want(root,car,menu)>=0);
    assert(g_showroom_vinyl.slot[0].artwork==loan_art && loan_art);

    /* Enter stock Quick Race with the same model and reset as the host does
       after its reload. The active loan must not leak into stock. */
    fem_open(menu,FEM_SCR_QR_CAR);
    assert(fem_car_setup(menu)==FEM_CAR_STOCK);
    assert(fem_take_car_reload(menu));
    g_frontend_preset=NULL;
    clear_car_vinyl();
    (void)career_car_vinyl_want(root,car,menu);
    assert(!g_showroom_vinyl.slot[0].artwork && !g_vinyl_want_token[0]);

    /* Use an actual 350Z shop design different from the loan artwork. */
    fem_open(menu,FEM_SCR_CAREER);
    cr_new(&g_career.st,&g_career.cd,car);
    load_vinyl_catalog(root,car);
    career_vinyl_shop(&shop,0);
    uint32_t owned_art=0;
    for(int i=0;i<shop.ndesign;i++) {
        int index=car_vinyl_index(shop.design[i].token);
        int part=index ? showroom_vinyl_part(0,g_vinyl_keys[index-1]) : -1;
        if(part<0 || !g_vinyl_part_mask[part] || g_vinyl_part_artwork[part]==loan_art)continue;
        g_career.st.vinyl[g_career.st.active][0].design=cr_vinyl_hash(shop.design[i].token);
        owned_art=g_vinyl_part_artwork[part];
        break;
    }
    assert(owned_art);
    clear_car_vinyl();
    assert(career_car_vinyl_want(root,car,menu)>=0);
    assert(g_showroom_vinyl.slot[0].artwork==owned_art);
    clear_car_vinyl();
    assert(career_car_vinyl_want(root,car,menu)>=0);
    assert(g_showroom_vinyl.slot[0].artwork==owned_art);

    cr_new_stage0(&g_career.st,&g_career.cd,0);
    g_career.st.intro_done=1;
    snprintf(g_career.st.car,sizeof g_career.st.car,"%s",car);
    fem_open(menu,FEM_SCR_MAIN);
    g_frontend_preset=NULL;
    assert(selected_car_loan(car));
    clear_car_vinyl();
    assert(career_car_vinyl_want(root,car,menu)>=0);
    assert(g_showroom_vinyl.slot[0].artwork==loan_art);
    clear_car_vinyl();
    assert(career_car_vinyl_want(root,car,menu)>=0);
    assert(g_showroom_vinyl.slot[0].artwork==loan_art);

    clear_car_vinyl();
    g_career.st=saved;
    g_career.active=was_active;
    g_car_menu=saved_menu;
    g_frontend_preset=saved_preset;
    fem_destroy(menu);
}

static void check_vinyl_cli_pick(void) {
    char names[][40] = {"SKYLINE_ART_F_12_MASK", "SKYLINE_ART_F_12_EXTRA",
                        "SKYLINE_ART_F_12", "OTHER"};
    assert(vinyl_cli_pick(names, 4, "SKYLINE_ART_F_12") == 3);
    assert(vinyl_cli_pick(names, 4, "skyline_art_f_12") == 3);
    assert(vinyl_cli_pick(names, 4, "art_f_12") == 1);
    assert(vinyl_cli_pick(names, 4, "missing") == 0);
}

int main(int argc, char **argv) {
    enum { W=800, H=600 };
    check_vinyl_cli_pick();
    if (argc != 3) return 2;
    assert(SDL_Init(SDL_INIT_VIDEO)==0);
    assert(rhi_prepare_window(RHI_BACKEND_DEFAULT)==RHI_OK);
    SDL_Window *window=SDL_CreateWindow("showroom capture",0,0,W,H,SDL_WINDOW_HIDDEN|rhi_window_flags(RHI_BACKEND_DEFAULT));
    assert(window);
    RhiDeviceDesc dev={RHI_BACKEND_DEFAULT,0,window};
    assert(rhi_device_create(&dev)==RHI_OK);
    MainPreview no_profile=main_preview_for_profile(argv[1],NULL,0);
    assert(no_profile.preset && !strcmp(no_profile.car,"350Z"));
    static StProfile profile;
    st_profile_defaults(&profile, 0);
    MainPreview fresh=main_preview_for_profile(argv[1],&profile,0);
    assert(fresh.preset && !strcmp(fresh.car,"350Z"));
    MainPreview startup_owned=main_preview_for_profile(argv[1],&profile,1);
    assert(!startup_owned.preset && !strcmp(startup_owned.car,"RX8"));
    /* A loan is not ownership; browsing never bypasses that gate. */
    const char *browsed[]={"COROLLA","PEUGOT","RX8","GOLF"};
    for (unsigned j=0;j<sizeof browsed/sizeof *browsed;j++) {
        uint32_t key=main_preview_stock_key(browsed[j]);
        for(int i=0;i<4;i++)profile.raw[ST_OFF_QR_CAR_KEY+i]=(unsigned char)(key>>(8*i));
        MainPreview loan=main_preview_for_profile(argv[1],&profile,0);
        MainPreview after_buy=main_preview_for_profile(argv[1],&profile,1);
        assert(loan.preset && !strcmp(loan.car,"350Z"));
        assert(!after_buy.preset && !strcmp(after_buy.car,browsed[j]));
    }
    uint32_t selected=main_preview_stock_key("GOLF");
    for(int i=0;i<4;i++)profile.raw[ST_OFF_QR_CAR_KEY+i]=(unsigned char)(selected>>(8*i));
    MainPreview no_owned=main_preview_for_profile(argv[1],&profile,0);
    MainPreview owned=main_preview_for_profile(argv[1],&profile,1);
    assert(no_owned.preset && !strcmp(no_owned.car,"350Z"));
    assert(!owned.preset && !strcmp(owned.car,"GOLF"));
    g_frontend_preset=frontend_preset(argv[1]);
    assert(g_frontend_preset && !strcmp(g_frontend_preset->car,"350Z"));
    GarageConfig preset_config={0};
    assert(car_look_saved(NULL,"350Z",&preset_config)==ST_OK && preset_config.rim_style==g_frontend_preset->rim_style);
    static CarSwitchCandidate candidate;
    CarSkinBinding active={.slot=101,.atlas=102,.name="ACTIVE"};
    car_skin_select(&active);
    assert(prepare_car_switch(&candidate,argv[1],g_frontend_preset->car,&g_frontend_preset->cfg));
    assert(g_car_skin_slot==101 && g_car_skin_atlas==102 && !strcmp(g_car_skin_name,"ACTIVE"));
    car_skin_select(&candidate.skin);
    assert(!strcmp(g_car_skin_name,g_frontend_preset->car));
    assert(ch_init(&g_career,argv[1],NULL));
    stock_paint_part_count=cd_parse_paint(stock_paint_parts,candidate.globaldata,candidate.globallen);
    g_vinyl_part_count=cd_parse_vinyl_parts(g_vinyl_parts,sizeof g_vinyl_parts/sizeof g_vinyl_parts[0],candidate.globaldata,candidate.globallen);
    g_dbg.vinyl_request=-1;
    assert(career_car_vinyl_want(argv[1],candidate.profile.name,NULL)>=0);
    char path[1024];
    snprintf(path,sizeof path,"%s/CARS/WHEELS/GEOMETRY_%s.BIN",argv[1],g_frontend_preset->rim_brand);
    long wheel_len=0,tex_len=0;
    unsigned char *wheel_data=n2_read_file(path,&wheel_len);
    snprintf(path,sizeof path,"%s/CARS/WHEELS/TEXTURES.BIN",argv[1]);
    unsigned char *tex_data=n2_read_file(path,&tex_len);
    uint32_t keys[1024]; int nkeys=n2_car_tex_keys(tex_data,tex_len,keys,1024);
    N2Scene rims={0};GpuMesh *rim_gpu=NULL;int rim_count=0,rim_mode=0;RhiTexture rim_tex={0};
    assert(wheel_data && tex_data && load_rim_style(wheel_data,wheel_len,keys,nkeys,g_frontend_preset->rim_style,0,&rims,&rim_gpu,&rim_count,tex_data,tex_len,&rim_tex,&rim_mode,candidate.profile.wheel_r));
    int idx=cd_find_paint(&g_career.cd,g_frontend_preset->paint[0]);assert(idx>=0);
    const CdPaint *paint=&g_career.cd.paint[idx];
    float rgb[3]={paint->rgb[0]/255.f,paint->rgb[1]/255.f,paint->rgb[2]/255.f};
    FeShowroomPaintAtlas atlas={0};
    RhiTexture atlas_tex=fe_showroom_select_paint_atlas(&atlas,paint,candidate.paint.part,candidate.paint.atlas,(RhiTexture){0},g_showroom_vinyl,candidate.profile.name,candidate.texdata,candidate.texlen,1);
    FeShowroomVinylSlot original=g_showroom_vinyl.slot[0];
    assert(original.artwork && original.mask && atlas_tex.id && atlas.texture.id==atlas_tex.id);
    FeShowroom *room=fe_showroom_load(argv[1]);assert(room);
    static GameCatalog catalog;
    catalog.ncar=1;snprintf(catalog.car[0].name,sizeof catalog.car[0].name,"GOLF");
    FeMenu *menu=fem_create(argv[1],&catalog,0);assert(menu);
    fem_profile_handle(menu)->valid=0;assert(!fem_current_profile(menu));
    fem_set_current(menu,candidate.profile.name,NULL);fem_open(menu,FEM_SCR_MAIN);
    assert(fem_showroom_car_ready(menu,candidate.profile.name));
    FeShowroomCamera camera={0};FeShowroomLotInput input={0};
    float wheels[4][16],brakes[4][16];ai_wheel_matrices(&candidate.wheel,1,0,0,NULL,wheels,brakes);
    FeShowroomLook look={0};look.car_name=candidate.profile.name;look.modes=candidate.mode;look.widebody=candidate.config.widebody;
    look.fitted_valid=candidate.wheel.fitted_valid;
    memcpy(look.fitted_radius,candidate.wheel.fitted_radius,sizeof look.fitted_radius);
    memcpy(look.fitted_mount_z,candidate.wheel.fitted_mount_z,sizeof look.fitted_mount_z);
    fe_showroom_bulb_rgb(NULL,0,look.bulb_rgb);
    unsigned char *pixels=malloc(W*H*3);assert(pixels);
    for(int frame=0;frame<60;frame++) {
        fem_update(menu,1.f/30.f);
        fe_showroom_camera_update_sim(&camera,0,0,1.f/30.f,1.f/30.f,input);
        assert(rhi_frame_begin(NULL)==RHI_OK);
        const float black[4]={0,0,0,1};rhi_cmd_clear_main(black,1);
        assert(fe_showroom_draw(room,W,H,&camera,1.f/30.f,&candidate.scene,candidate.gpu,candidate.stock_wheel,0,0,(const float (*)[16])wheels,candidate.profile.ride,candidate.bb,rgb,paint->material,paint->gloss/255.f,candidate.tex_keys,candidate.textures,candidate.alpha,candidate.ntextures,atlas_tex,(RhiTexture){0},(RhiTexture){0},0,candidate.data,candidate.len,0,0,0,&rims,rim_gpu,rim_count,rim_tex,rim_mode,&look)>0);
        fem_set_showroom(menu,1);fem_draw(menu,W,H);
        if(frame==59)assert(rhi_read_pixels(0,0,W,H,RHI_READ_RGB8,pixels,0)==RHI_OK);
        rhi_frame_end();
    }
    FILE *f=fopen(argv[2],"wb");assert(f);
    png_image img={0};img.version=PNG_IMAGE_VERSION;img.width=W;img.height=H;img.format=PNG_FORMAT_RGB;
    assert(png_image_write_to_stdio(&img,f,0,pixels,W*3,NULL));assert(!fclose(f));
    /* Loading the same model for a new career releases the menu's catalogue.
       Neither a previous token nor an owned car can supply the loan artwork. */
    g_frontend_preset=NULL;
    const char *car=candidate.profile.name;
    g_career.active=1;
    g_career.st.intro_done=1;
    snprintf(g_career.st.car,sizeof g_career.st.car,"%s",car);
    assert(!g_career.st.nowned);
    clear_car_vinyl();
    assert(career_car_vinyl_want(argv[1],car,NULL)==1);
    assert(g_showroom_vinyl.slot[0].artwork==original.artwork);
    assert(g_showroom_vinyl.slot[0].mask==original.mask);
    assert(career_car_vinyl_want(argv[1],car,NULL)==0);
    FeShowroomPaintAtlas driving={0};
    RhiTexture worn=fe_showroom_select_paint_atlas(&driving,career_car_paint(car,0),
        candidate.paint.part,candidate.paint.atlas,(RhiTexture){0},g_showroom_vinyl,
        car,candidate.texdata,candidate.texlen,1);
    assert(worn.id && worn.id==driving.texture.id);
    rhi_texture_destroy(worn);
    g_career.active=0;
    assert(career_car_vinyl_want(argv[1],car,NULL)==1);
    assert(!g_vinyl_want_token[0] && !g_showroom_vinyl.slot[0].artwork);
    clear_car_vinyl();
    check_same_model_transition(argv[1],original.artwork);
    fem_open(menu,FEM_SCR_QR_CAR);
    assert(fem_showroom_car_ready(menu,"GOLF"));
    assert(!fem_showroom_car_ready(menu,"350Z"));
    check_award_vinyl(argv[1],"CIVIC");
    check_award_vinyl(argv[1],"350Z");
    check_award_vinyl(argv[1],"240SX");
    puts("fe_main_preview_check: PASS");
    return 0;
}

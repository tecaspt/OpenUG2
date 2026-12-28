static int menu4_unused_game_main(int, char **);
#define main menu4_unused_game_main
#include "../src/main.c"
#undef main
#include <png.h>
#include <assert.h>

int main(int argc, char **argv) {
    enum { W=800, H=600 };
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
    assert(cd_load(&g_career.cd,argv[1]));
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
    assert(wheel_data && tex_data && load_rim_style(wheel_data,wheel_len,keys,nkeys,g_frontend_preset->rim_style,&rims,&rim_gpu,&rim_count,tex_data,tex_len,&rim_tex,&rim_mode,candidate.profile.wheel_r));
    int idx=cd_find_paint(&g_career.cd,g_frontend_preset->paint[0]);assert(idx>=0);
    const CdPaint *paint=&g_career.cd.paint[idx];
    float rgb[3]={paint->rgb[0]/255.f,paint->rgb[1]/255.f,paint->rgb[2]/255.f};
    FeShowroomPaintAtlas atlas={0};
    RhiTexture atlas_tex=fe_showroom_select_paint_atlas(&atlas,paint,candidate.paint.part,candidate.paint.atlas,(RhiTexture){0},g_showroom_vinyl,candidate.profile.name,candidate.texdata,candidate.texlen,1);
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
    fem_open(menu,FEM_SCR_QR_CAR);
    assert(fem_showroom_car_ready(menu,"GOLF"));
    assert(!fem_showroom_car_ready(menu,"350Z"));
    puts("fe_main_preview_check: PASS");
    return 0;
}

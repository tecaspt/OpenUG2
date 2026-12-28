/* Capture a stock car and the authored lot screen from the normal scene renderer. */
static int lot_unused_game_main(int, char **);
#define main lot_unused_game_main
#include "../src/main.c"
#undef main
#include <assert.h>
#include <png.h>

int main(int argc, char **argv) {
    enum { W = 640, H = 480 };
    if (argc != 4) return 2;
    const char *names[] = {"MIATA", "COROLLA", "350Z", "HUMMER", "PEUGOT", "FOCUS"};
    int selected = -1;
    for (int i=0;i<6;i++)if(!strcmp(argv[2],names[i]))selected=i;
    if (selected < 0) return 2;
    assert(SDL_Init(SDL_INIT_VIDEO) == 0);
    assert(rhi_prepare_window(RHI_BACKEND_DEFAULT) == RHI_OK);
    SDL_Window *window = SDL_CreateWindow("lot capture",0,0,W,H,SDL_WINDOW_HIDDEN|rhi_window_flags(RHI_BACKEND_DEFAULT));
    assert(window);
    RhiDeviceDesc dev = {RHI_BACKEND_DEFAULT,0,window};
    assert(rhi_device_create(&dev) == RHI_OK);
    static CarSwitchCandidate candidate;
    assert(prepare_car_switch(&candidate,argv[1],names[selected],NULL));
    FeShowroom *room = fe_showroom_load_platform(argv[1],"CarLot01.BIN");
    assert(room);
    static GameCatalog catalog;
    FeLotCar lot[6] = {0};
    catalog.ncar = 6;
    for (int i=0;i<6;i++) {
        snprintf(catalog.car[i].name,sizeof catalog.car[i].name,"%s",names[i]);
        snprintf(lot[i].name,sizeof lot[i].name,"%s",names[i]);
        lot[i].owned = i < selected;
        lot[i].price = 10000;
    }
    FeMenu *menu = fem_create(argv[1],&catalog,0); assert(menu);
    fem_set_current(menu,names[selected],NULL);
    fem_open_lot(menu,lot,6,0,20000);
    assert(fem_screen(menu)==FEM_SCR_CAREER_LOT);
    FeShowroomCamera camera={0}; FeShowroomLotInput input={0};
    float wheels[4][16],brakes[4][16];
    ai_wheel_matrices(&candidate.wheel,1,0,0,NULL,wheels,brakes);
    FeShowroomLook look={0}; look.car_name=names[selected]; look.modes=candidate.mode;
    look.fitted_valid=candidate.wheel.fitted_valid;
    memcpy(look.fitted_radius,candidate.wheel.fitted_radius,sizeof look.fitted_radius);
    memcpy(look.fitted_mount_z,candidate.wheel.fitted_mount_z,sizeof look.fitted_mount_z);
    fe_showroom_bulb_rgb(NULL,0,look.bulb_rgb);
    const CdPaint *paint=candidate.paint.part;
    float rgb[3]={.7f,.7f,.7f};
    if(paint)for(int c=0;c<3;c++)rgb[c]=paint->rgb[c]/255.f;
    unsigned char *pixels=malloc(W*H*3); assert(pixels);
    int camera_class=fe_showroom_camera_class(candidate.globaldata,candidate.globallen,names[selected]);
    for(int frame=0;frame<60;frame++) {
        fem_update(menu,1.f/30.f);
        fe_showroom_camera_update_sim(&camera,camera_class,1,1.f/30.f,1.f/30.f,input);
        assert(rhi_frame_begin(NULL)==RHI_OK);
        const float black[4]={0,0,0,1};rhi_cmd_clear_main(black,1);
        assert(fe_showroom_draw(room,W,H,&camera,1.f/30.f,&candidate.scene,candidate.gpu,
            candidate.stock_wheel,0,0,(const float (*)[16])wheels,candidate.profile.ride,candidate.bb,rgb,
            paint?paint->material:0u,paint?paint->gloss/255.f:1.f,candidate.tex_keys,candidate.textures,
            candidate.alpha,candidate.ntextures,candidate.paint.atlas,(RhiTexture){0},(RhiTexture){0},0,
            candidate.data,candidate.len,1,0,0,NULL,NULL,0,(RhiTexture){0},0,&look)>0);
        const float expected_body = !strcmp(argv[2],"COROLLA")?.1845f:
            !strcmp(argv[2],"350Z")?.32018f:!strcmp(argv[2],"HUMMER")?.56152f:0;
        if(expected_body)assert(fabsf(fe_showroom_car_height(room)-expected_body)<1e-5f);
        fem_set_showroom(menu,1);fem_draw(menu,W,H);
        if(frame==59)assert(rhi_read_pixels(0,0,W,H,RHI_READ_RGB8,pixels,0)==RHI_OK);
        rhi_frame_end();
    }
    FILE *f=fopen(argv[3],"wb"); assert(f);
    png_image img={0};img.version=PNG_IMAGE_VERSION;img.width=W;img.height=H;img.format=PNG_FORMAT_RGB;
    assert(png_image_write_to_stdio(&img,f,0,pixels,W*3,NULL));assert(!fclose(f));
    return 0;
}

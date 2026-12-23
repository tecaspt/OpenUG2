/* Synthetic street fixture captured through the production world batch path. */
#include "render.h"
#include "fe_showroom.h"
#include "render_target.h"
#include <string.h>
#include <SDL.h>
#include <png.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    enum { W=256, H=256 };
    if (argc != 2 && argc != 4) { fprintf(stderr,"usage: %s OUTPUT.png [showroom|driving DATA]\n",argv[0]); return 2; }
    int showroom=argc==4 && !strcmp(argv[2],"showroom");
    int driving=argc==4 && !strcmp(argv[2],"driving");
    if(argc==4 && !showroom && !driving) return 2;
    if (SDL_Init(SDL_INIT_VIDEO) || rhi_prepare_window(RHI_BACKEND_DEFAULT)!=RHI_OK) return 77;
    Uint32 flags=rhi_window_flags(RHI_BACKEND_DEFAULT)|SDL_WINDOW_HIDDEN;
#ifdef N2_VULKAN
    flags &= ~(Uint32)SDL_WINDOW_VULKAN;
#endif
    SDL_Window *window=SDL_CreateWindow("street capture",0,0,W,H,flags);
    if(!window) { SDL_Quit(); return 77; }
    RhiDeviceDesc dev={RHI_BACKEND_DEFAULT,0,window};
    if(rhi_device_create(&dev)!=RHI_OK) { SDL_DestroyWindow(window); SDL_Quit(); return 77; }
    float ground[]={-10,0,0,0,0, 10,0,0,1,0, 10,20,0,1,1, -10,20,0,0,1};
    float wall[]={-3,8,0,0,0, 3,8,0,1,0, 3,8,5,1,1, -3,8,5,0,1};
    uint16_t indices[]={0,1,2,0,2,3}; N2Mesh meshes[2]={{0},{0}};
    for(int i=0;i<2;i++) { meshes[i].verts=i?wall:ground; meshes[i].idx=indices; meshes[i].nverts=4; meshes[i].nidx=6; meshes[i].cat=i?N2_OTHER:N2_ROAD; meshes[i].world_solid_flags=i?0:0x40; }
    N2Scene scene={0}; scene.meshes=meshes; scene.count=2;
    float bounds[2][4]={{-10,0,10,20},{-3,8,3,8}}; RhiTexture textures[2]={{0},{0}};
    N2Batch *batches=NULL; int map[2];
    int count=upload_world_batches(&scene,bounds,textures,(RhiTexture){0},&batches,NULL,map,NULL);
    RProg r=render_program(); UG2WorldPipelines pipes; render_world_pipelines(&r,&pipes);
    unsigned char *pixels=malloc(W*H*3); int ok=count==2 && batches[map[0]].wettable && !batches[map[1]].wettable && pixels && r.shader.id;
    N2Scene car={0}; GpuMesh *car_gpu=NULL; unsigned char *geometry=NULL; long geometry_len=0;
    float wheels[4][16]={{0}}, car_bounds[6]={0}, paint[3]={.7f,.08f,.04f};
    if(showroom || driving) {
        char path[1024]; snprintf(path,sizeof path,"%s/CARS/350Z/GEOMETRY.BIN",argv[3]);
        geometry=n2_read_file(path,&geometry_len); N2CarConfig config={0};
        if(!geometry || n2_load_car(geometry,geometry_len,&car,NULL,0,&config)<=0 || !(car_gpu=upload_scene(&car))) ok=0;
        for(int i=0;i<4;i++) { wheels[i][0]=wheels[i][5]=wheels[i][10]=wheels[i][15]=1; wheels[i][12]=i<2?1.25f:-1.25f; wheels[i][13]=i%2?-.8f:.8f; }
        car_bounds[2]=-.3f; car_bounds[4]=.9f;
    }
    int stock_wheel=-1;
    for(int i=0;i<car.count;i++) if(car.meshes[i].car_mount==N2_MOUNT_WHEEL) { stock_wheel=i; break; }
    FeShowroomLook look_config={0};
    RenderTarget target={0}; RoadReflectionTarget reflection={0};
    FeShowroom *room=showroom ? fe_showroom_load(argv[3]) : NULL;
    if(showroom && !room) ok=0;
    if(ok) ok=rhi_frame_begin(NULL)==RHI_OK;
    if(ok) {
        const float black[4]={0,0,0,1};
        if(driving) { const float tint[7]={189,62,113,0.88f,0,0,0.091f}; render_target_set_tint(&target,tint); ok=render_target_begin(&target,W,H,1); }
        if(ok) ok=rhi_cmd_clear_main(black,1)==RHI_OK;
        if(showroom) {
            FeShowroomCamera camera={0}; FeShowroomLotInput input={0};
            fe_showroom_camera_update(&camera,0,0,1.0f/30.0f,input);
            RhiTexture none={0};
            ok=fe_showroom_draw(room,W,H,&camera,1.0f/30.0f,&car,car_gpu,stock_wheel,0,0,
                (const float (*)[16])wheels,.33f,car_bounds,paint,0,1,NULL,NULL,NULL,0,
                none,none,none,0,NULL,0,0,0,1,NULL,NULL,0,none,0,&look_config)>0;
        } else {
        float cam[]={0,-4,3},look[]={0,1,-.15f},p[16],v[16],mvp[16];
        mat_persp(1.1f,1,.1f,60,p);mat_lookat(cam,look,v);mat_mul(p,v,mvp);
        ug2_copy(r.p->uMVP,mvp,16);ug2_copy(r.p->uCamPos,cam,3);r.p->uUnlit=1;r.p->uAlpha=1;
        if(driving) {
            float lamp_model[16]; const float anchors[4][4]={{0,.65f,.7f,1},{0,-.65f,.7f,1},{0},{0}};
            mat_trans(0,3,.4f,lamp_model); render_headlights(&r,lamp_model,anchors,0,4,35,1);
            r.p->uUnlit=0; r.p->uAmbient=.3f; r.p->uDiffuse=.8f; r.p->uWetness=1;
            ug2_vec3(r.p->uLight,.3f,.4f,.8f);
        }
        if(driving && render_road_reflection_target(&r,&reflection,batches,count,NULL,0,mvp,0,3,NULL,NULL)<0) ok=0;
        rhi_cmd_bind_pipeline(pipes.opaque);
        ug2_vec3(r.p->uColor,.12f,.12f,.12f);render_draw_batch(&batches[map[0]]);
        ug2_vec3(r.p->uColor,1,.02f,1);render_draw_batch(&batches[map[1]]);
        if(driving) {
            float model[16],cmvp[16]; mat_trans(0,3,.4f,model); mat_mul(mvp,model,cmvp);
            ug2_copy(r.p->uMVP,cmvp,16); render_model(&r,model); ug2_vec3(r.p->uColor,.7f,.08f,.04f);
            for(int i=0;i<car.count;i++) if(car.meshes[i].car_mount==N2_MOUNT_BODY) render_draw_gpumesh(&car_gpu[i]);
            render_model(&r,NULL); ug2_copy(r.p->uMVP,mvp,16);
            if(render_road_reflection_apply(&r,&reflection,batches,count,mvp)<0) ok=0;
            render_target_present(&target); if(!target.post.history_valid) ok=0;
        }
        }
        if(ok) ok=rhi_read_pixels(0,0,W,H,RHI_READ_RGB8,pixels,0)==RHI_OK;
        rhi_frame_end();
    }
    if(ok) { FILE *f=fopen(argv[1],"wb"); png_image image={0}; image.version=PNG_IMAGE_VERSION;image.width=W;image.height=H;image.format=PNG_FORMAT_RGB;ok=f && png_image_write_to_stdio(&image,f,0,pixels,-W*3,NULL);if(f && fclose(f))ok=0; }
    if(!ok) fprintf(stderr,"street capture failed\n");
    free_road_reflection_target(&reflection); render_target_destroy(&target);
    if(car_gpu) free_scene_gpu(car_gpu,car.count);
    n2_free_scene(&car); free(geometry);
    free(pixels);if(room) fe_showroom_free(room);render_batch_array_free(&batches,&count);rhi_device_destroy();SDL_DestroyWindow(window);SDL_Quit();return ok?0:1;
}

/* Headless authored UI rendering and texture lifetime test. */
#include "ugui/ugui_gl.h"
#include "rhi.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
extern unsigned rhi_vk_validation_messages;
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#x); return 1; } } while (0)
static int pixel(int x, int y, int r, int g, int b) {
    unsigned char p[4];
    if (rhi_read_pixels(x,y,1,1,RHI_READ_RGBA8,p,0)!=RHI_OK) return 0;
    if (abs(p[0]-r)>3 || abs(p[1]-g)>3 || abs(p[2]-b)>3) {
        fprintf(stderr,"pixel %d,%d = %u,%u,%u expected %d,%d,%d\n",x,y,p[0],p[1],p[2],r,g,b); return 0;
    }
    return 1;
}
int main(void) {
    if (SDL_Init(SDL_INIT_VIDEO)) return 77;
    SDL_Window *w = SDL_CreateWindow("ugui",0,0,320,180,SDL_WINDOW_HIDDEN);
    if (!w) { SDL_Quit(); return 77; }
    RhiDeviceDesc desc = {RHI_BACKEND_VULKAN,0,w};
    if (rhi_device_create(&desc)!=RHI_OK) { SDL_DestroyWindow(w); SDL_Quit(); return 77; }
    UgGL *g=ug_gl_create(); CHECK(g);
    UgCanvas cv; ug_cv_init(&cv);
    unsigned char red[] = {255,0,0,255}, green[] = {0,255,0,255};
    UgTexture textures[2] = {{0}};
    textures[0].w=textures[0].h=1; textures[0].rgba=red;
    textures[1].w=textures[1].h=1; textures[1].rgba=green; textures[1].blend=UG_TEX_BLEND_ADDITIVE;
    UgTexLib lib = {0}; lib.t=textures; lib.n=2; ug_gl_set_texlib(g,&lib);
    ug_cv_flat_rect(&cv,(UgRect){-400,-240,800,480},(UgColor){0,0,255,255});
    ug_cv_flat_rect(&cv,(UgRect){-200,-100,100,100},(UgColor){255,255,255,128});
    ug_cv_image(&cv,0,-100,100,0,0,0,1,1,1,(UgColor){255,255,255,255});
    ug_cv_image(&cv,0,-100,100,0,0,0,1,1,2,(UgColor){255,255,255,128});
    CHECK(rhi_frame_begin(NULL)==RHI_OK);
    const float black[]={0,0,0,1}; CHECK(rhi_cmd_clear_main(black,1)==RHI_OK);
    ug_gl_render(g,&cv,320,180);
    CHECK(pixel(10,90,0,0,0));
    CHECK(pixel(80,90,0,0,255));
    CHECK(pixel(94,71,128,128,255));
    CHECK(pixel(178,71,254,127,0));
    CHECK(rhi_frame_end()==RHI_OK);
    ug_gl_forget_texture(g,0); red[0]=0; red[2]=255;
    ug_cv_clear(&cv); ug_cv_image(&cv,-100,-100,100,100,0,0,1,1,1,(UgColor){255,255,255,255});
    CHECK(rhi_frame_begin(NULL)==RHI_OK); CHECK(rhi_cmd_clear_main(black,1)==RHI_OK);
    ug_gl_render_overlay(g,&cv,320,180); CHECK(pixel(160,90,0,0,254));
    CHECK(rhi_frame_end()==RHI_OK); CHECK(rhi_vk_validation_messages==0);
    ug_cv_free(&cv); ug_gl_destroy(g); rhi_device_destroy(); SDL_DestroyWindow(w); SDL_Quit();
    puts("ugui RHI: PASS"); return 0;
}

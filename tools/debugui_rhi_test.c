#include "debugui_rhi.h"
#include <SDL.h>
#include <stdio.h>
#include <stdint.h>
extern unsigned rhi_vk_validation_messages;
typedef struct Vertex { float pos[2], uv[2]; uint32_t color; } Vertex;
int main(void) {
    if (SDL_Init(SDL_INIT_VIDEO)) return 77;
    SDL_Window *win = SDL_CreateWindow("overlay test", 0, 0, 64, 64, SDL_WINDOW_HIDDEN);
    if (!win) { SDL_Quit(); return 77; }
    RhiDeviceDesc desc = {RHI_BACKEND_VULKAN, 0, win};
    if (rhi_device_create(&desc) != RHI_OK) { SDL_DestroyWindow(win); SDL_Quit(); return 77; }
    const unsigned char atlas[] = {255, 0, 0, 255};
    const Vertex verts[] = {{{0,0},{0.5f,0.5f},0xffffffff}, {{64,0},{0.5f,0.5f},0xffffffff},
                            {{64,64},{0.5f,0.5f},0xffffffff}, {{0,64},{0.5f,0.5f},0xffffffff}};
    const uint16_t indices[] = {0,1,2,0,2,3};
    const float clear[] = {0,0,0,1}; unsigned char pixels[64*64*4]; int fail = 0;
    if (!debugui_rhi_init(atlas, 1, 1)) fail = 1;
    RhiFrameInfo frame;
    if (!fail && rhi_frame_begin(&frame) == RHI_OK) {
        rhi_cmd_clear_main(clear, 1);
        debugui_rhi_begin(0,0,64,64,64,64);
        if (!debugui_rhi_upload(verts,sizeof verts,indices,sizeof indices)) fail = 1;
        debugui_rhi_draw(0,0,6,debugui_rhi_font(),8,32,24,24);
        debugui_rhi_end();
        if (rhi_read_pixels(0,0,64,64,RHI_READ_RGBA8,pixels,0) != RHI_OK) fail = 1;
        for (int y=0;y<64;y++) for (int x=0;x<64;x++) {
            unsigned char *p = pixels + (y*64+x)*4;
            int red = x>=8 && x<32 && y>=8 && y<32;
            if (p[0] != (red ? 255 : 0) || p[1] || p[2]) fail = 1;
        }
        rhi_frame_end();
    } else fail = 1;
    debugui_rhi_shutdown(); rhi_device_destroy();
    if (rhi_vk_validation_messages) fail = 1;
    SDL_DestroyWindow(win); SDL_Quit();
    puts(fail ? "debugui RHI pixel test failed" : "debugui RHI pixel test passed");
    return fail;
}

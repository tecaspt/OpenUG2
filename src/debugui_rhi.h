#ifndef DEBUGUI_RHI_H
#define DEBUGUI_RHI_H
#include "rhi.h"
#ifdef __cplusplus
extern "C" {
#endif
int debugui_rhi_init(const unsigned char *pixels, int width, int height);
void debugui_rhi_shutdown(void);
RhiTexture debugui_rhi_font(void);
void debugui_rhi_begin(float left, float top, float width, float height, int fb_width, int fb_height);
int debugui_rhi_upload(const void *vertices, size_t vertex_bytes, const void *indices, size_t index_bytes);
void debugui_rhi_draw(unsigned int vertex_offset, unsigned int first_index, unsigned int count,
                      RhiTexture texture, int x, int y, int width, int height);
void debugui_rhi_end(void);
#ifdef __cplusplus
}
#endif
#endif

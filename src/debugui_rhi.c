/* Renderer for the debug overlay. Vertex layout is ImDrawVert's pos/uv/RGBA8. */
#include "debugui_rhi.h"
#include <string.h>
static RhiTexture font;
static RhiShader shader;
static RhiPipeline pipeline;
static RhiBuffer vb, ib;
static RhiStateSnapshot saved;
static const RhiParamField fields[] = {{"projection", RHI_PARAM_MAT4, 0, 1}};
static const RhiParamLayout layout = {fields, 1, 64, "debugui"};
static const RhiParamLayout *blocks[] = {&layout};
static const char *attrs[] = {"pos", "uv", "color"};
int debugui_rhi_init(const unsigned char *pixels, int width, int height) {
    RhiTextureDesc td = {RHI_TEXTURE_2D, RHI_FORMAT_RGBA8, width, height, RHI_TEXTURE_SAMPLED};
    RhiSamplerDesc sd = {RHI_FILTER_LINEAR, RHI_FILTER_LINEAR, RHI_MIP_NONE, RHI_WRAP_CLAMP, RHI_WRAP_CLAMP, 1};
    RhiShaderDesc sh = {NULL, NULL, attrs, 3, "debugui", blocks, 1};
    RhiBufferDesc bd = {RHI_BUFFER_VERTEX, RHI_UPDATE_STREAM, 0, NULL};
    RhiPipelineDesc pd;
    font = rhi_texture_create(&td);
    if (!font.id || rhi_texture_upload(font, 0, 0, pixels, (size_t)width * height * 4) != RHI_OK ||
        rhi_texture_set_sampler(font, rhi_sampler_create(&sd)) != RHI_OK) goto fail;
    shader = rhi_shader_create(&sh);
    vb = rhi_buffer_create(&bd); bd.usage = RHI_BUFFER_INDEX; ib = rhi_buffer_create(&bd);
    if (!shader.id || !vb.id || !ib.id) goto fail;
    rhi_pipeline_desc_init(&pd); pd.shader = shader;
    pd.vertex.attrib_count = 3; pd.vertex.stride[0] = 20;
    pd.vertex.attribs[0] = (RhiVertexAttrib){0, 0, 0, RHI_VERTEX_FLOAT2};
    pd.vertex.attribs[1] = (RhiVertexAttrib){1, 0, 8, RHI_VERTEX_FLOAT2};
    pd.vertex.attribs[2] = (RhiVertexAttrib){2, 0, 16, RHI_VERTEX_UNORM8X4};
    pd.depth_write = 0; pd.blend = 1;
    pd.src_rgb = RHI_BLEND_SRC_ALPHA; pd.dst_rgb = RHI_BLEND_ONE_MINUS_SRC_ALPHA;
    pd.src_alpha = RHI_BLEND_ONE; pd.dst_alpha = RHI_BLEND_ONE_MINUS_SRC_ALPHA;
    pipeline = rhi_pipeline_create(&pd);
    if (!pipeline.id) goto fail;
    return 1;
fail: debugui_rhi_shutdown(); return 0;
}
void debugui_rhi_shutdown(void) {
    rhi_buffer_destroy(vb); rhi_buffer_destroy(ib); rhi_shader_destroy(shader); rhi_texture_destroy(font);
    memset(&vb, 0, sizeof vb); memset(&ib, 0, sizeof ib); memset(&shader, 0, sizeof shader);
    memset(&font, 0, sizeof font); memset(&pipeline, 0, sizeof pipeline);
}
RhiTexture debugui_rhi_font(void) { return font; }
void debugui_rhi_begin(float left, float top, float width, float height, int fw, int fh) {
    float *m = (float *)rhi_shader_params(shader, 0);
    rhi_cmd_save_state(&saved);
    memset(m, 0, 64); m[0] = 2/width; m[5] = -2/height; m[10] = 1; m[12] = -1-2*left/width; m[13] = 1+2*top/height; m[15] = 1;
    rhi_cmd_set_viewport(0, 0, fw, fh); rhi_cmd_bind_pipeline(pipeline);
}
int debugui_rhi_upload(const void *vertices, size_t vertex_bytes, const void *indices, size_t index_bytes) {
    return rhi_buffer_replace(vb, vertex_bytes, vertices) == RHI_OK &&
           rhi_buffer_replace(ib, index_bytes, indices) == RHI_OK;
}
void debugui_rhi_draw(unsigned int vertex_offset, unsigned int first_index, unsigned int count,
                      RhiTexture texture, int x, int y, int width, int height) {
    rhi_cmd_bind_pipeline(pipeline);
    rhi_cmd_bind_vertex_buffer(0, vb, vertex_offset * 20); rhi_cmd_bind_index_buffer(ib);
    rhi_cmd_bind_texture(0, texture); rhi_cmd_set_scissor(1, x, y, width, height);
    rhi_cmd_draw_indexed(count, first_index);
}
void debugui_rhi_end(void) { rhi_cmd_set_scissor(0, 0, 0, 0, 0); rhi_cmd_restore_state(&saved); }

/* RHI renderer for authored canvases. The Vulkan shader mirrors ugui_gl.c. */
#include "ugui_gl.h"
#include "ugui_tuning.h"
#include "../rhi.h"
#include <stdlib.h>
#include <string.h>
#include <stddef.h>

typedef struct { float proj[16], pixel_center[2], px, pad; } UgParams;
static const RhiParamField fields[] = {
    {"proj", RHI_PARAM_MAT4, 0, 1}, {"pixelCenter", RHI_PARAM_VEC2, 64, 1},
    {"px", RHI_PARAM_FLOAT, 72, 1}
};
static const RhiParamLayout layout = {fields, 3, sizeof(UgParams), "ugui"};
static const RhiParamLayout *blocks[] = {&layout};
static const char *names[] = {"aPos", "aLocal", "aShape", "aMode", "aColor"};

struct UgGL {
    RhiShader shader;
    RhiPipeline normal, additive;
    RhiBuffer vertices;
    RhiTexture white, *textures;
    int count;
    UgTexLib *lib;
};

void ug_gl_forget_texture(UgGL *g, int index) {
    if (!g || index < 0 || index >= g->count) return;
    rhi_texture_destroy(g->textures[index]);
    g->textures[index].id = 0;
}
void ug_gl_set_texlib(UgGL *g, UgTexLib *lib) {
    if (!g || g->lib == lib) return;
    for (int i = 0; i < g->count; ++i) ug_gl_forget_texture(g, i);
    free(g->textures); g->textures = NULL; g->count = 0; g->lib = lib;
}

/* The mip visitor is synchronous and the RHI is single-threaded. */
static RhiTexture mip_texture;
static int mip_failed;
static void upload_mip(int level, int w, int h, const uint8_t *rgba) {
    if (rhi_texture_upload(mip_texture, 0, level, rgba, (size_t)w * (size_t)h * 4) != RHI_OK)
        mip_failed = 1;
}
static RhiTexture library_texture(UgGL *g, int index) {
    RhiTexture none = {0};
    if (!g->lib || index < 0 || index >= g->lib->n) return none;
    if (index >= g->count) {
        int n = g->lib->n;
        RhiTexture *p = realloc(g->textures, (size_t)n * sizeof *p);
        if (!p) return none;
        memset(p + g->count, 0, (size_t)(n - g->count) * sizeof *p);
        g->textures = p; g->count = n;
    }
    if (g->textures[index].id) return g->textures[index];
    const uint8_t *pixels = ug_texlib_pixels(g->lib, index);
    const UgTexture *t = &g->lib->t[index];
    if (!pixels || t->w <= 0 || t->h <= 0) return none;
    RhiTexture tex = rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D, RHI_FORMAT_RGBA8, t->w, t->h, RHI_TEXTURE_SAMPLED});
    if (!tex.id) return none;
    if (rhi_texture_upload(tex, 0, 0, pixels, (size_t)t->w * (size_t)t->h * 4) != RHI_OK) goto fail;
    mip_texture = tex; mip_failed = 0;
    int levels = ug_tex_mips(t, upload_mip);
    if (mip_failed) goto fail;
#if UG_TUNE_TEX_MIPMAPS
    if (!levels && (t->w > 1 || t->h > 1)) {
        if (rhi_texture_generate_mips(tex) != RHI_OK) goto fail;
        levels = 1;
    }
#endif
    RhiSamplerDesc sd = {RHI_FILTER_LINEAR, RHI_FILTER_LINEAR, levels ? RHI_MIP_LINEAR : RHI_MIP_NONE, RHI_WRAP_CLAMP, RHI_WRAP_CLAMP, 1};
    RhiSampler sampler = rhi_sampler_create(&sd);
    if (!sampler.id || rhi_texture_set_sampler(tex, sampler) != RHI_OK) goto fail;
    return g->textures[index] = tex;
fail:
    rhi_texture_destroy(tex); return none;
}
UgGL *ug_gl_create(void) {
    UgGL *g = calloc(1, sizeof *g);
    if (!g) return NULL;
    RhiShaderDesc sd = {0};
    sd.label = "ugui"; sd.vertex_source = "void main(){}"; sd.fragment_source = "void main(){}";
    sd.attribute_names = names; sd.attribute_count = 5; sd.param_blocks = blocks; sd.param_block_count = 1;
    g->shader = rhi_shader_create(&sd);
    if (!g->shader.id) goto fail;
    RhiPipelineDesc pd; rhi_pipeline_desc_init(&pd); pd.shader = g->shader;
    pd.vertex.attrib_count = 5; pd.vertex.stride[0] = sizeof(UgVertex);
    pd.vertex.attribs[0] = (RhiVertexAttrib){0,0,offsetof(UgVertex,x),RHI_VERTEX_FLOAT2};
    pd.vertex.attribs[1] = (RhiVertexAttrib){1,0,offsetof(UgVertex,lx),RHI_VERTEX_FLOAT2};
    pd.vertex.attribs[2] = (RhiVertexAttrib){2,0,offsetof(UgVertex,hw),RHI_VERTEX_FLOAT4};
    pd.vertex.attribs[3] = (RhiVertexAttrib){3,0,offsetof(UgVertex,mode),RHI_VERTEX_FLOAT2};
    pd.vertex.attribs[4] = (RhiVertexAttrib){4,0,offsetof(UgVertex,r),RHI_VERTEX_UNORM8X4};
    pd.depth_write = 0; pd.blend = 1;
    pd.src_rgb = pd.src_alpha = RHI_BLEND_SRC_ALPHA;
    pd.dst_rgb = pd.dst_alpha = RHI_BLEND_ONE_MINUS_SRC_ALPHA;
    g->normal = rhi_pipeline_create(&pd);
    pd.dst_rgb = pd.dst_alpha = RHI_BLEND_ONE;
    g->additive = rhi_pipeline_create(&pd);
    g->vertices = rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX,RHI_UPDATE_STREAM,0,NULL});
    g->white = rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,RHI_FORMAT_RGBA8,1,1,RHI_TEXTURE_SAMPLED});
    const uint8_t white[] = {255,255,255,255};
    if (!g->normal.id || !g->additive.id || !g->vertices.id || !g->white.id ||
        rhi_texture_upload(g->white,0,0,white,sizeof white) != RHI_OK) goto fail;
    return g;
fail:
    ug_gl_destroy(g); return NULL;
}
void ug_gl_destroy(UgGL *g) {
    if (!g) return;
    for (int i = 0; i < g->count; ++i) ug_gl_forget_texture(g, i);
    free(g->textures); rhi_texture_destroy(g->white); rhi_buffer_destroy(g->vertices);
    rhi_shader_destroy(g->shader); free(g);
}
static void render(UgGL *g, const UgCanvas *cv, int w, int h, int overlay) {
    if (!g || !cv || cv->n <= 0 || w <= 0 || h <= 0) return;
    UgView v = ug_view_fit(w,h);
    if (v.w <= 0 || v.h <= 0) return;
    RhiStateSnapshot state; rhi_cmd_save_state(&state);
    rhi_cmd_set_viewport(overlay ? 0 : v.x0, overlay ? 0 : h-v.y0-v.h,
                         overlay ? w : v.w, overlay ? h : v.h);
    UgParams *p = rhi_shader_params(g->shader,0);
    if (!p) goto done;
    memset(p,0,sizeof *p);
    p->proj[0] = overlay ? 2.0f*v.scale/w : 2.0f/UG_SCREEN_W;
    p->proj[5] = overlay ? -2.0f*v.scale/h : -2.0f/UG_SCREEN_H;
    p->proj[10] = p->proj[15] = 1;
    p->pixel_center[0] = 1.0f/(overlay ? w : v.w);
    p->pixel_center[1] = -1.0f/(overlay ? h : v.h);
    p->px = v.scale;
    if (rhi_buffer_replace(g->vertices, sizeof(UgVertex)*(size_t)cv->n, cv->v) != RHI_OK) goto done;
    rhi_cmd_bind_vertex_buffer(0,g->vertices,0);
    for (int i=0; i<cv->n;) {
        int tex = cv->v[i].tex, j=i+1;
        while (j<cv->n && cv->v[j].tex==tex) ++j;
        RhiTexture image = tex > 0 ? library_texture(g,tex-1) : g->white;
        if (image.id) {
            int add = tex > 0 && g->lib->t[tex-1].blend == UG_TEX_BLEND_ADDITIVE;
            rhi_cmd_bind_pipeline(add ? g->additive : g->normal);
            rhi_cmd_bind_texture(0,image);
            rhi_cmd_draw((uint32_t)(j-i),(uint32_t)i);
        }
        i=j;
    }
done:
    rhi_cmd_restore_state(&state);
}
void ug_gl_render(UgGL *g, const UgCanvas *cv, int w, int h) { render(g,cv,w,h,0); }
void ug_gl_render_overlay(UgGL *g, const UgCanvas *cv, int w, int h) { render(g,cv,w,h,1); }
int ug_gl_errors(const char *tag) { (void)tag; return 0; }

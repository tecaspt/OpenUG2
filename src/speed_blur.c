#include "speed_blur.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>

typedef struct { float dir[4]; float alpha; int32_t scene, pad[2]; } BlurParams;
static const RhiParamField fields[] = {
    {"uDir", RHI_PARAM_VEC4, offsetof(BlurParams,dir), 1},
    {"uAlpha", RHI_PARAM_FLOAT, offsetof(BlurParams,alpha), 1},
    {"uScene", RHI_PARAM_INT, offsetof(BlurParams,scene), 1}
};
static const RhiParamLayout layout = {fields, 3, sizeof(BlurParams), "speed blur"};
static const RhiParamLayout *const blocks[] = {&layout};

/* uDir.xyz is the tap scale times the velocity direction. A negative uAlpha
 * averages the four taps; otherwise the source is blended at uAlpha, by the
 * pipeline or, with uDir.w set, over the picture in uScene. */
static const char fragment[] =
    "uniform sampler2D uTex0,uScene; uniform vec4 uDir; uniform float uAlpha; varying UVP vec2 vUV;"
    "void main(){if(uAlpha<0.0){UVP vec2 s=uDir.z*(2.0*vUV-1.0)-uDir.xy;"
    "gl_FragColor=0.25*(texture2D(uTex0,vUV)+texture2D(uTex0,vUV+s)"
    "+texture2D(uTex0,vUV+2.0*s)+texture2D(uTex0,vUV+3.0*s));}"
    "else if(uDir.w>0.0)gl_FragColor=vec4(mix(texture2D(uScene,vUV).rgb,texture2D(uTex0,vUV).rgb,uAlpha),1.0);"
    "else gl_FragColor=vec4(texture2D(uTex0,vUV).rgb,uAlpha);}";

static int prepare_programs(SpeedBlur *b, RhiBackend backend) {
    static const char *const names[] = {"aPosition", "aUV"};
    static const float triangle[] = {-1,-1,0,0, 3,-1,2,0, -1,3,0,2};
    static const char vs_gl[] = "#version 120\nattribute vec2 aPosition;attribute vec2 aUV;varying vec2 vUV;void main(){vUV=aUV;gl_Position=vec4(aPosition,0.0,1.0);}";
    static const char vs_es[] = "attribute vec2 aPosition;attribute vec2 aUV;varying highp vec2 vUV;void main(){vUV=aUV;gl_Position=vec4(aPosition,0.0,1.0);}";
    char fs[1024];
    RhiShaderDesc sd = {0};
    RhiBufferDesc bd = {0};
    RhiPipelineDesc pd;
    if (b->blend.id) return 1;
    snprintf(fs, sizeof fs, "%s%s", backend == RHI_BACKEND_GLES2 ?
             "precision mediump float;\n#ifdef GL_FRAGMENT_PRECISION_HIGH\n#define UVP highp\n"
             "#else\n#define UVP mediump\n#endif\n" : "#version 120\n#define UVP\n", fragment);
    sd.vertex_source = backend == RHI_BACKEND_GLES2 ? vs_es : vs_gl;
    sd.fragment_source = fs; sd.attribute_names = names; sd.attribute_count = 2;
    sd.label = "speed blur"; sd.param_blocks = blocks; sd.param_block_count = 1;
    if (!b->shader.id) b->shader = rhi_shader_create(&sd);
    bd.usage = RHI_BUFFER_VERTEX; bd.update = RHI_UPDATE_STATIC; bd.size = sizeof triangle; bd.data = triangle;
    if (!b->vertices.id) b->vertices = rhi_buffer_create(&bd);
    if (!b->shader.id || !b->vertices.id) return 0;
    rhi_pipeline_desc_init(&pd);
    pd.shader = b->shader; pd.vertex.attrib_count = 2;
    pd.vertex.attribs[0].location = 0; pd.vertex.attribs[0].format = RHI_VERTEX_FLOAT2;
    pd.vertex.attribs[1].location = 1; pd.vertex.attribs[1].offset = 2*sizeof(float);
    pd.vertex.attribs[1].format = RHI_VERTEX_FLOAT2;
    pd.vertex.stride[0] = 4*sizeof(float);
    pd.depth_test = pd.depth_write = pd.blend = pd.stencil_test = 0;
    pd.cull = RHI_CULL_NONE; pd.color_write = 15;
    b->tap = rhi_pipeline_create(&pd);
    pd.blend = 1; pd.color_write = 7;
    pd.src_rgb = pd.src_alpha = RHI_BLEND_SRC_ALPHA;
    pd.dst_rgb = pd.dst_alpha = RHI_BLEND_ONE_MINUS_SRC_ALPHA;
    b->blend = rhi_pipeline_create(&pd);
    return b->tap.id && b->blend.id;
}

static void free_textures(SpeedBlur *b) {
    for (int i = 0; i < 3; i++) {
        if (b->tex[i].id) rhi_texture_destroy(b->tex[i]);
        b->tex[i].id = 0;
    }
    b->width = b->height = 0;
}

/* The scene copy is left out while the scene target hands over its picture. */
static int prepare_textures(SpeedBlur *b, int w, int h, int copy) {
    int hw = b->half ? w/2 : w, hh = b->half ? h/2 : h;
    if (b->tex[1].id && (b->tex[0].id || !(copy || !b->half)) && b->width == w && b->height == h) return 1;
    free_textures(b);
    RhiSampler s = rhi_sampler_create(&(RhiSamplerDesc){RHI_FILTER_LINEAR, RHI_FILTER_LINEAR,
                                      RHI_MIP_NONE, RHI_WRAP_CLAMP, RHI_WRAP_CLAMP, 1.f});
    if (!s.id) return 0;
    for (int i = copy || !b->half ? 0 : 1; i < (b->half ? 3 : 2); i++) {
        RhiTextureDesc d = {RHI_TEXTURE_2D, RHI_FORMAT_RGBA8, i ? hw : w, i ? hh : h,
                            RHI_TEXTURE_SAMPLED | RHI_TEXTURE_COLOR_TARGET | (i ? 0 : RHI_TEXTURE_COPY_DST)};
        b->tex[i] = rhi_texture_create(&d);
        if (!b->tex[i].id || rhi_texture_upload(b->tex[i], 0, 0, NULL, 0) != RHI_OK ||
            rhi_texture_set_sampler(b->tex[i], s) != RHI_OK) {
            free_textures(b);
            return 0;
        }
    }
    b->width = w; b->height = h;
    return 1;
}

static void quad(SpeedBlur *b, RhiPipeline pipeline, RhiTexture source) {
    rhi_cmd_bind_pipeline(pipeline);
    rhi_cmd_bind_vertex_buffer(0, b->vertices, 0);
    rhi_cmd_bind_texture(0, source);
    rhi_cmd_draw(3, 0);
}

static int pass(SpeedBlur *b, RhiTexture dst, RhiTexture src, const float dir[3], float k) {
    RhiPassDesc d = {.color = {dst, 0}, .color_load = RHI_LOAD_DISCARD};
    BlurParams *q = rhi_shader_params(b->shader, 0);
    if (!q || rhi_cmd_begin_pass(&d) != RHI_OK) return 0;
    for (int c = 0; c < 3; c++) q->dir[c] = k*dir[c];
    q->dir[3] = 0; q->scene = 0;
    q->alpha = -1.0f;
    quad(b, b->tap, src);
    rhi_cmd_end_pass();
    return 1;
}

int speed_blur_draw_view(SpeedBlur *b, int x, int y, int width, int height, RhiBackend backend,
                    const SpeedBlurMotion *m, const float view[16]) {
    const float *v = m->vel;
    float speed = sqrtf(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]);
    int byte = speed_blur_byte(speed, m->nitrous);
    float dir[3] = {0, 0, 0}, k = speed_blur_k(speed, m->nitrous);
    RhiStateSnapshot state;
    RhiSceneTarget target = {0};
    RhiTexture scene = {0};
    BlurParams *q;
    if (!byte || x < 0 || y < 0 || width < 2 || height < 2) return 0;
    if (!b->copy) target = rhi_scene_target_selected();
    if (!prepare_programs(b, backend) || !prepare_textures(b, width, height, !target.id)) return 0;
    if (speed > 0) {
        dir[0] = (view[0]*v[0] + view[4]*v[1] + view[8]*v[2]) / speed;
        dir[1] = (view[1]*v[0] + view[5]*v[1] + view[9]*v[2]) / speed;
        dir[2] = -(view[2]*v[0] + view[6]*v[1] + view[10]*v[2]) / speed;
    }
    rhi_cmd_save_state(&state);
    /* A scene target hands over what is drawn so far and goes on in a second
     * colour texture: no copy, and a tiled GPU reads no colour back. */
    if (target.id) {
        scene = rhi_scene_target_flip(target);
        if (scene.id) rhi_gpu_mark(RHI_GPU_WORLD);
        else if (!prepare_textures(b, width, height, 1)) return 0;
    }
    RhiTexture source = scene.id ? scene : b->tex[0], mid = b->tex[1], out = b->tex[b->half ? 2 : 0];
    int ok = (scene.id || rhi_cmd_copy_main_to_texture(source, x, y, width, height) == RHI_OK) &&
             pass(b, mid, source, dir, k) && pass(b, out, mid, dir, 4.0f*k) &&
             (q = rhi_shader_params(b->shader, 0)) != NULL;
    if (scene.id) {
        rhi_gpu_mark(RHI_GPU_BLUR);
        rhi_cmd_restore_state(&state);
        rhi_scene_target_resume(target, 1);
        q = rhi_shader_params(b->shader, 0);
        if (q) {   /* always: the scene has to come back */
            rhi_cmd_bind_texture(1, scene);
            q->dir[3] = 1; q->scene = 1;
            q->alpha = ok ? byte / 255.0f : 0.0f;
            quad(b, b->tap, ok ? out : scene);
        }
    } else {
        rhi_cmd_restore_state(&state);   /* back to the scene */
        if (!ok) return 0;
        rhi_cmd_set_viewport(x, y, width, height);
        q->dir[3] = 0; q->scene = 0;
        q->alpha = byte / 255.0f;
        quad(b, b->blend, out);
    }
    rhi_cmd_restore_state(&state);
    return ok;
}

int speed_blur_draw(SpeedBlur *b, int width, int height, RhiBackend backend,
                    const SpeedBlurMotion *m, const float view[16]) {
    return speed_blur_draw_view(b, 0, 0, width, height, backend, m, view);
}

void speed_blur_destroy(SpeedBlur *b) {
    if (!b) return;
    free_textures(b);
    if (b->vertices.id) rhi_buffer_destroy(b->vertices);
    if (b->shader.id) rhi_shader_destroy(b->shader);
    memset(b, 0, sizeof *b);
}

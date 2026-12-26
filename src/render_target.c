#include "render_target.h"
#include "screen_tint.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

int render_target_parse_scale(const char *text, float *out)
{
    char *end;
    double value;
    if (!text || !out || !*text || isspace((unsigned char)*text)) return 0;
    errno = 0;
    value = strtod(text, &end);
    if (end == text || *end || errno == ERANGE || !isfinite(value) ||
        value < 0.5f || value > 1.0f) return 0;
    *out = (float)value;
    return 1;
}

typedef struct TintParams { float tint[4]; float gain; float padding[3]; } TintParams;
static const RhiParamField tint_fields[] = {
    {"uTint", RHI_PARAM_VEC4, 0, 1}, {"uGain", RHI_PARAM_FLOAT, 16, 1}
};
static const RhiParamLayout tint_layout = {tint_fields, 2, sizeof(TintParams), "world tint"};
static const RhiParamLayout *const tint_blocks[] = {&tint_layout};

static int prepare_compositor(RenderTarget *rt, RhiBackend backend)
{
    static const char *const names[] = {"aPosition", "aUV"};
    static const float triangle[] = {
        -1.f, -1.f, 0.f, 0.f,  3.f, -1.f, 2.f, 0.f,
        -1.f,  3.f, 0.f, 2.f
    };
    static const char vertex_gl[] =
        "#version 120\nattribute vec2 aPosition; attribute vec2 aUV;"
        "varying vec2 vUV; void main(){vUV=aUV; gl_Position=vec4(aPosition,0.0,1.0);}";
    static const char fragment_gl[] =
        "#version 120\nuniform sampler2D uTex0; varying vec2 vUV;"
        "void main(){gl_FragColor=texture2D(uTex0,vUV);}";
    static const char vertex_es[] =
        "attribute vec2 aPosition; attribute vec2 aUV; varying highp vec2 vUV;"
        "void main(){vUV=aUV; gl_Position=vec4(aPosition,0.0,1.0);}";
    static const char fragment_es[] =
        "precision mediump float; uniform sampler2D uTex0;\n"
        "#ifdef GL_FRAGMENT_PRECISION_HIGH\nvarying highp vec2 vUV;\n#else\nvarying mediump vec2 vUV;\n#endif\n"
        "void main(){gl_FragColor=texture2D(uTex0,vUV);}";
    /* [inferred] One combined draw quantizes the intermediates like the
     * retail RGBA8 targets; sampling and render-target precision use their defaults. */
    static const char tint_body[] =
        "uniform sampler2D uTex0; uniform vec4 uTint; uniform float uGain; varying UVP vec2 vUV;"
        "vec4 curve(vec4 x){vec4 s=(1.0-x/0.4)*(1.0/uGain-2.0);"
        "vec4 hi=step(0.4,x);return mix(x,x-s,hi)/mix(1.0+s,1.0-s,hi);}"
        "vec4 lookup(vec4 x){vec4 t=clamp(32.0*x-0.5,0.0,31.0);vec4 lo=floor(t);"
        "return mix(floor(255.0*curve(lo/31.0)),floor(255.0*curve(min(lo+1.0,31.0)/31.0)),t-lo)/255.0;}"
        "vec4 quant(vec4 x){return floor(clamp(x,0.0,1.0)*255.0+0.5)/255.0;}"
        "void main(){vec3 c=texture2D(uTex0,vUV).rgb;"
        "vec4 g=lookup(vec4(c,dot(c,vec3(0.3,0.59,0.11))));"
        "float a=g.a*(g.r+1.0-g.a); c=quant(vec4(mix(g.rgb,c,g.a),a)).rgb;"
        "a=quant(vec4(a)).r; c=quant(vec4(c+uTint.rgb*(0.4*clamp(1.0-max(c.r,c.g)+c.b,0.0,1.0)),a)).rgb;"
        /* 0x5bc040-0x5bc0c7 generates a 256-entry A8R8G8B8 ramp;
         * reproduce the byte conversion and linear sampling at texel centres. */
        "float t=clamp(256.0*c.b-0.5,0.0,255.0); float lo=floor(t);"
        "float x=lo/255.0; float y=min(lo+1.0,255.0)/255.0;"
        "float z0=floor(255.0*x/(1.0+(1.0-x)*(1.0/0.45-2.0)));"
        "float z1=floor(255.0*y/(1.0+(1.0-y)*(1.0/0.45-2.0)));"
        "float z=mix(z0,z1,t-lo)/255.0;"
        "gl_FragColor=vec4((1.0-uTint.a)*vec3(c.r,c.g,z)+uTint.a*a,1.0);}";
    char tint_source[4096];
    RhiShaderDesc shader;
    RhiBufferDesc buffer;
    RhiPipelineDesc pipeline;
    if (rt->shader.id && rt->vertices.id && rt->pipeline.id && (!rt->tint_enabled || (rt->tint_shader.id && rt->tint_pipeline.id))) return 1;
    memset(&shader, 0, sizeof(shader));
    shader.vertex_source = backend == RHI_BACKEND_GLES2 ? vertex_es : vertex_gl;
    shader.fragment_source = backend == RHI_BACKEND_GLES2 ? fragment_es : fragment_gl;
    shader.attribute_names = names;
    shader.attribute_count = 2;
    shader.label = "scene composite";
    if (!rt->shader.id) rt->shader = rhi_shader_create(&shader);
    if (!rt->shader.id) return 0;
    memset(&buffer, 0, sizeof(buffer));
    buffer.usage = RHI_BUFFER_VERTEX;
    buffer.update = RHI_UPDATE_STATIC;
    buffer.size = sizeof(triangle);
    buffer.data = triangle;
    if (!rt->vertices.id) rt->vertices = rhi_buffer_create(&buffer);
    if (!rt->vertices.id) return 0;
    rhi_pipeline_desc_init(&pipeline);
    pipeline.shader = rt->shader;
    pipeline.vertex.attrib_count = 2;
    pipeline.vertex.attribs[0].location = 0;
    pipeline.vertex.attribs[0].format = RHI_VERTEX_FLOAT2;
    pipeline.vertex.attribs[1].location = 1;
    pipeline.vertex.attribs[1].offset = 2 * sizeof(float);
    pipeline.vertex.attribs[1].format = RHI_VERTEX_FLOAT2;
    pipeline.vertex.stride[0] = 4 * sizeof(float);
    pipeline.depth_test = pipeline.depth_write = pipeline.blend = pipeline.stencil_test = 0;
    pipeline.cull = RHI_CULL_NONE;
    pipeline.color_write = 15;
    rt->pipeline = rhi_pipeline_create(&pipeline);
    if (!rt->tint_enabled) return rt->pipeline.id != 0;
    snprintf(tint_source, sizeof tint_source, "%s%s", backend == RHI_BACKEND_GLES2 ?
             "precision mediump float;\n#ifdef GL_FRAGMENT_PRECISION_HIGH\n#define UVP highp\n"
             "#else\n#define UVP mediump\n#endif\n" : "#version 120\n#define UVP\n", tint_body);
    shader.fragment_source = tint_source; shader.label = "world screen tint";
    shader.param_blocks = tint_blocks; shader.param_block_count = 1;
    if (!rt->tint_shader.id) rt->tint_shader = rhi_shader_create(&shader);
    pipeline.shader = rt->tint_shader;
    if (rt->tint_shader.id) rt->tint_pipeline = rhi_pipeline_create(&pipeline);
    return rt->pipeline.id && rt->tint_pipeline.id;
}

int render_target_begin(RenderTarget *rt, int w, int h, float scale)
{
    const RhiCaps *caps;
    RhiSceneTarget replacement = {0};
    int sw, sh, samples;
    static int warned;
    if (!rt) return 0;
    if (!isfinite(scale)) scale = 1.f;
    if (scale < 0.5f) scale = 0.5f;
    if (scale > 1.f) scale = 1.f;
    samples = rt->samples > 1 ? rt->samples : 1;
    if (scale == 1.f && !rt->tint_enabled && samples == 1 && !rt->partial) { rt->active = 0; rt->effective_scale = 1.f; return 0; }
    if (rt->active) {
        if (rhi_scene_target_is_selected(rt->target)) return 0;
        rt->active = 0;
    }
    rt->effective_scale = 1.f;
    if (w <= 0 || h <= 0) return 0;
    caps = rhi_caps();
    if (!caps || !caps->scene_target) return 0;
    sw = (int)floor((double)w * scale);
    sh = (int)floor((double)h * scale);
    if (sw < 1) sw = 1;
    if (sh < 1) sh = 1;
    if (rt->tint_enabled) {   /* the chain reduces exact 2x2 blocks */
        if (sw > 2) sw &= ~1;
        if (sh > 2) sh &= ~1;
    }
    if (rt->failed_w == sw && rt->failed_h == sh) return 0;
    if (samples > 1 && caps->max_samples < 2 && !warned) {
        fprintf(stderr, "anti-aliasing: scene target unavailable; drawing without\n"); warned = 1;
    }
    if (samples > caps->max_samples) samples = caps->max_samples > 1 ? caps->max_samples : 1;
    if (!rt->target.id || rt->scene_w != sw || rt->scene_h != sh || rt->scene_samples != samples) {
        if (rhi_scene_target_create(sw, sh, &replacement) != RHI_OK) goto failed;
        /* A refused multisample allocation leaves a usable single-sample target. */
        if (samples > 1 && rhi_scene_target_set_samples(replacement, samples) != RHI_OK && !warned) {
            fprintf(stderr, "render target: %dx multisampling unavailable at %dx%d; drawing without\n", samples, sw, sh);
            warned = 1;
        }
    }
    if (!prepare_compositor(rt, caps->backend)) goto failed;
    if (rt->tint_enabled && !post_chain_prepare(&rt->post, sw, sh, caps->backend)) goto failed;
    if (rhi_cmd_select_scene_target(replacement.id ? replacement : rt->target) != RHI_OK) goto failed;
    if (replacement.id) {
        rhi_scene_target_destroy(rt->target);
        rt->target = replacement;
    }
    rt->drawable_w = w; rt->drawable_h = h;
    rt->scene_w = sw; rt->scene_h = sh; rt->scene_samples = samples;
    rt->failed_w = rt->failed_h = 0;
    rt->effective_scale = scale;
    rt->active = 1;
    return 1;
failed:
    if (replacement.id) rhi_scene_target_destroy(replacement);
    rt->failed_w = sw; rt->failed_h = sh;
    return 0;
}

void render_target_set_tint(RenderTarget *rt, const float values[7])
{
    if (!rt) return;
    rt->tint_enabled = values != NULL;
    /* A frame without the chain (menus, loading) ends the glow history. */
    if (!values) rt->post.history_valid = 0;
    if (values) screen_tint_constants(values, rt->tint, &rt->gain);
}

/* Over-bright state target: 0.2 + 0.8*v, with v = 0 driving and 0.45 in menus. */
#define OVERBRIGHT_DRIVING 0.2f
#define OVERBRIGHT_FRONT_END (0.2f + 0.8f * 0.45f)

void render_target_front_end(RenderTarget *rt)
{
    if (rt) rt->overbright = OVERBRIGHT_FRONT_END;
}

/* 0x5bc100, one step per presented frame. */
static void post_inputs(RenderTarget *rt, PostInputs *in)
{
    float s = rt->overbright > 0.f ? rt->overbright : OVERBRIGHT_FRONT_END;
    s = 0.8f * s + 0.2f * OVERBRIGHT_DRIVING;
    rt->overbright = s;
    memcpy(in->tint, rt->tint, sizeof rt->tint);
    in->gain = rt->gain;
    in->bright_offset = (float)(int)(216.f - 154.f * s) / 510.f;
    in->bright_gain = (float)(int)(10.f + 62.f * s) / 255.f;
    in->grade = !rt->no_grade;
    in->glow = !rt->no_glow;
    in->half_mean = rt->ladder >= 1;
    in->frames = rt->history_frames;
}

int render_target_streaks(const RenderTarget *rt)
{
    return rt && rt->active && rt->tint_enabled && !rt->no_glow && rt->ladder < 1 && !rt->post.old_chain;
}

/* Keeps the scene picture and draws the flares on black over the same depth.
 * Returns the picture, or {0} when the flares were not drawn. */
static RhiTexture draw_streaks(RenderTarget *rt, RhiTexture *layer)
{
    RhiStateSnapshot state;
    RhiTexture scene = rhi_scene_target_flip(rt->target);
    if (!scene.id) return scene;
    rhi_gpu_mark(RHI_GPU_SCENE);
    rhi_scene_target_resume(rt->target, 0);
    rhi_cmd_save_state(&state);
    rt->streaks(rt->streaks_user);
    rhi_cmd_restore_state(&state);
    *layer = rhi_scene_target_color(rt->target);
    return scene;
}

void render_target_present(RenderTarget *rt)
{
    RhiStateSnapshot state;
    RhiTexture scene = {0}, layer = {0};
    if (!rt || !rt->active) return;
    if (!rhi_scene_target_is_selected(rt->target)) { rt->active = 0; return; }
    if (rt->streaks && render_target_streaks(rt)) scene = draw_streaks(rt, &layer);
    rt->streaks = NULL;
    if (rhi_cmd_unselect_scene_target() == RHI_OK) {
        rhi_gpu_mark(scene.id ? RHI_GPU_GLOW : RHI_GPU_SCENE);
        /* Every path below covers the drawable, so nothing of it is loaded. */
        if (!rt->partial) rhi_cmd_discard_main();
        rhi_cmd_save_state(&state);
        rhi_cmd_set_viewport(rt->view_x, rt->view_y, rt->drawable_w, rt->drawable_h);
        if (!scene.id) scene = rhi_scene_target_color(rt->target);
        if (rt->tint_enabled) {
            PostInputs in = {0};
            post_inputs(rt, &in);
            in.streaks = layer;
            in.view_x = rt->view_x; in.view_y = rt->view_y;
            if (post_chain_draw(&rt->post, scene, rt->vertices,
                                rt->drawable_w, rt->drawable_h, &in)) {
                rhi_cmd_restore_state(&state);
                rt->active = 0;
                return;
            }
        }
        if (rt->tint_enabled) {
            TintParams *params = rhi_shader_params(rt->tint_shader, 0);
            if (params) { memcpy(params->tint, rt->tint, sizeof rt->tint); params->gain = rt->gain; }
        }
        rhi_cmd_bind_pipeline(rt->tint_enabled ? rt->tint_pipeline : rt->pipeline);
        rhi_cmd_bind_vertex_buffer(0, rt->vertices, 0);
        rhi_cmd_bind_texture(0, scene);
        rhi_cmd_draw(3, 0);
        rhi_cmd_restore_state(&state);
    }
    rt->active = 0;
}

void render_target_destroy(RenderTarget *rt)
{
    if (!rt) return;
    if (rt->active && rhi_scene_target_is_selected(rt->target)) rhi_cmd_unselect_scene_target();
    if (rt->target.id) rhi_scene_target_destroy(rt->target);
    post_chain_destroy(&rt->post);
    if (rt->vertices.id) rhi_buffer_destroy(rt->vertices);
    if (rt->shader.id) rhi_shader_destroy(rt->shader);
    if (rt->tint_shader.id) rhi_shader_destroy(rt->tint_shader);
    memset(rt, 0, sizeof(*rt));
}

/* Light streaks through the merged chain: flares drawn after the scene into the
 * glow history, depth tested against it, settling at retail's still-lamp
 * values at any frame rate. */
#include "../src/render_target.h"
#include "../src/rhi_gl.h"
#include <SDL.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static RhiShader shader;
static RhiPipeline solid, additive;
static RhiBuffer quads;
static int flares_drawn;

/* x0,y0,x1,y1 in clip space, depth z, colour. */
static void quad(RhiPipeline p, float x0, float y0, float x1, float y1, float z,
                 int r, int g, int b) {
    float c[3] = {r/255.f, g/255.f, b/255.f};
    float v[36], xy[6][2] = {{x0,y0},{x1,y0},{x1,y1},{x0,y0},{x1,y1},{x0,y1}};
    for (int i = 0; i < 6; i++) {
        v[6*i] = xy[i][0]; v[6*i+1] = xy[i][1]; v[6*i+2] = z;
        memcpy(v + 6*i + 3, c, sizeof c);
    }
    assert(rhi_buffer_replace(quads, sizeof v, v) == RHI_OK);
    rhi_cmd_bind_pipeline(p);
    rhi_cmd_bind_vertex_buffer(0, quads, 0);
    rhi_cmd_draw(6, 0);
}

static void setup(void) {
    static const char *names[] = {"aPosition", "aColor"};
    const int es = rhi_caps()->backend == RHI_BACKEND_GLES2;
    RhiShaderDesc sd = {0}; RhiBufferDesc bd = {0}; RhiPipelineDesc pd;
    sd.vertex_source = es
        ? "attribute vec3 aPosition; attribute vec3 aColor; varying mediump vec3 c; void main(){c=aColor; gl_Position=vec4(aPosition,1.);}"
        : "#version 120\nattribute vec3 aPosition; attribute vec3 aColor; varying vec3 c; void main(){c=aColor; gl_Position=vec4(aPosition,1.);}";
    sd.fragment_source = es ? "precision mediump float; varying mediump vec3 c; void main(){gl_FragColor=vec4(c,1.);}"
        : "#version 120\nvarying vec3 c; void main(){gl_FragColor=vec4(c,1.);}";
    sd.attribute_names = names; sd.attribute_count = 2;
    shader = rhi_shader_create(&sd); assert(shader.id);
    bd.usage = RHI_BUFFER_VERTEX; bd.update = RHI_UPDATE_STREAM; bd.size = 36*sizeof(float);
    quads = rhi_buffer_create(&bd); assert(quads.id);
    rhi_pipeline_desc_init(&pd); pd.shader = shader; pd.vertex.attrib_count = 2;
    pd.vertex.attribs[0].location = 0; pd.vertex.attribs[0].format = RHI_VERTEX_FLOAT3;
    pd.vertex.attribs[1].location = 1; pd.vertex.attribs[1].offset = 3*sizeof(float);
    pd.vertex.attribs[1].format = RHI_VERTEX_FLOAT3; pd.vertex.stride[0] = 6*sizeof(float);
    pd.depth_test = pd.depth_write = 1; pd.color_write = 15;
    solid = rhi_pipeline_create(&pd); assert(solid.id);
    pd.depth_write = 0; pd.blend = 1;
    pd.src_rgb = pd.src_alpha = RHI_BLEND_SRC_ALPHA; pd.dst_rgb = pd.dst_alpha = RHI_BLEND_ONE;
    additive = rhi_pipeline_create(&pd); assert(additive.id);
}

/* A still lamp: the report's RGB, behind the near wall on the left half. */
static void lamp(void *user) {
    (void)user;
    quad(additive, -1, -.25f, 1, .25f, .2f, 100, 95, 75);
    flares_drawn++;
}

typedef struct { unsigned char lit[4], hidden[4], scene[4]; } Probe;

/* One presented frame: a near black wall on the left, a dim patch top right. */
static Probe frame(RenderTarget *rt, int w, int h, int flare, float frames) {
    static const float values[7] = {128,128,128,0.5f,0,0,0.1f};
    const float black[4] = {0,0,0,1};
    Probe p;
    render_target_set_tint(rt, values);
    rt->no_grade = 1;
    assert(rhi_frame_begin(NULL) == RHI_OK);
    assert(render_target_begin(rt, w, h, 1.f));
    assert(render_target_streaks(rt));
    assert(rhi_cmd_clear_main(black, 1) == RHI_OK);
    quad(solid, -1, -1, 0, 1, -.5f, 0, 0, 0);
    quad(solid, .5f, .5f, 1, 1, 0, 40, 40, 40);
    rt->history_frames = frames;
    rt->streaks = flare ? lamp : NULL;
    render_target_present(rt);
    assert(!rt->streaks);
    assert(rhi_read_pixels(3*w/4, h/2, 1, 1, RHI_READ_RGBA8, p.lit, 0) == RHI_OK);
    assert(rhi_read_pixels(w/4, h/2, 1, 1, RHI_READ_RGBA8, p.hidden, 0) == RHI_OK);
    assert(rhi_read_pixels(7*w/8, h/8, 1, 1, RHI_READ_RGBA8, p.scene, 0) == RHI_OK);
    assert(glGetError() == GL_NO_ERROR);
    assert(rhi_frame_end() == RHI_OK);
    return p;
}

static void near_rgb(const unsigned char *p, int r, int g, int b, int tolerance) {
    assert(abs(p[0]-r) <= tolerance && abs(p[1]-g) <= tolerance && abs(p[2]-b) <= tolerance);
}

static void history(int samples) {
    /* 100,95,75 settles at 1.89, 1.55 and 3.00 times itself. */
    static const float rates[3] = {1, .5f, 2};
    RenderTarget rt = {0};
    unsigned char after[3][4];
    rt.samples = samples;
    for (int r = 0; r < 3; r++) {
        Probe p = {0};
        int before = flares_drawn;
        rt.post.history_valid = 0;
        for (int i = 0; i < 40/rates[r]; i++) p = frame(&rt, 320, 180, 1, rates[r]);
        assert(flares_drawn == before + (int)(40/rates[r]));
        printf("samples %d, %g frames a step: lit %d,%d,%d hidden %d,%d,%d\n", samples,
               rates[r], p.lit[0], p.lit[1], p.lit[2], p.hidden[0], p.hidden[1], p.hidden[2]);
        near_rgb(p.lit, 189, 147, 225, 4);
        near_rgb(p.hidden, 0, 0, 0, 0);
        near_rgb(p.scene, 40, 40, 40, 1);   /* the scene picture survives the flares */
        /* Paused: the picture holds. */
        p = frame(&rt, 320, 180, 1, -1);
        near_rgb(p.lit, 189, 147, 225, 4);
        /* Two 60 Hz frames without the lamp, whatever the steps. */
        for (int i = 0; i < 2/rates[r]; i++) p = frame(&rt, 320, 180, 0, rates[r]);
        memcpy(after[r], p.lit, 4);
    }
    for (int r = 1; r < 3; r++) near_rgb(after[r], after[0][0], after[0][1], after[0][2], 4);
    near_rgb(after[0], 42, 18, 100, 3);
    /* Off: glow off, ladder rung 1 and the old chain. */
    frame(&rt, 320, 180, 1, 1);
    assert(rhi_frame_begin(NULL) == RHI_OK);
    assert(render_target_begin(&rt, 320, 180, 1.f));
    rt.no_glow = 1; assert(!render_target_streaks(&rt)); rt.no_glow = 0;
    rt.ladder = 1; assert(!render_target_streaks(&rt)); rt.ladder = 0;
    rt.post.old_chain = 1; assert(!render_target_streaks(&rt)); rt.post.old_chain = 0;
    render_target_present(&rt);
    assert(rhi_frame_end() == RHI_OK);
    /* A new size. */
    for (int i = 0; i < 3; i++) frame(&rt, 256, 144, 1, 1);
    render_target_destroy(&rt);
    assert(glGetError() == GL_NO_ERROR);
}

/* The streaks' cost at the iPad's scene size: a lamp-sized load of 60 quads. */
static void many(void *user) {
    (void)user;
    for (int i = 0; i < 60; i++) {
        float x = -0.9f + 0.03f*i;
        quad(additive, x, -.05f, x + .06f, .03f, .2f, 100, 95, 75);
    }
}
static void bench(SDL_Window *win, int samples) {
    static const float values[7] = {128,128,128,0.5f,0,0,0.1f};
    const int w = 1298, h = 906;
    const float black[4] = {0,0,0,1};
    RenderTarget rt = {0};
    double total[2] = {0, 0};
    rt.samples = samples;
    SDL_SetWindowSize(win, w, h); SDL_PumpEvents();
    for (int i = 0; i < 140; i++) {
        int on = (i/10) & 1;
        render_target_set_tint(&rt, values);
        assert(rhi_frame_begin(NULL) == RHI_OK);
        assert(render_target_begin(&rt, w, h, 1.f));
        assert(rhi_cmd_clear_main(black, 1) == RHI_OK);
        quad(solid, -1, -1, 1, 1, .5f, 40, 40, 40);
        glFinish();
        Uint64 t0 = SDL_GetPerformanceCounter();
        rt.streaks = on ? many : NULL;
        render_target_present(&rt);
        glFinish();
        double ms = 1000.0*(SDL_GetPerformanceCounter() - t0)/SDL_GetPerformanceFrequency();
        assert(rhi_frame_end() == RHI_OK);
        if (i >= 20 && i % 10 >= 2) total[on] += ms;
    }
    printf("present %dx%d %dx: %.2f ms without, %.2f ms with streaks (%s)\n", w, h, samples,
           total[0]/48, total[1]/48, (const char *)glGetString(GL_RENDERER));
    render_target_destroy(&rt);
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    assert(SDL_Init(SDL_INIT_VIDEO) == 0);
    assert(rhi_prepare_window(RHI_BACKEND_DEFAULT) == RHI_OK);
    SDL_Window *win = SDL_CreateWindow("streaks", 0, 0, 320, 180, rhi_window_flags(RHI_BACKEND_DEFAULT) | SDL_WINDOW_HIDDEN);
    assert(win);
    RhiDeviceDesc device = {RHI_BACKEND_DEFAULT, 0, win};
    assert(rhi_device_create(&device) == RHI_OK);
    setup();
    history(0);
    history(4);
    if (argc > 1 && !strcmp(argv[1], "bench")) { bench(win, 4); bench(win, 0); }
    rhi_buffer_destroy(quads); rhi_shader_destroy(shader);
    rhi_device_destroy(); SDL_DestroyWindow(win); SDL_Quit();
    puts("light_streaks: OK");
    return 0;
}

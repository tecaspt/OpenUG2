/* Retail speed blur: the recorded constants, then the passes offscreen. */
#include "../src/speed_blur.h"
#include "../src/render_target.h"
#ifndef N2_VULKAN
#include "../src/rhi_gl.h"
#endif
#include <SDL.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef N2_VULKAN
static int gl_error(void) { return 0; }
static void finish(void) {}
static const char *renderer(void) { return "Vulkan"; }
#else
static int gl_error(void) { return glGetError() != GL_NO_ERROR; }
static void finish(void) { glFinish(); }
static const char *renderer(void) { return (const char *)glGetString(GL_RENDERER); }
#endif

static void fixtures(void) {
    /* GPS.trace pass 1, tap 1, no nitrous: speed, blend byte and the offsets
     * o0..o3 of the top-left (-o0,-o1) and bottom-right (1-o2,1-o3) corners. */
    static const struct { int frame; float v; int byte; float o[4]; } f[] = {
        {1994, 27.675f, 6, {.0002018f, .0002007f, -.0001992f, -.0002004f}},
        {2004, 30.094f, 12, {.0003844f, .0003819f, -.0003794f, -.0003821f}},
        {2042, 39.392f, 36, {.0010798f, .0010794f, -.0010788f, -.0010792f}},
        {2076, 45.604f, 52, {.0015541f, .0015455f, -.0015364f, -.0015451f}},
    };
    assert(speed_blur_byte(23.873f, 0) == 0);   /* frame 2450: no draw */
    for (int i = 0; i < 4; i++) {
        float k = speed_blur_k(f[i].v, 0), a[2], b[2], d[3];
        assert(speed_blur_byte(f[i].v, 0) == f[i].byte);
        /* The velocity direction the offsets imply (view y down). */
        d[0] = (f[i].o[0] + f[i].o[2]) / (2*k);
        d[1] = -(f[i].o[1] + f[i].o[3]) / (2*k);   /* up */
        d[2] = (f[i].o[0] - f[i].o[2]) / (2*k);
        /* A unit vector: the tap scale is right. */
        assert(fabsf(sqrtf(d[0]*d[0] + d[1]*d[1] + d[2]*d[2]) - 1) < .002f);
        speed_blur_tap(d, k, 1, 0, 1, a);          /* top left, v up */
        speed_blur_tap(d, k, 1, 1, 0, b);          /* bottom right */
        assert(fabsf(a[0] + f[i].o[0]) < 2e-6f && fabsf(-a[1] + f[i].o[1]) < 2e-6f);
        assert(fabsf(b[0] + f[i].o[2]) < 2e-6f && fabsf(-b[1] + f[i].o[3]) < 2e-6f);
        printf("frame %d byte %d dir %.4f %.4f %.4f\n", f[i].frame, f[i].byte, d[0], d[1], d[2]);
    }
    /* Amount: from 25 m/s, capped at 0.65; nitrous adds 1.1 and stretches. */
    assert(speed_blur_byte(25.0f, 0) == 0 && speed_blur_byte(75.0f, 0) == 127);
    assert(speed_blur_byte(90.0f, 0) == 165 && speed_blur_byte(200.0f, 1) == 165);
    assert(speed_blur_byte(0, .2f) == 56);
    assert(fabsf(speed_blur_k(200, 1) - .65f*1.5f*.0075f) < 1e-7f);
    float n = 0;
    for (int i = 1; i <= 7; i++) {
        n = speed_blur_nitrous(n, 1);
        assert(fabsf(n - fminf(.2f*i, 1)) < 1e-6f);
    }
    for (int i = 1; i <= 12; i++) {
        n = speed_blur_nitrous(n, 0);
        assert(fabsf(n - fmaxf(1 - .1f*i, 0)) < 1e-5f);
    }
    assert(!speed_blur_purging(0, 0, 0) && speed_blur_purging(1, 0, 30));
    assert(speed_blur_purging(1, 1, 2) && !speed_blur_purging(1, 1, 3));
    SpeedBlurMotion m = {0};
    float eye[3] = {100, 200, 5};
    speed_blur_track(&m, eye, 1/60.f, 0);
    assert(m.vel[0] == 0);
    eye[0] += .5f; speed_blur_track(&m, eye, 1/60.f, 0);
    assert(fabsf(m.vel[0] - 30) < .01f);
    speed_blur_track(&m, eye, 0, 0);                        /* paused */
    assert(fabsf(m.vel[0] - 30) < .01f);
    eye[1] += 31; speed_blur_track(&m, eye, 1/60.f, 0);     /* cut */
    assert(m.vel[0] == 0 && m.vel[1] == 0);
    eye[0] += .5f; speed_blur_track(&m, eye, 1/60.f, 0);
    m.nitrous = 1;
    eye[0] += .5f; speed_blur_track(&m, eye, 1/60.f, 1);    /* spawn or load */
    assert(m.vel[0] == 0 && m.nitrous == 0);
}

/* The pictures are textures drawn by the "scene composite" program, which
 * both backends have. */
static RhiPipeline plain;
static RhiBuffer triangle;

static void setup(void) {
    static const float v[] = {-1,-1,0,0, 3,-1,2,0, -1,3,0,2};
    static const char *names[] = {"aPosition", "aUV"};
    const int es = rhi_caps()->backend == RHI_BACKEND_GLES2;
    RhiShaderDesc sd = {0}; RhiBufferDesc bd = {0}; RhiPipelineDesc pd;
    sd.vertex_source = es
        ? "attribute vec2 aPosition; attribute vec2 aUV; varying highp vec2 vUV; void main(){vUV=aUV; gl_Position=vec4(aPosition,0.,1.);}"
        : "#version 120\nattribute vec2 aPosition; attribute vec2 aUV; varying vec2 vUV; void main(){vUV=aUV; gl_Position=vec4(aPosition,0.,1.);}";
    sd.fragment_source = es
        ? "precision mediump float; uniform sampler2D uTex0; varying highp vec2 vUV; void main(){gl_FragColor=texture2D(uTex0,vUV);}"
        : "#version 120\nuniform sampler2D uTex0; varying vec2 vUV; void main(){gl_FragColor=texture2D(uTex0,vUV);}";
    sd.attribute_names = names; sd.attribute_count = 2; sd.label = "scene composite";
    RhiShader s = rhi_shader_create(&sd); assert(s.id);
    bd.usage = RHI_BUFFER_VERTEX; bd.update = RHI_UPDATE_STATIC; bd.size = sizeof v; bd.data = v;
    triangle = rhi_buffer_create(&bd); assert(triangle.id);
    rhi_pipeline_desc_init(&pd); pd.shader = s; pd.vertex.attrib_count = 2;
    pd.vertex.attribs[0].location = 0; pd.vertex.attribs[0].format = RHI_VERTEX_FLOAT2;
    pd.vertex.attribs[1].location = 1; pd.vertex.attribs[1].offset = 2*sizeof(float);
    pd.vertex.attribs[1].format = RHI_VERTEX_FLOAT2; pd.vertex.stride[0] = 4*sizeof(float);
    pd.depth_test = pd.depth_write = 0; pd.color_write = 15;
    plain = rhi_pipeline_create(&pd); assert(plain.id);
}

/* An 8 px checkerboard, or a 4 px line a quarter of the height above centre
 * (rows count from the bottom). */
static RhiTexture picture(int w, int h, int line) {
    unsigned char *p = malloc((size_t)w*h*4);
    assert(p);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            unsigned char v = (line ? y >= h/2 + h/4 && y < h/2 + h/4 + 4 : ((x/8 + y/8) & 1)) ? 255 : 0;
            p[4*(y*w+x)] = p[4*(y*w+x)+1] = p[4*(y*w+x)+2] = v; p[4*(y*w+x)+3] = 255;
        }
    RhiTextureDesc d = {RHI_TEXTURE_2D, RHI_FORMAT_RGBA8, w, h, RHI_TEXTURE_SAMPLED};
    RhiTexture t = rhi_texture_create(&d);
    assert(t.id && rhi_texture_upload(t, 0, 0, p, (size_t)w*h*4) == RHI_OK);
    assert(rhi_texture_set_sampler(t, rhi_sampler_create(&(RhiSamplerDesc){RHI_FILTER_NEAREST, RHI_FILTER_NEAREST,
        RHI_MIP_NONE, RHI_WRAP_CLAMP, RHI_WRAP_CLAMP, 1.f})) == RHI_OK);
    free(p);
    return t;
}

/* One frame: checkerboard (or a horizontal line), blur, read back. Returns
 * whether the blur drew; `ms` is the time of the blur alone. */
static int frame(RenderTarget *rt, SpeedBlur *b, const SpeedBlurMotion *m, int w, int h,
                 int line, unsigned char *pixels, double *ms) {
    static const float view[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    const float black[4] = {0,0,0,1};
    assert(rhi_frame_begin(NULL) == RHI_OK);
    assert(render_target_begin(rt, w, h, 1.f));
    assert(rhi_cmd_clear_main(black, 1) == RHI_OK);
    RhiTexture t = picture(w, h, line);
    rhi_cmd_bind_pipeline(plain); rhi_cmd_bind_vertex_buffer(0, triangle, 0);
    rhi_cmd_bind_texture(0, t); rhi_cmd_draw(3, 0);
    if (ms) finish();
    Uint64 t0 = SDL_GetPerformanceCounter();
    int drew = m ? speed_blur_draw(b, w, h, rhi_caps()->backend, m, view) : 0;
    if (ms) { finish(); *ms = 1000.0*(SDL_GetPerformanceCounter() - t0)/SDL_GetPerformanceFrequency(); }
    int vp[4]; rhi_viewport(vp); assert(vp[2] == w && vp[3] == h);
    render_target_present(rt);
    if (pixels) assert(rhi_read_pixels(0, 0, w, h, RHI_READ_RGBA8, pixels, 0) == RHI_OK);
    assert(!gl_error());
    assert(rhi_frame_end() == RHI_OK);
    rhi_texture_destroy(t);
    return drew;
}

static double difference(const unsigned char *a, const unsigned char *b, int w,
                         int x0, int y0, int x1, int y1) {
    double sum = 0;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) sum += abs(a[4*(y*w+x)] - b[4*(y*w+x)]);
    return sum / ((x1-x0)*(y1-y0));
}

#ifdef N2_VULKAN
#define SIZES 1   /* the offscreen Vulkan drawable does not resize */
#else
#define SIZES 2
#endif

static void offscreen(SDL_Window *win, int half) {
    RenderTarget rt = {0}; SpeedBlur b = {0}; b.half = half;
    rt.samples = 4;
    SpeedBlurMotion fwd = {{0}, {0, 0, -100}, 1, 1}, up = {{0}, {0, 100, 0}, 1, 1}, slow = {{0}, {0, 0, -20}, 0, 1};
    for (int size = 0; size < SIZES; size++) {
        int w = size ? 320 : 640, h = size ? 180 : 360;
        SDL_SetWindowSize(win, w, h); SDL_PumpEvents();
        unsigned char *sharp = malloc((size_t)w*h*4), *out = malloc((size_t)w*h*4);
        assert(sharp && out);
        frame(&rt, &b, NULL, w, h, 0, sharp, NULL);
        assert(!frame(&rt, &b, &slow, w, h, 0, out, NULL) && !memcmp(sharp, out, (size_t)w*h*4));
        assert(frame(&rt, &b, &fwd, w, h, 0, out, NULL));
        double centre = difference(sharp, out, w, w/2-8, h/2-8, w/2+8, h/2+8);
        double edge = difference(sharp, out, w, 0, 0, w/8, h/8);
        printf("half=%d %dx%d forward: centre %.1f corner %.1f\n", half, w, h, centre, edge);
        assert(edge > 20 && centre < (half ? edge/2 : edge/3));   /* half size also softens */
        /* The scene copy and the handed-over scene give the same picture. */
        SpeedBlur c = {0}; c.half = half; c.copy = 1;
        unsigned char *copied = malloc((size_t)w*h*4); assert(copied);
        assert(frame(&rt, &c, &fwd, w, h, 0, copied, NULL));
        int most = 0, bias = 0;
        for (int i = 0; i < w*h*4; i++) { int d = out[i] - copied[i]; bias += d; if (abs(d) > most) most = abs(d); }
        printf("half=%d %dx%d copy against hand-over: at most %d levels, mean %.3f\n", half, w, h, most, (double)bias/(w*h*4));
        assert(most <= 2 && abs(bias) < w*h*4/2);   /* rounding of the blend unit against the shader's mix */
        speed_blur_destroy(&c); free(copied);
        /* Moving up, a horizontal line trails towards the top of the screen. */
        int top = h - (h/2 + h/4 + 4);   /* the line's first row, read top down */
        frame(&rt, &b, &up, w, h, 1, out, NULL);
        assert(out[4*((top-4)*w + w/2)] > 8 && out[4*((top+9)*w + w/2)] == 0);
        free(sharp); free(out);
    }
    speed_blur_destroy(&b); render_target_destroy(&rt);
    assert(!gl_error());
}

#ifndef N2_VULKAN
/* Each view owns a scene target, including an odd-height divider. The second
 * view must neither sample nor repaint the first view's pixels. */
static void split_frame(RenderTarget rt[2], SpeedBlur b[2], int moving,
                        int direct, unsigned char *pixels) {
    const int w=320, h=179;
    static const float view[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    const float black[4]={0,0,0,1};
    SpeedBlurMotion motion={{0},{0,0,-100},1,1};
    assert(rhi_frame_begin(NULL)==RHI_OK);
    assert(rhi_cmd_clear_main(black,1)==RHI_OK);
    for(int i=0;i<2;i++) {
        int height=i?h/2:h-h/2, y=i?0:h/2;
        rt[i].partial=1;rt[i].view_y=y;rt[i].samples=4;
        if(!direct)assert(render_target_begin(&rt[i],w,height,1.f));
        else rhi_cmd_set_viewport(0,y,w,height);
        RhiTexture image=picture(w,height,0);
        rhi_cmd_bind_pipeline(plain);rhi_cmd_bind_vertex_buffer(0,triangle,0);
        rhi_cmd_bind_texture(0,image);rhi_cmd_draw(3,0);
        if(moving==i || moving==2)printf("split direct=%d half=%d moving=%d height=%d y=%d\n",direct,b[i].half,i,height,y);
        if(moving==i || moving==2)assert(speed_blur_draw_view(&b[i],0,direct?y:0,w,height,
                                                rhi_caps()->backend,&motion,view));
        if(!direct)render_target_present(&rt[i]);
        rhi_texture_destroy(image);
    }
    assert(rhi_read_pixels(0,0,w,h,RHI_READ_RGBA8,pixels,0)==RHI_OK);
    assert(rhi_frame_end()==RHI_OK);
}
static void split_offscreen(SDL_Window *win) {
    const int w=320,h=179;
    SDL_SetWindowSize(win,w,h);SDL_PumpEvents();
    for(int direct=0;direct<2;direct++)for(int half=0;half<2;half++) {
        RenderTarget rt[2];memset(rt,0,sizeof rt);SpeedBlur b[2];memset(b,0,sizeof b);
        b[0].half=b[1].half=half;
        unsigned char *sharp=malloc(w*h*4),*out=malloc(w*h*4);
        assert(sharp && out);
        split_frame(rt,b,-1,direct,sharp);
        for(int moving=0;moving<2;moving++) {
            split_frame(rt,b,moving,direct,out);
            int changed[2]={0,0};
            /* Readback rows are top down. */
            for(int y=0;y<h;y++)for(int x=0;x<w;x++) {
                int i=y<h-h/2?0:1;
                if(memcmp(sharp+4*(y*w+x),out+4*(y*w+x),4))changed[i]++;
            }
            assert(changed[moving]>w && changed[1-moving]==0);
        }
        /* Both views draw every frame: their differently sized textures must
         * survive subsequent odd-height frames without reallocating. */
        split_frame(rt,b,2,direct,out);
        uint32_t ids[2][3];
        for(int i=0;i<2;i++) {
            assert(b[i].tex[1].id);
            for(int t=0;t<3;t++)ids[i][t]=b[i].tex[t].id;
        }
        for(int frame=0;frame<3;frame++) {
            split_frame(rt,b,2,direct,out);
            for(int i=0;i<2;i++)for(int t=0;t<3;t++)assert(b[i].tex[t].id==ids[i][t]);
        }
        free(sharp);free(out);speed_blur_destroy(&b[0]);speed_blur_destroy(&b[1]);
        render_target_destroy(&rt[0]);render_target_destroy(&rt[1]);
    }
    assert(!gl_error());
}

#endif

/* The blur's cost at the iPad's scene size. */
static void bench(SDL_Window *win, int half, int copy) {
    RenderTarget rt = {0}; SpeedBlur b = {0}; b.half = half; b.copy = copy;
    rt.samples = 4;
    SpeedBlurMotion m = {{0}, {0, 0, -100}, 0, 1};
    const int w = 1298, h = 906;
    SDL_SetWindowSize(win, w, h); SDL_PumpEvents();
    double total[2] = {0, 0};
    for (int i = 0; i < 70; i++)
        for (int on = 0; on < 2; on++) {
            double ms;
            frame(&rt, &b, on ? &m : NULL, w, h, 0, NULL, &ms);
            if (i >= 10) total[on] += ms;
        }
    printf("cost %dx%d half=%d copy=%d: %.2f ms (%s)\n", w, h, half, copy, (total[1]-total[0])/60,
           renderer());
    speed_blur_destroy(&b); render_target_destroy(&rt);
}

#ifdef N2_VULKAN
#define WINDOW_FLAGS SDL_WINDOW_HIDDEN   /* the Vulkan device renders offscreen */
#else
#define WINDOW_FLAGS (rhi_window_flags(RHI_BACKEND_DEFAULT) | SDL_WINDOW_HIDDEN)
#endif

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    fixtures();
    assert(SDL_Init(SDL_INIT_VIDEO) == 0);
    assert(rhi_prepare_window(RHI_BACKEND_DEFAULT) == RHI_OK);
    /* Match the RGBA drawable used by the mobile host for direct scene copies. */
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
    SDL_Window *win = SDL_CreateWindow("blur", 0, 0, 640, 360, WINDOW_FLAGS);
    assert(win);
    RhiDeviceDesc device = {RHI_BACKEND_DEFAULT, 0, win};
    assert(rhi_device_create(&device) == RHI_OK);
    setup();
    offscreen(win, 0);
    offscreen(win, 1);
#ifndef N2_VULKAN
    split_offscreen(win);
#endif
    if (argc > 1 && !strcmp(argv[1], "bench")) 
        for (int i = 0; i < 4; i++) bench(win, i & 1, i >> 1);
    rhi_device_destroy(); SDL_DestroyWindow(win); SDL_Quit();
    puts("speed_blur: OK");
    return 0;
}

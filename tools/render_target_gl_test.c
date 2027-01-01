#include "../src/render_target.h"
#include "../src/rhi_gl.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The resized multisample probe reads up to 320x180 pixels. */
static unsigned char reference[256*128*4], pixels[320*180*4];
static RhiShader shader;
static RhiPipeline pipeline,opaque;
static RhiBuffer vertices;
static void setup(void) {
    static const float v[]={-1,-1, 3,-1, -1,3};
    static const char *names[]={"aPosition"};
    const int es=rhi_caps()->backend==RHI_BACKEND_GLES2;
    RhiShaderDesc sd={0}; RhiBufferDesc bd={0}; RhiPipelineDesc pd;
    sd.vertex_source=es ? "attribute vec2 aPosition; varying mediump vec2 uv; void main(){uv=aPosition*.5+.5; gl_Position=vec4(aPosition,0.,1.);}" : "#version 120\nattribute vec2 aPosition; varying vec2 uv; void main(){uv=aPosition*.5+.5; gl_Position=vec4(aPosition,0.,1.);}";
    sd.fragment_source=es ? "precision mediump float; varying mediump vec2 uv; void main(){gl_FragColor=vec4(uv,.25,1.);}" : "#version 120\nvarying vec2 uv; void main(){gl_FragColor=vec4(uv,.25,1.);}";
    sd.attribute_names=names; sd.attribute_count=1; shader=rhi_shader_create(&sd); assert(shader.id);
    bd.usage=RHI_BUFFER_VERTEX; bd.update=RHI_UPDATE_STATIC; bd.size=sizeof(v); bd.data=v; vertices=rhi_buffer_create(&bd); assert(vertices.id);
    rhi_pipeline_desc_init(&pd); pd.shader=shader; pd.vertex.attrib_count=1; pd.vertex.attribs[0].format=RHI_VERTEX_FLOAT2; pd.vertex.stride[0]=2*sizeof(float); pd.depth_test=0; pd.depth_write=0; pd.color_write=15;
    pipeline=rhi_pipeline_create(&pd); assert(pipeline.id);
    pd.depth_test=pd.depth_write=1;
    opaque=rhi_pipeline_create(&pd); assert(opaque.id);
}
static void gradient(void) { float clear[]={0,0,0,1}; assert(rhi_cmd_clear_main(clear,1)==RHI_OK); rhi_cmd_bind_pipeline(pipeline); rhi_cmd_bind_vertex_buffer(0,vertices,0); rhi_cmd_draw(3,0); }

/* Present the world, then draw an opaque, depth-tested room above it.
 * Reading back every frame would serialize the two clears on tiled GPUs. */
static void opaque_after_present(RenderTarget *rt) {
    const float black[4]={0,0,0,1};
    unsigned char pixel[4];
    rt->samples = rhi_caps()->max_samples >= 4 ? 4 : 2;
    rhi_set_samples(rt->samples);
    for (int i=0;i<8;i++) {
        assert(rhi_frame_begin(NULL)==RHI_OK);
        assert(render_target_begin(rt,320,180,1.f));
        assert(rhi_cmd_clear_main(black,1)==RHI_OK);
        render_target_present(rt);
        assert(rhi_cmd_clear_main(black,1)==RHI_OK);
        rhi_cmd_bind_pipeline(opaque);
        rhi_cmd_bind_vertex_buffer(0,vertices,0);
        rhi_cmd_draw(3,0);
        if (i==7) {
            assert(rhi_read_pixels(160,90,1,1,RHI_READ_RGBA8,pixel,0)==RHI_OK);
            assert(pixel[0]>=126 && pixel[0]<=130);
            assert(pixel[1]>=126 && pixel[1]<=130);
            assert(pixel[2]>=62 && pixel[2]<=65);
        }
        assert(rhi_frame_end()==RHI_OK);
    }
    assert(glGetError()==GL_NO_ERROR);
    rt->samples=0;
    rhi_set_samples(1);
}

static void check_depth_of_field(RenderTarget *rt, float scale, int fault) {
    DepthOfField dof={0};
    const float near=1, far=101;
    float projection[16]={0};
    projection[10]=-(far+near)/(far-near);
    projection[14]=-2*far*near/(far-near);
    assert(rhi_frame_begin(NULL)==RHI_OK);
    assert(render_target_begin(rt,256,128,scale)==(scale<1));
    const int w=rt->active?rt->scene_w:256, h=rt->active?rt->scene_h:128;
    assert(!depth_of_field_draw(&dof,0,0,w,h,0,0,projection));
    assert(!dof.scene.id);
#ifdef N2_GLES
    rhi_gl_scene_depth_test_fault(fault==4?0:fault);
    int armed=fault==4?0:rhi_gl_scene_depth_prepare(rt->active?rt->target:(RhiSceneTarget){0});
    int es3=strstr((const char *)glGetString(GL_VERSION), "OpenGL ES 3.")!=NULL;
    int expect_effect=rt->active && !fault && (rt->samples<2 || es3);
    assert(armed==expect_effect);
    if (rt->active && rt->samples>=2 && rhi_caps()->max_samples>=2)
        assert(rhi_caps()->samples>=2);
#else
    (void)fault;
    int expect_effect=1;
#endif
    assert(rhi_cmd_clear_main((float[]){0,0,0,1},1)==RHI_OK);
    /* Identical stripes at 2 m, 10 m and 40 m expose near and far blur
       while the middle band remains in focus. */
    glDepthMask(GL_TRUE);
    glEnable(GL_SCISSOR_TEST);
    for (int band=0; band<3; band++) {
        const float z=band==0?2:band==1?10:40;
        const float depth=(1-projection[10]+projection[14]/z)*.5f;
#ifdef N2_GLES
        glClearDepthf(depth);
#else
        glClearDepth(depth);
#endif
        glScissor(0,band*h/3,w,(band+1)*h/3-band*h/3);
        glClear(GL_DEPTH_BUFFER_BIT);
        glClearColor(1,1,1,1);
        for (int x=0; x<w; x+=8) {
            glScissor(x,band*h/3,4,(band+1)*h/3-band*h/3);
            glClear(GL_COLOR_BUFFER_BIT);
        }
    }
    glDisable(GL_SCISSOR_TEST);
    assert(depth_of_field_draw(&dof,0,0,w,h,10,1,projection)==expect_effect);
    render_target_present(rt);
    assert(rhi_read_pixels(0,0,256,128,RHI_READ_RGBA8,pixels,0)==RHI_OK);
    int step=scale<1?2:1;
    int near_dark=pixels[(106*256+6*step)*4];
    int near_light=pixels[(106*256+2*step)*4];
    int middle_dark=pixels[(64*256+6*step)*4];
    int middle_light=pixels[(64*256+2*step)*4];
    int far_dark=pixels[(21*256+6*step)*4];
    int far_light=pixels[(21*256+2*step)*4];
    assert(middle_dark<=2 && middle_light>=253);
    if (expect_effect) {
        assert(near_dark>15 && near_light<240 && near_light>near_dark);
        assert(far_dark>50 && far_light<205 && far_light>far_dark);
    } else {
        assert(near_dark<=2 && near_light>=253);
        assert(far_dark<=2 && far_light>=253);
    }
    assert(rhi_frame_end()==RHI_OK);
    depth_of_field_destroy(&dof);
#ifdef N2_GLES
    rhi_gl_scene_depth_test_fault(0);
#endif
}
static void check(float scale, RenderTarget *rt) {
    int x,y,c,vp[4];
    assert(rhi_frame_begin(NULL)==RHI_OK);
    assert(render_target_begin(rt,256,128,scale)); gradient(); render_target_present(rt);
    rhi_viewport(vp); assert(vp[0]==0 && vp[1]==0 && vp[2]==256 && vp[3]==128);
    assert(rhi_read_pixels(0,0,256,128,RHI_READ_RGBA8,pixels,0)==RHI_OK);
    for(y=2;y<126;y++) for(x=2;x<254;x++) for(c=0;c<4;c++) assert(abs((int)pixels[(y*256+x)*4+c]-(int)reference[(y*256+x)*4+c])<=2);
    glEnable(GL_SCISSOR_TEST); glScissor(31,40,1,7); glClearColor(1,1,1,1); glClear(GL_COLOR_BUFFER_BIT); glDisable(GL_SCISSOR_TEST);
    assert(rhi_read_pixels(0,0,256,128,RHI_READ_RGBA8,pixels,0)==RHI_OK);
    for(y=0;y<128;y++) for(x=30;x<=32;x++) { unsigned char *p=pixels+(y*256+x)*4; if(x==31 && y>=81 && y<88) assert(p[0]==255 && p[1]==255 && p[2]==255); else assert(p[2]<100); }
    assert(glGetError()==GL_NO_ERROR); assert(rhi_frame_end()==RHI_OK);
}
/* The chain against the recorded world frame's constants: six uniform inputs,
 * history and over-bright settled, expected values from evaluating the recorded
 * retail passes. */
static void six_colours(RenderTarget *rt) {
    static const float values[7]={189,62,113,0.88f,0,0,0.091f};
    static const int in[6][3]={{0,0,0},{32,32,36},{128,128,128},{255,220,160},{255,40,40},{255,255,255}};
    static const int out[6][3]={{15,5,7},{26,16,18},{183,171,181},{255,240,200},{248,40,35},{255,255,255}};
    render_target_set_tint(rt,values);
    for(int k=0;k<6;k++) {
        unsigned char p[4];
        float color[]={in[k][0]/255.f,in[k][1]/255.f,in[k][2]/255.f,1};
        for(int i=0;i<60;i++) {
            assert(rhi_frame_begin(NULL)==RHI_OK);
            assert(render_target_begin(rt,320,180,1.f));
            assert(rhi_cmd_clear_main(color,1)==RHI_OK);
            render_target_present(rt);
            if(i==59) assert(rhi_read_pixels(128,90,1,1,RHI_READ_RGBA8,p,0)==RHI_OK);
            assert(rhi_frame_end()==RHI_OK);
        }
        printf("chain %3d,%3d,%3d -> %3d,%3d,%3d (retail %3d,%3d,%3d)\n",in[k][0],in[k][1],in[k][2],
               p[0],p[1],p[2],out[k][0],out[k][1],out[k][2]);
        for(int c=0;c<3;c++) assert(abs(p[c]-out[k][c])<=3);
        assert(glGetError()==GL_NO_ERROR);
    }
    render_target_set_tint(rt,NULL);
}
/* A slanted edge gains intermediate levels when the target is multisampled;
 * a mid-frame copy and a resize stay free of errors. */
static void multisample(SDL_Window *win,RenderTarget *rt) {
    static const float slant[]={-1,-1, 1,-1, -1,0.37f};
    static const float values[7]={128,128,128,0.5f,0,0,0.1f};
    RhiBufferDesc bd={0}; bd.usage=RHI_BUFFER_VERTEX; bd.update=RHI_UPDATE_STATIC; bd.size=sizeof slant; bd.data=slant;
    RhiBuffer edge=rhi_buffer_create(&bd); assert(edge.id);
    RhiTexture copy=rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,RHI_FORMAT_RGBA8,320,180,RHI_TEXTURE_SAMPLED|RHI_TEXTURE_COPY_DST});
    assert(copy.id);
    GLint default_buffers=0, default_samples=0;
    glGetIntegerv(GL_SAMPLE_BUFFERS,&default_buffers); glGetIntegerv(GL_SAMPLES,&default_samples);
    printf("max samples %d, default framebuffer buffers %d samples %d\n",
           (int)rhi_caps()->max_samples, (int)default_buffers, (int)default_samples);
    for(int step=0;step<4;step++) {
        int samples=step&1?64:0, w=step<2?320:256, h=step<2?180:128, mixed=0;
        if(step==2) { SDL_SetWindowSize(win,w,h); SDL_PumpEvents(); }
        rt->samples=samples; render_target_set_tint(rt,NULL);
        float black[]={0,0,0,1};
        assert(rhi_frame_begin(NULL)==RHI_OK);
        /* Unscaled, untinted and single-sampled rendering stays direct. */
        assert(render_target_begin(rt,w,h,1.f)==(samples!=0));
        assert(rhi_cmd_clear_main(black,1)==RHI_OK);
        rhi_cmd_bind_pipeline(pipeline); rhi_cmd_bind_vertex_buffer(0,edge,0); rhi_cmd_draw(3,0);
        /* Only the scene target is sure to have alpha for a GLES copy. */
        if(samples) assert(rhi_cmd_copy_main_to_texture(copy,0,0,w,h)==RHI_OK);
        render_target_present(rt);
        assert(rhi_read_pixels(0,0,w,h,RHI_READ_RGBA8,pixels,0)==RHI_OK);
        for(int i=0;i<w*h;i++) mixed+=pixels[4*i+2]>4 && pixels[4*i+2]<60;
        if(samples && rhi_caps()->max_samples>1) assert(mixed>w/4); else assert(mixed==0);
        assert(glGetError()==GL_NO_ERROR); assert(rhi_frame_end()==RHI_OK);
        /* The chain on the same target. */
        render_target_set_tint(rt,values);
        assert(rhi_frame_begin(NULL)==RHI_OK); assert(render_target_begin(rt,w,h,.75f));
        gradient(); render_target_present(rt);
        assert(glGetError()==GL_NO_ERROR); assert(rhi_frame_end()==RHI_OK);
    }
    render_target_set_tint(rt,NULL); rt->samples=0;
    SDL_SetWindowSize(win,320,180); SDL_PumpEvents();
    rhi_texture_destroy(copy); rhi_buffer_destroy(edge);
}
/* Main-only frames resolve for readback, mid-frame copies and presentation.
 * Selecting a scene bypasses main MSAA so the post chain and UI stay single-sampled. */
static void main_multisample(RenderTarget *rt) {
    unsigned char p[4];
    static const float red[4]={1,0,0,1};
    RhiTexture copy=rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,RHI_FORMAT_RGBA8,320,180,RHI_TEXTURE_SAMPLED|RHI_TEXTURE_COPY_DST});
    assert(copy.id);
    for(int step=0;step<4;step++) {
        rhi_set_samples(step & 1 ? 64 : 1);
        assert(rhi_frame_begin(NULL)==RHI_OK);
        assert(rhi_cmd_clear_main(red,1)==RHI_OK);
        assert(rhi_caps()->samples==(step & 1 ? rhi_caps()->max_samples : 1));
        glEnable(GL_SCISSOR_TEST); glScissor(0,0,1,1);
        assert(rhi_read_pixels(160,90,1,1,RHI_READ_RGBA8,p,0)==RHI_OK);
        assert(p[0]==255 && p[1]==0 && p[2]==0);
        assert(glIsEnabled(GL_SCISSOR_TEST)); glDisable(GL_SCISSOR_TEST);
        /* An unsampled GLES drawable may have no alpha (the existing copy contract). */
        if (rhi_caps()->samples>1 || rhi_caps()->backend==RHI_BACKEND_GL)
            assert(rhi_cmd_copy_main_to_texture(copy,0,0,320,180)==RHI_OK);
        assert(glGetError()==GL_NO_ERROR);
        assert(rhi_frame_end()==RHI_OK);
    }
    rhi_set_samples(4); rt->samples=4;
    assert(rhi_frame_begin(NULL)==RHI_OK);
    assert(render_target_begin(rt,320,180,1.f)); gradient(); render_target_present(rt);
    assert(rhi_read_pixels(160,90,1,1,RHI_READ_RGBA8,p,0)==RHI_OK);
    assert(p[2]>=62 && p[2]<=65);
    assert(rhi_frame_end()==RHI_OK); assert(glGetError()==GL_NO_ERROR);
    rt->samples=0; rhi_set_samples(1); rhi_texture_destroy(copy);
}
/* One presented frame of a uniform colour through the chain; returns a pixel. */
static void chain_frame(RenderTarget *rt,int level,int w,int h,unsigned char p[4]) {
    float color[]={level/255.f,level/255.f,level/255.f,1};
    assert(rhi_frame_begin(NULL)==RHI_OK);
    assert(render_target_begin(rt,w,h,1.f));
    assert(rhi_cmd_clear_main(color,1)==RHI_OK);
    render_target_present(rt);
    assert(rhi_read_pixels(w/2,h/2,1,1,RHI_READ_RGBA8,p,0)==RHI_OK);
    assert(glGetError()==GL_NO_ERROR); assert(rhi_frame_end()==RHI_OK);
}
/* The glow history ends with a menu or loading screen and with a resize, odd
 * sizes are reduced to even scene sizes, and each pass can be off alone. */
static void transitions(RenderTarget *rt) {
    static const float values[7]={189,62,113,0.88f,0,0,0.091f};
    unsigned char first[4],settled[4],p[4];
    render_target_set_tint(rt,NULL); render_target_set_tint(rt,values);
    chain_frame(rt,220,320,180,first);
    for(int i=0;i<20;i++) chain_frame(rt,220,320,180,settled);
    assert(settled[1]>first[1] || settled[0]>first[0] || settled[2]>first[2]);
    render_target_set_tint(rt,NULL); render_target_set_tint(rt,values);
    chain_frame(rt,220,320,180,p); assert(!memcmp(p,first,3));
    chain_frame(rt,220,319,179,p); assert(rt->scene_w==318 && rt->scene_h==178 && !memcmp(p,first,3));
    rt->no_grade=1;
    for(int i=0;i<20;i++) chain_frame(rt,220,320,180,p);
    assert(p[0]>=220);
    chain_frame(rt,0,320,180,p);
    rt->no_grade=0; rt->no_glow=1;
    chain_frame(rt,0,320,180,p); assert(abs(p[0]-15)<=3 && abs(p[1]-5)<=3 && abs(p[2]-7)<=3);
    chain_frame(rt,0,319,179,p); assert(abs(p[0]-15)<=3 && abs(p[1]-5)<=3 && abs(p[2]-7)<=3);
    rt->no_glow=0; render_target_set_tint(rt,NULL);
}
int main(void) {
    RenderTarget rt={0}; int i;
    assert(SDL_Init(SDL_INIT_VIDEO)==0); assert(rhi_prepare_window(RHI_BACKEND_DEFAULT)==RHI_OK);
    SDL_Window *win=SDL_CreateWindow("composite",0,0,320,180,rhi_window_flags(RHI_BACKEND_DEFAULT)|SDL_WINDOW_HIDDEN); assert(win);
    RhiDeviceDesc device={RHI_BACKEND_DEFAULT,0,win}; assert(rhi_device_create(&device)==RHI_OK); assert(rhi_caps()->scene_target);
    /* The offscreen surface keeps its initial allocation when the window is resized. */
    SDL_SetWindowSize(win,256,128); SDL_PumpEvents(); setup();
    assert(rhi_frame_begin(NULL)==RHI_OK); gradient(); assert(rhi_read_pixels(0,0,256,128,RHI_READ_RGBA8,reference,0)==RHI_OK);
    assert(!render_target_begin(&rt,256,128,1.f)); render_target_present(&rt); assert(rhi_read_pixels(0,0,256,128,RHI_READ_RGBA8,pixels,0)==RHI_OK);
    assert(!memcmp(pixels,reference,sizeof(reference))); assert(rhi_frame_end()==RHI_OK);
    check(.5f,&rt); check(.75f,&rt);
    check_depth_of_field(&rt,1.f,0);
    check_depth_of_field(&rt,.5f,0);
#ifdef N2_GLES
    /* The next frame has no focus and must not reuse the previous depth. */
    check_depth_of_field(&rt,.5f,4);
#ifdef N2_GLES
    /* what cannot be read keeps its samples; what only multisampling hides gives them up */
    rhi_gl_scene_depth_test_fault(1); assert(rhi_gl_scene_depth_samples(4)==4);
    rhi_gl_scene_depth_test_fault(3); assert(rhi_gl_scene_depth_samples(4)==1 && rhi_gl_scene_depth_samples(1)==1);
    rhi_gl_scene_depth_test_fault(0);
    assert(rhi_gl_scene_depth_samples(4)==(strstr((const char *)glGetString(GL_VERSION),"OpenGL ES 3.")?4:1));
#endif
    for (int fault=1; fault<=2; fault++) {
        RenderTarget fallback={0};
        check_depth_of_field(&fallback,.5f,fault);
        render_target_destroy(&fallback);
    }
#endif
    if (rhi_caps()->max_samples>=2) {
        rt.samples=2;
        check_depth_of_field(&rt,.5f,0);
#ifdef N2_GLES
    /* The next frame has no focus and must not reuse the previous depth. */
    check_depth_of_field(&rt,.5f,4);
        RenderTarget fallback={0};
        fallback.samples=2;
        check_depth_of_field(&fallback,.5f,3);
        render_target_destroy(&fallback);
#endif
        rt.samples=0;
    }
    /* Frame end recovers a forgotten selection; next frame must composite new pixels. */
    assert(rhi_frame_begin(NULL)==RHI_OK); assert(render_target_begin(&rt,256,128,.5f));
    { float red[]={1,0,0,1}; assert(rhi_cmd_clear_main(red,1)==RHI_OK); }
    assert(rhi_frame_end()==RHI_OK);
    assert(rhi_frame_begin(NULL)==RHI_OK); assert(render_target_begin(&rt,256,128,.5f));
    gradient(); render_target_present(&rt); assert(rhi_read_pixels(0,0,256,128,RHI_READ_RGBA8,pixels,0)==RHI_OK);
    for (i=0;i<4;i++) assert(abs((int)pixels[(64*256+128)*4+i]-(int)reference[(64*256+128)*4+i])<=2);
    assert(rhi_frame_end()==RHI_OK);
    assert(rhi_frame_begin(NULL)==RHI_OK); assert(render_target_begin(&rt,256,128,.5f));
    assert(rhi_frame_end()==RHI_OK);
    assert(rhi_frame_begin(NULL)==RHI_OK); assert(!render_target_begin(&rt,256,128,1.f));
    gradient(); render_target_present(&rt); assert(rhi_read_pixels(0,0,256,128,RHI_READ_RGBA8,pixels,0)==RHI_OK);
    assert(!memcmp(pixels,reference,sizeof(reference))); assert(rhi_frame_end()==RHI_OK);
    SDL_SetWindowSize(win,320,180); SDL_PumpEvents();
    assert(rhi_frame_begin(NULL)==RHI_OK); assert(render_target_begin(&rt,320,180,.75f)); assert(rt.scene_w==240 && rt.scene_h==135); gradient(); render_target_present(&rt);
    assert(glGetError()==GL_NO_ERROR); assert(rhi_frame_end()==RHI_OK);
    six_colours(&rt);
    multisample(win,&rt);
    main_multisample(&rt);
    transitions(&rt);
    if (rhi_caps()->max_samples>=2) opaque_after_present(&rt);
    render_target_destroy(&rt); rhi_buffer_destroy(vertices); rhi_shader_destroy(shader); i=glGetError(); assert(i==GL_NO_ERROR);
    rhi_device_destroy(); SDL_DestroyWindow(win); SDL_Quit(); puts("render_target GPU: OK"); return 0;
}

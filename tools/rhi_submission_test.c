/* Production world/car layouts versus the original unconditional submissions.
   Count driver entry points, compare full images, and time submission alone. */
#include "render.h"
#include "rhi_gl_state.h"
#include "rhi_gl.h"
#include "legacy_draw.h"
#include <assert.h>
#include <time.h>

typedef struct { unsigned long buffer,enable,disable,pointer,texture,draw; } Calls;
static Calls calls;
static int no_raster;
void __real_glBindBuffer(GLenum t,GLuint b);
void __wrap_glBindBuffer(GLenum t,GLuint b) { calls.buffer++;__real_glBindBuffer(t,b); }
void __real_glEnableVertexAttribArray(GLuint i);
void __wrap_glEnableVertexAttribArray(GLuint i) { calls.enable++;__real_glEnableVertexAttribArray(i); }
void __real_glDisableVertexAttribArray(GLuint i);
void __wrap_glDisableVertexAttribArray(GLuint i) { calls.disable++;__real_glDisableVertexAttribArray(i); }
void __real_glVertexAttribPointer(GLuint i,GLint s,GLenum t,GLboolean n,GLsizei z,const void *p);
void __wrap_glVertexAttribPointer(GLuint i,GLint s,GLenum t,GLboolean n,GLsizei z,const void *p) {
    calls.pointer++;__real_glVertexAttribPointer(i,s,t,n,z,p);
}
void __real_glBindTexture(GLenum t,GLuint b);
void __wrap_glBindTexture(GLenum t,GLuint b) { calls.texture++;__real_glBindTexture(t,b); }
void __real_glDrawElements(GLenum t,GLsizei n,GLenum f,const void *p);
void __wrap_glDrawElements(GLenum t,GLsizei n,GLenum f,const void *p) {
    calls.draw++;if(!no_raster)__real_glDrawElements(t,n,f,p);
}
static unsigned long state_calls(Calls c) {
    return c.buffer+c.enable+c.disable+c.pointer+c.texture;
}
static N2Batch batch[2];
static GpuMesh *car;
static RhiTexture texture[2];
static RProg program;
static UG2WorldPipelines world_pipe;
static UG2CarPipelines car_pipe;
static FILE *image_output;
static const float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};

static void draw(int reference,int world,int mesh,int tex) {
    if(reference) {
        glBindTexture(GL_TEXTURE_2D,rhi_gl_texture_name(texture[tex]));
        if(world)draw_batch(batch+mesh);else draw_gpumesh(car+mesh);
    } else {
        rhi_cmd_bind_texture(0,texture[tex]);
        if(world)render_draw_batch(batch+mesh);else render_draw_gpumesh(car+mesh);
    }
}
static void begin(int world,int mode) {
    glDepthMask(GL_TRUE);glClearColor(.03f,.06f,.12f,1);
#ifdef N2_GLES
    glClearDepthf(1);
#else
    glClearDepth(1);
#endif
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT);
    RhiPipeline p=world?(mode==0?world_pipe.opaque:mode==1?world_pipe.blend:world_pipe.add):
        (mode==0?car_pipe.opaque[RHI_CULL_NONE]:mode==1?car_pipe.glass:car_pipe.halo);
    rhi_cmd_bind_pipeline(p);
    program.p->uVColor=world?1:2;program.p->uAlpha=mode?.15f:1;
}
static void image_check(int world,int mode,int cutout) {
    unsigned char before[64*64*4],previous[sizeof before],after[sizeof before];
    program.p->uAlphaTest=(float)cutout;
    for(int reference=2;reference>=0;reference--) {
        gls_vertex_inputs_reference(reference==2);
        begin(world,mode);
        for(int i=0;i<32;i++)draw(reference==1,world,i&1,(i/4)&1);
        glReadPixels(0,0,64,64,GL_RGBA,GL_UNSIGNED_BYTE,reference==2?previous:reference==1?before:after);
        assert(glGetError()==GL_NO_ERROR);
    }
    assert(!memcmp(before,after,sizeof before));
    assert(!memcmp(previous,after,sizeof previous));
    if(image_output) assert(fwrite(after,1,sizeof after,image_output)==sizeof after);
    int colored=0;
    for(unsigned i=0;i<sizeof before;i+=4)if(before[i]>30 || before[i+1]>40)colored++;
    assert(colored>200); /* Equality of two empty images would prove nothing. */
    printf("%s mode%d cutout%d: 4096 RGBA pixels identical (%d covered)\n",
           world?"world":"car",mode,cutout,colored);
}
/* A leading degenerate triangle and three zero vertices expose either
   missing base offset. Hide the first real triangle in the partial view. */
static void check_world_ranges(const BatchedVertex verts[9]) {
    const uint16_t indices[]={0,0,0, 0,1,2, 3,4,5};
    const SceneryRange ranges[]={{0,3,SCV_MAIN},{3,3,0}};
    N2Batch packed={0};
    packed.vbo=rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX,RHI_UPDATE_STATIC,
        9*sizeof *verts,verts});
    packed.ibo=rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_INDEX,RHI_UPDATE_STATIC,
        sizeof indices,indices});
    assert(packed.vbo.id && packed.ibo.id);
    packed.vertex_offset=3*sizeof *verts;
    packed.first_index=3;
    packed.index_count=6;
    packed.scenery=ranges;
    packed.nscenery=2;
    packed.scenery_partial=SCV_MAIN;
    unsigned char images[2][64*64*4],actual[64*64*4];
    program.p->uAlphaTest=0;
    for(int partial=0;partial<2;partial++) {
        begin(1,0);
        for(int i=partial;i<2;i++)draw(0,1,i,0);
        glReadPixels(0,0,64,64,GL_RGBA,GL_UNSIGNED_BYTE,images[partial]);
        begin(1,0);
        rhi_cmd_bind_texture(0,texture[0]);
        assert(render_draw_batch_view(&packed,partial?SCV_MAIN:SCV_MIRROR)==1);
        glReadPixels(0,0,64,64,GL_RGBA,GL_UNSIGNED_BYTE,actual);
        assert(glGetError()==GL_NO_ERROR && !memcmp(images[partial],actual,sizeof actual));
        int covered=0;
        for(size_t p=0;p<sizeof actual;p+=4) if(actual[p]>30 || actual[p+1]>40) covered++;
        assert(covered>200);
    }
    assert(memcmp(images[0],images[1],sizeof actual));
    render_batch_release(&packed);
    puts("world ranges: full and partial views match standalone draws");
}
static int bench(int world,int repeat) {
    enum { N=20000 };Calls before={0},after={0};double ms[3];
    program.p->uAlphaTest=0;no_raster=1;
    for(int reference=2;reference>=0;reference--) {
        gls_vertex_inputs_reference(reference==2);
        begin(world,0);draw(reference==1,world,0,0);glFinish();
        calls=(Calls){0};clock_t start=clock();
        for(int i=0;i<N;i++)draw(reference==1,world,repeat?0:i&1,0);
        ms[reference]=1000.0*(clock()-start)/CLOCKS_PER_SEC;
        if(reference==1)before=calls;else if(!reference)after=calls;
    }
    no_raster=0;
    assert(before.draw==N && after.draw==N);
    printf("%s %s: %d submissions (raster off); state calls %lu -> %lu; CPU %.3f -> %.3f ms\n",
           world?"world":"car",repeat?"repeated mesh":"alternating meshes",N,
           state_calls(before),state_calls(after),ms[1],ms[0]);
    printf("  previous tracker -> combined tracker: %.3f -> %.3f ms\n",ms[2],ms[0]);
    printf("  buffers %lu -> %lu, enables %lu -> %lu, disables %lu -> %lu, pointers %lu -> %lu, textures %lu -> %lu\n",
           before.buffer,after.buffer,before.enable,after.enable,before.disable,after.disable,
           before.pointer,after.pointer,before.texture,after.texture);fflush(stdout);
    return state_calls(after)<state_calls(before);
}
void render_tex_finish(RhiTexture id,int mipped);
static void texture_registry_check(void) {
    unsigned char before[64*64*4],after[sizeof before];
    RhiSamplerDesc expected[2];
    int saved_max=g_tex_aniso_max;
    float saved_aniso=g_tex_aniso;
    g_tex_aniso_max=2;g_tex_aniso=1;
    for(int i=0;i<2;i++) {
        assert(rhi_texture_generate_mips(texture[i])==RHI_OK);
        render_tex_finish(texture[i],1);
    }
    render_texture_clamp(texture[1]);
    render_texture_detail(2);
    for(int i=0;i<2;i++)expected[i]=*rhi_sampler_desc(rhi_texture_sampler(texture[i]));
    program.p->uAlphaTest=0;begin(1,0);
    for(int i=0;i<32;i++)draw(0,1,i&1,(i/4)&1);
    glReadPixels(0,0,64,64,GL_RGBA,GL_UNSIGNED_BYTE,before);
    render_texture_detail(1);
    for(int i=0;i<1024;i++) {
        RhiTexture t=rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,RHI_FORMAT_RGBA8,2,2,RHI_TEXTURE_SAMPLED});
        assert(t.id);render_tex_finish(t,1);rhi_texture_destroy(t);
    }
    render_texture_detail(2);
    for(int i=0;i<2;i++) {
        const RhiSamplerDesc *actual=rhi_sampler_desc(rhi_texture_sampler(texture[i]));
        assert(actual && !memcmp(actual,&expected[i],sizeof *actual));
    }
    begin(1,0);
    for(int i=0;i<32;i++)draw(0,1,i&1,(i/4)&1);
    glReadPixels(0,0,64,64,GL_RGBA,GL_UNSIGNED_BYTE,after);
    assert(!memcmp(before,after,sizeof before));
    assert(glGetError()==GL_NO_ERROR);
    g_tex_aniso_max=saved_max;g_tex_aniso=saved_aniso;
    puts("texture registry: 1024 transient textures preserve sampler and image bytes");
}
int main(void) {
    const char *image_path=getenv("SUBMISSION_IMAGE_OUTPUT");
    if(image_path) { image_output=fopen(image_path,"wb");assert(image_output); }
    assert(SDL_Init(SDL_INIT_VIDEO)==0 && rhi_prepare_window(RHI_BACKEND_DEFAULT)==RHI_OK);
    SDL_Window *w=SDL_CreateWindow("submission test",0,0,64,64,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN);assert(w);
    SDL_GLContext ctx=SDL_GL_CreateContext(w);assert(ctx);
    printf("renderer: %s; %s\n",glGetString(GL_RENDERER),glGetString(GL_VERSION));
    glViewport(0,0,64,64);program=render_program();assert(program.shader.id);
    render_world_pipelines(&program,&world_pipe);render_car_pipelines(&program,&car_pipe);
    ug2_copy(program.p->uMVP,identity,16);program.p->uAmbient=.5f;program.p->uDiffuse=.2f;
    program.p->uUseTex=1;program.p->uTextureAlpha=1;
    ug2_vec3(program.p->uColor,.6f,.7f,.8f);ug2_vec3(program.p->uCamPos,0,0,3);
    float v[2][15]={{-.8f,-.8f,0,0,0, .8f,-.8f,0,1,0, 0,.8f,0,.5f,1},
                      {-.6f,-.7f,-.1f,0,0, .7f,-.7f,-.1f,1,0, .2f,.9f,-.1f,.5f,1}};
    uint16_t indices[]={0,1,2};unsigned char color[]={100,180,210,255,190,120,160,255,150,210,110,255};
    N2Mesh meshes[2]={{.verts=v[0],.idx=indices,.vcol=color,.nverts=3,.nidx=3,.cat=N2_CAR_BODY},
                      {.verts=v[1],.idx=indices,.nverts=3,.nidx=3,.cat=N2_CAR_BODY}};
    N2Scene s={meshes,2,2};car=upload_scene(&s);assert(car);
    BatchedVertex shared[9]={0};
    for(int i=0;i<2;i++) {
        BatchedVertex verts[3];memset(verts,0,sizeof verts);
        for(int k=0;k<3;k++) {
            memcpy(verts[k].pos,v[i]+5*k,3*sizeof(float));memcpy(verts[k].uv,v[i]+5*k+3,2*sizeof(float));
            verts[k].normal[2]=1;memcpy(verts[k].col,color+4*k,4);
        }
        memcpy(shared+3+3*i,verts,sizeof verts);
        batch[i].vbo=rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX,RHI_UPDATE_STATIC,sizeof verts,verts});
        batch[i].ibo=rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_INDEX,RHI_UPDATE_STATIC,sizeof indices,indices});
        batch[i].index_count=3;assert(batch[i].vbo.id && batch[i].ibo.id);
        unsigned char pixels[]={180,100,60,255, 40,180,100,0, 80,120,190,128, 200,140,80,255};
        if(i)for(int k=0;k<16;k+=4){unsigned char t=pixels[k];pixels[k]=pixels[k+2];pixels[k+2]=t;}
        texture[i]=rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,RHI_FORMAT_RGBA8,2,2,RHI_TEXTURE_SAMPLED});
        assert(texture[i].id && rhi_texture_upload(texture[i],0,0,pixels,0)==RHI_OK);
        assert(rhi_texture_set_sampler(texture[i],rhi_sampler_create(&(RhiSamplerDesc){RHI_FILTER_NEAREST,
            RHI_FILTER_NEAREST,RHI_MIP_NONE,RHI_WRAP_CLAMP,RHI_WRAP_CLAMP,1}))==RHI_OK);
    }
    for(int world=0;world<2;world++)for(int mode=0;mode<3;mode++)for(int cutout=0;cutout<2;cutout++)
        image_check(world,mode,cutout);
    if(image_output) { assert(fclose(image_output)==0);image_output=NULL; }
    check_world_ranges(shared);
    int reduced=1;
    for(int world=0;world<2;world++)for(int repeat=0;repeat<2;repeat++)reduced&=bench(world,repeat);
    texture_registry_check();
    free_scene_gpu(car,2);
    for(int i=0;i<2;i++){rhi_buffer_destroy(batch[i].vbo);rhi_buffer_destroy(batch[i].ibo);rhi_texture_destroy(texture[i]);}
    rhi_shader_destroy(program.shader);SDL_GL_DeleteContext(ctx);SDL_DestroyWindow(w);SDL_Quit();
    if(!reduced){fputs("rhi_submission_test: FAIL (redundant driver calls remain)\n",stderr);return 1;}
    puts("rhi_submission_test: PASS");return 0;
}

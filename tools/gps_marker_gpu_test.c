/* Exercise the actual GPS mip upload and sampling on desktop GL and GLES. */
#include "../src/rhi_gl_state.h"
#include "../src/gps_marker.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    assert(SDL_Init(SDL_INIT_VIDEO)==0);
    assert(rhi_prepare_window(RHI_BACKEND_DEFAULT)==RHI_OK);
    /* The main-to-RGBA copy needs all four channels, as on iOS. */
    assert(SDL_GL_SetAttribute(SDL_GL_RED_SIZE,8)==0);
    assert(SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE,8)==0);
    assert(SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE,8)==0);
    assert(SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE,8)==0);
    SDL_Window *window=SDL_CreateWindow("GPS mip test",0,0,16,16,
                                       rhi_window_flags(RHI_BACKEND_DEFAULT)|SDL_WINDOW_HIDDEN);
    assert(window);
    assert(rhi_device_create(&(RhiDeviceDesc){RHI_BACKEND_DEFAULT,0,window})==RHI_OK);
    unsigned char raw[40]={0};
    for(int i=0;i<4;i++)raw[i*8+1]=0xf8;
    raw[32]=0x1f;
    GpsMarkerMips m={0};assert(gps_marker_mips_decode(raw,sizeof raw,8,8,1,&m));
    g_tex_aniso_max=(int)rhi_caps()->max_anisotropy;
    render_texture_detail(g_tex_aniso_max>1?2.0f:1.0f);
    RhiTexture guard=rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,RHI_FORMAT_RGBA8,1,1,RHI_TEXTURE_SAMPLED});
    assert(guard.id);
    glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,rhi_texture_native_id(guard));
    RhiTexture tex=gps_marker_upload_mips(&m);assert(tex.id);
    GLint active,bound;
    glGetIntegerv(GL_ACTIVE_TEXTURE,&active);glGetIntegerv(GL_TEXTURE_BINDING_2D,&bound);
    assert(active==GL_TEXTURE2 && (GLuint)bound==rhi_texture_native_id(guard));
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,rhi_texture_native_id(tex));
    int capped=1;
#ifdef N2_GLES
    const char *version=(const char *)glGetString(GL_VERSION);
    capped=(version && strncmp(version,"OpenGL ES 3",11)==0) || SDL_GL_ExtensionSupported("GL_APPLE_texture_max_level");
#endif
    if(capped) {GLint last;glGetTexParameteriv(GL_TEXTURE_2D,0x813D,&last);assert(last==m.authored_levels-1);}
    const RhiSamplerDesc *sampler=rhi_sampler_desc(rhi_texture_sampler(tex));
    assert(sampler && sampler->min_filter==RHI_FILTER_LINEAR && sampler->mag_filter==RHI_FILTER_LINEAR &&
           sampler->mip_filter==RHI_MIP_LINEAR && sampler->max_anisotropy==g_tex_aniso);
    render_texture_detail(1.0f);
    assert(rhi_sampler_desc(rhi_texture_sampler(tex))->max_anisotropy==1.0f);
    static const char *names[]={"aPosition"};
    RhiShaderDesc sd={0};
    sd.vertex_source=GLSL_VS_HEADER "attribute vec2 aPosition; varying vec2 uv; void main(){uv=aPosition*.5+.5;gl_Position=vec4(aPosition,0.,1.);}";
    sd.fragment_source=GLSL_FS_HEADER "varying vec2 uv; uniform sampler2D uTex; void main(){gl_FragColor=texture2D(uTex,uv);}";
    sd.attribute_names=names;sd.attribute_count=1;
    RhiShader shader=rhi_shader_create(&sd);assert(shader.id);
    static const float points[]={-1,-1,3,-1,-1,3};
    RhiBufferDesc bd={0};bd.usage=RHI_BUFFER_VERTEX;bd.update=RHI_UPDATE_STATIC;bd.size=sizeof points;bd.data=points;
    RhiBuffer buffer=rhi_buffer_create(&bd);assert(buffer.id);
    RhiPipelineDesc pd;rhi_pipeline_desc_init(&pd);pd.shader=shader;pd.vertex.attrib_count=1;
    pd.vertex.attribs[0].format=RHI_VERTEX_FLOAT2;pd.vertex.stride[0]=2*sizeof(float);
    pd.depth_test=0;pd.depth_write=0;pd.color_write=15;
    RhiPipeline pipe=rhi_pipeline_create(&pd);assert(pipe.id);
    assert(rhi_frame_begin(NULL)==RHI_OK);
    assert(rhi_cmd_clear_main_depth(1)==RHI_ERR_INVALID);
    for(int k=0;k<2;k++) {
        int size=k?4:8;unsigned char p[4]={0};
        rhi_cmd_set_viewport(0,0,size,size);
        rhi_cmd_bind_pipeline(pipe);rhi_cmd_bind_vertex_buffer(0,buffer,0);rhi_cmd_bind_texture(0,tex);rhi_cmd_draw(3,0);
        assert(rhi_read_pixels(size/2,16-size/2,1,1,RHI_READ_RGBA8,p,0)==RHI_OK);
        if(k) assert(p[2]>250 && p[0]<5);else assert(p[0]>250 && p[2]<5);
    }
    /* Start with depth zero so a later draw needs the depth-only clear. */
    const float background[4]={.25f,.5f,.75f,1};
    assert(rhi_cmd_clear_main(background,0)==RHI_OK);
    assert(rhi_cmd_clear_main_depth(0)==RHI_OK);  /* repeated clear in an open scope */
    /* Closing a main scope through a copy keeps its depth eligible to clear. */
    RhiTexture copy=rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,RHI_FORMAT_RGBA8,16,16,RHI_TEXTURE_COPY_DST});
    assert(copy.id && rhi_cmd_copy_main_to_texture(copy,0,0,16,16)==RHI_OK);
    assert(rhi_cmd_clear_main_depth(0)==RHI_OK);
    rhi_texture_destroy(copy);
    /* Both GPS depth modes leave the caller's GL state intact. */
    glEnable(GL_SCISSOR_TEST);glScissor(1,2,3,4);glDepthMask(GL_FALSE);
#ifdef N2_GLES
    glClearDepthf(.375f);glDepthRangef(.2f,.8f);
#else
    glClearDepth(.375);glDepthRange(.2,.8);
#endif
    glViewport(2,3,7,8);
    RhiStateSnapshot saved;rhi_cmd_save_state(&saved);
    assert(rhi_cmd_set_depth_range(0,.02f)==RHI_OK);
    GLfloat range[2];glGetFloatv(GL_DEPTH_RANGE,range);
    assert(range[0]==0 && range[1]>.019f && range[1]<.021f);
    rhi_cmd_restore_state(&saved);
    glGetFloatv(GL_DEPTH_RANGE,range);
    assert(range[0]>.199f && range[0]<.201f && range[1]>.799f && range[1]<.801f);
    assert(rhi_cmd_clear_main_depth(1)==RHI_OK);
    GLboolean mask;GLfloat clear;GLint viewport[4],scissor[4];
    glGetBooleanv(GL_DEPTH_WRITEMASK,&mask);glGetFloatv(GL_DEPTH_CLEAR_VALUE,&clear);
    glGetIntegerv(GL_VIEWPORT,viewport);glGetIntegerv(GL_SCISSOR_BOX,scissor);
    assert(!mask && clear==.375f && glIsEnabled(GL_SCISSOR_TEST));
    assert(viewport[0]==2 && viewport[1]==3 && viewport[2]==7 && viewport[3]==8);
    assert(scissor[0]==1 && scissor[1]==2 && scissor[2]==3 && scissor[3]==4);
    glGetFloatv(GL_DEPTH_RANGE,range);
    assert(range[0]>.199f && range[0]<.201f && range[1]>.799f && range[1]<.801f);
    glDisable(GL_SCISSOR_TEST);glDepthMask(GL_TRUE);
    unsigned char preserved[4]={0};
    assert(rhi_read_pixels(8,8,1,1,RHI_READ_RGBA8,preserved,0)==RHI_OK);
    assert(preserved[0]>=63 && preserved[0]<=65 && preserved[1]>=127 && preserved[1]<=129 && preserved[2]>=190 && preserved[2]<=192);
    pd.depth_test=1;pd.depth_write=1;
    RhiPipeline depth_pipe=rhi_pipeline_create(&pd);assert(depth_pipe.id);
    rhi_cmd_set_viewport(0,0,16,16);
    rhi_cmd_bind_pipeline(depth_pipe);rhi_cmd_bind_vertex_buffer(0,buffer,0);
    rhi_cmd_bind_texture(0,tex);rhi_cmd_draw(3,0);
    unsigned char after_clear[4]={0};
    assert(rhi_read_pixels(8,8,1,1,RHI_READ_RGBA8,after_clear,0)==RHI_OK);
    assert(after_clear[0]>250 || after_clear[2]>250);
    if(rhi_caps()->scene_target) {
        RhiSceneTarget scene={0};
        assert(rhi_scene_target_create(16,16,&scene)==RHI_OK);
        assert(rhi_cmd_select_scene_target(scene)==RHI_OK);
        assert(rhi_cmd_clear_main_depth(1)==RHI_ERR_INVALID);
        assert(rhi_cmd_clear_main(background,0)==RHI_OK);
        GLint scene_fbo,after_fbo;glGetIntegerv(GL_FRAMEBUFFER_BINDING,&scene_fbo);
        assert(rhi_cmd_clear_main_depth(1)==RHI_OK);
        glGetIntegerv(GL_FRAMEBUFFER_BINDING,&after_fbo);
        assert(scene_fbo==after_fbo && rhi_scene_target_is_selected(scene));
        rhi_cmd_bind_pipeline(depth_pipe);rhi_cmd_bind_vertex_buffer(0,buffer,0);
        rhi_cmd_bind_texture(0,tex);rhi_cmd_draw(3,0);
        RhiTexture completed=rhi_scene_target_flip(scene);assert(completed.id);
        assert(rhi_cmd_clear_main_depth(1)==RHI_OK);
        RhiPassDesc pass={0};pass.color.texture=completed;pass.color_load=RHI_LOAD_KEEP;
        assert(rhi_cmd_begin_pass(&pass)==RHI_OK);
        assert(rhi_cmd_clear_main_depth(1)==RHI_ERR_INVALID);
        unsigned char scene_pixels[16*16*4];
        assert(rhi_read_pass_rgba8(completed,16,16,scene_pixels)==RHI_OK);
        assert(scene_pixels[(8*16+8)*4]>250 || scene_pixels[(8*16+8)*4+2]>250);
        rhi_cmd_end_pass();
        GLint prior_fbo;glGetIntegerv(GL_FRAMEBUFFER_BINDING,&prior_fbo);
        assert(rhi_cmd_clear_main_depth(1)==RHI_OK);
        glGetIntegerv(GL_FRAMEBUFFER_BINDING,&after_fbo);
        assert(after_fbo==prior_fbo);
        assert(rhi_cmd_unselect_scene_target()==RHI_OK);
        rhi_scene_target_destroy(scene);
    }
    assert(rhi_frame_end()==RHI_OK);
    rhi_buffer_destroy(buffer);rhi_shader_destroy(shader);
    assert(glGetError()==GL_NO_ERROR);
    rhi_texture_destroy(tex);rhi_texture_destroy(guard);gps_marker_mips_free(&m);rhi_device_destroy();SDL_DestroyWindow(window);SDL_Quit();
    puts("gps_marker_gpu_test: PASS (authored mip selected on minification)");
    return 0;
}

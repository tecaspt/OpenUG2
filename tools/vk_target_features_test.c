/* Offscreen scene compositor and opt-in post-chain integration. */
#include "render_target.h"
#include "render.h"
#include "rear_mirror.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern unsigned rhi_vk_validation_messages;
extern RhiResult rhi_vk_clear_main_depth(float);
extern int rhi_vk_texture_readback(RhiTexture, int32_t, int32_t, void *);
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void) {
    if (SDL_Init(SDL_INIT_VIDEO)) return 77;
    SDL_Window *w = SDL_CreateWindow("targets", 0, 0, 64, 48, SDL_WINDOW_HIDDEN);
    if (!w) { SDL_Quit(); return 77; }
    RhiDeviceDesc d = { RHI_BACKEND_VULKAN, 0, w };
    if (rhi_device_create(&d) != RHI_OK) { SDL_DestroyWindow(w); SDL_Quit(); return 77; }
    RenderTarget rt = {0}; unsigned char p[4];
    const float color[4] = {0.25f, 0.5f, 0.75f, 1};
    CHECK(rhi_frame_begin(NULL) == RHI_OK);
    CHECK(render_target_begin(&rt, 64, 48, 0.5f));
    CHECK(rhi_cmd_clear_main(color, 1) == RHI_OK);
    render_target_present(&rt);
    CHECK(rhi_read_pixels(32, 24, 1, 1, RHI_READ_RGBA8, p, 0) == RHI_OK);
    CHECK(p[0] >= 63 && p[0] <= 65 && p[1] >= 127 && p[1] <= 129 && p[2] >= 190 && p[2] <= 192);
    CHECK(rhi_frame_end() == RHI_OK);
    const float tint[7] = {189,62,113,0.88f,0,0,0.091f}; render_target_set_tint(&rt, tint);
    unsigned char dark[4];
    for (int i = 0; i < 3; ++i) {
        float c[4] = {i == 1 ? 1.f : 0.f, i == 1 ? 1.f : 0.f, i == 1 ? 1.f : 0.f, 1};
        CHECK(rhi_frame_begin(NULL) == RHI_OK);
        CHECK(render_target_begin(&rt, 64, 48, 1));
        CHECK(rhi_cmd_clear_main(c, 1) == RHI_OK);
        render_target_present(&rt);
        CHECK(rt.post.history_valid);
        CHECK(rhi_read_pixels(32, 24, 1, 1, RHI_READ_RGBA8, p, 0) == RHI_OK);
        if (i == 0) { memcpy(dark, p, 4); CHECK(p[0] >= 12 && p[0] <= 18 && p[1] >= 2 && p[1] <= 8); }
        if (i == 1) CHECK(p[0] > 200 && p[1] > 200 && p[2] > 200);
        if (i == 2) CHECK(p[0] > dark[0] && p[1] > dark[1]);
        CHECK(rhi_frame_end() == RHI_OK);
    }
    /* Exercise the screen-tint fallback when the multi-pass chain is unavailable. */
    CHECK(rhi_frame_begin(NULL) == RHI_OK);
    CHECK(render_target_begin(&rt, 64, 48, 1));
    post_chain_destroy(&rt.post);
    CHECK(rhi_cmd_clear_main(color, 1) == RHI_OK);
    render_target_present(&rt);
    CHECK(rhi_read_pixels(32, 24, 1, 1, RHI_READ_RGBA8, p, 0) == RHI_OK);
    CHECK(p[0] > 0 && p[1] > 0 && p[2] > 0);
    CHECK(rhi_frame_end() == RHI_OK);

    /* Drive the actual road blur/apply and all retail environment faces. */
    {
        const float identity[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
        const float pos[3] = {0,0,0};
        const BatchedVertex verts[3] = {
            {{-1,-1,0},{0,0},{0,0,1},{255,255,255,255}},
            {{ 1,-1,0},{1,0},{0,0,1},{255,255,255,255}},
            {{ 0, 1,0},{.5f,1},{0,0,1},{255,255,255,255}} };
        const unsigned short indices[3] = {0,1,2};
        const unsigned char white[4] = {255,255,255,255};
        N2Batch batch = {0};
        batch.vbo = rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX,RHI_UPDATE_STATIC,sizeof verts,verts});
        batch.ibo = rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_INDEX,RHI_UPDATE_STATIC,sizeof indices,indices});
        batch.index_count=3; batch.bbox_min[0]=batch.bbox_min[1]=-1; batch.bbox_max[0]=batch.bbox_max[1]=1;
        batch.tex = rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,RHI_FORMAT_RGBA8,1,1,RHI_TEXTURE_SAMPLED});
        CHECK(batch.vbo.id && batch.ibo.id && batch.tex.id);
        CHECK(rhi_texture_upload(batch.tex,0,0,white,sizeof white)==RHI_OK);
        RProg prog = render_program(); CHECK(prog.shader.id);
        RoadReflectionTarget road = {0}; CarEnvironment env = {0};
        CHECK(SDL_setenv("OPENUG2_LOG_ROADREFL", "1", 1)==0);
        CHECK(SDL_setenv("OPENUG2_DUMP_ROADREFL", "build/scratch/v2-road.png", 1)==0);
        render_target_set_tint(&rt,NULL);
        CHECK(rhi_frame_begin(NULL)==RHI_OK);
        CHECK(render_target_begin(&rt,64,48,0.5f));
        const float black[4] = {0,0,0,1};
        CHECK(rhi_cmd_clear_main(black,0.5f)==RHI_OK);
        CHECK(render_road_reflection_target(&prog,&road,&batch,1,&batch,1,identity,0,3,NULL,NULL)>=3);
        CHECK(road.ready && !road.failed && road.have_mean && road.dumped);
        unsigned char *target_pixels = malloc(320 * 240 * 4);
        CHECK(target_pixels && rhi_vk_texture_readback(road.color[0],0,0,target_pixels));
        CHECK(target_pixels[4 * (120 * 320 + 160)] > 100);
        free(target_pixels);
        batch.wettable=1;
        CHECK(render_road_reflection_apply(&prog,&road,&batch,1,identity)==1);
        CHECK(rhi_read_pixels(16,12,1,1,RHI_READ_RGBA8,p,0)==RHI_OK && p[0]>50);
        batch.wettable=0;
        CHECK(render_car_environment_retail(&prog,&env,&batch,1,NULL,0,pos,3,0)>=0);
        CHECK(env.ready && env.covered==63 && env.size==128 && prog.p->uEnvReady==1);
        target_pixels=malloc(128 * 128 * 4); CHECK(target_pixels);
        for (int face=0;face<6;face++) {
            CHECK(rhi_vk_texture_readback(env.cube[env.front],face,0,target_pixels));
            CHECK(target_pixels[3]==255);
        }
        free(target_pixels);
        render_target_present(&rt);
        CHECK(rhi_frame_end()==RHI_OK);
        free_car_environment(&env); free_road_reflection_target(&road);
        rhi_shader_destroy(prog.shader); rhi_texture_destroy(batch.tex);
        rhi_buffer_destroy(batch.vbo); rhi_buffer_destroy(batch.ibo);
    }
    /* Mirror captures a scene and draws its bordered, horizontally flipped view. */
    {
        RearMirror mirror = {0};
        CHECK(rhi_frame_begin(NULL)==RHI_OK);
        CHECK(rear_mirror_begin(&mirror));
        const float red[4]={1,0,0,1};
        CHECK(rhi_cmd_clear_main(red,1)==RHI_OK);
        rear_mirror_finish(&mirror);
        rear_mirror_draw(&mirror,64,48);
        CHECK(rhi_read_pixels(32,7,1,1,RHI_READ_RGBA8,p,0)==RHI_OK);
        CHECK(p[0]>200 && p[1]<20);
        CHECK(rhi_frame_end()==RHI_OK);
        rear_mirror_destroy(&mirror);
    }
    /* The movie quad uses the same position, UV and sampler contract. */
    {
        static const char *names[]={"aPos","aUV"};
        RhiShaderDesc desc={0}; desc.label="movie"; desc.vertex_source="void main(){}";
        desc.fragment_source="void main(){}"; desc.attribute_names=names; desc.attribute_count=2;
        RhiShader shader=rhi_shader_create(&desc); CHECK(shader.id); rhi_shader_destroy(shader);
    }
    /* Exercise the showroom's real parameter block and vertex layout. */
    {
        static const char *names[]={"aPos","aUV","aNor","aColor"};
        static const RhiParamLayout *blocks[]={&ug2_params_layout};
        const float verts[]={-1,-1,0,0,0, 3,-1,0,1,0, -1,3,0,0,1};
        const float normals[]={0,0,1, 0,0,1, 0,0,1};
        const unsigned char colors[]={255,255,255,255, 255,255,255,255, 255,255,255,255};
        RhiBuffer v=rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX,RHI_UPDATE_STATIC,sizeof verts,verts});
        RhiBuffer n=rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX,RHI_UPDATE_STATIC,sizeof normals,normals});
        RhiBuffer c=rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX,RHI_UPDATE_STATIC,sizeof colors,colors});
        CHECK(v.id && n.id && c.id);
        RhiTexture white = rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,RHI_FORMAT_RGBA8,1,1,RHI_TEXTURE_SAMPLED});
        const unsigned char white_pixel[]={255,255,255,255};
        CHECK(white.id && rhi_texture_upload(white,0,0,white_pixel,4)==RHI_OK);
        for(int i=0;i<3;i++) {
            RhiShaderDesc sd={0}; sd.label=i==2?"GPS marker":i?"showroom overbright":"showroom";
            sd.vertex_source="void main(){}"; sd.fragment_source="void main(){}";
            sd.attribute_names=names; sd.attribute_count=4; sd.param_blocks=blocks; sd.param_block_count=1;
            RhiShader sh=rhi_shader_create(&sd); CHECK(sh.id);
            UG2Params *u=rhi_shader_params(sh,0); CHECK(u);
            u->uMVP[0]=u->uMVP[5]=u->uMVP[10]=u->uMVP[15]=1;
            u->uModel[0]=u->uModel[5]=u->uModel[10]=u->uModel[15]=1;
            u->uColor[0]=1; u->uVColor=2; u->uAlpha=1; u->uSoft=i?5:0;
            RhiPipelineDesc pd; rhi_pipeline_desc_init(&pd); pd.shader=sh;
            pd.vertex.attribs[0]=(RhiVertexAttrib){3,2,0,RHI_VERTEX_UNORM8X4};
            pd.vertex.attribs[1]=(RhiVertexAttrib){0,0,0,RHI_VERTEX_FLOAT3};
            pd.vertex.attribs[2]=(RhiVertexAttrib){1,0,12,RHI_VERTEX_FLOAT2};
            pd.vertex.attribs[3]=(RhiVertexAttrib){2,1,0,RHI_VERTEX_FLOAT3};
            pd.vertex.attrib_count=4; pd.vertex.stride[0]=20; pd.vertex.stride[1]=12; pd.vertex.stride[2]=4;
            pd.cull=RHI_CULL_NONE; pd.depth_test=i==2; pd.depth_write=i==2;
            RhiPipeline pipeline=rhi_pipeline_create(&pd); CHECK(pipeline.id);
            CHECK(rhi_frame_begin(NULL)==RHI_OK);
            const float black[]={0,0,0,1}; CHECK(rhi_cmd_clear_main(black,i==2?0:1)==RHI_OK);
            rhi_cmd_bind_texture(0,white);
            rhi_cmd_bind_pipeline(pipeline); rhi_cmd_bind_vertex_buffer(0,v,0);
            rhi_cmd_bind_vertex_buffer(1,n,0); rhi_cmd_bind_vertex_buffer(2,c,0);
            rhi_cmd_draw(3,0);
            CHECK(rhi_read_pixels(32,24,1,1,RHI_READ_RGBA8,p,0)==RHI_OK);
            if (i==2) {
                CHECK(p[0]==0);
                CHECK(rhi_vk_clear_main_depth(1)==RHI_OK);
                CHECK(rhi_read_pixels(32,24,1,1,RHI_READ_RGBA8,p,0)==RHI_OK && p[0]==0);
                rhi_cmd_draw(3,0);
                CHECK(rhi_read_pixels(32,24,1,1,RHI_READ_RGBA8,p,0)==RHI_OK && p[0]>240 && p[1]<10);
            } else CHECK(i ? (p[0]>=119 && p[0]<=121 && p[1]>=89 && p[1]<=91) : (p[0]>240 && p[1]<10));
            CHECK(rhi_frame_end()==RHI_OK);
            rhi_shader_destroy(sh);
        }
        rhi_texture_destroy(white);
        rhi_buffer_destroy(v); rhi_buffer_destroy(n); rhi_buffer_destroy(c);
    }
    render_target_destroy(&rt);
    CHECK(rhi_vk_validation_messages == 0);
    rhi_device_destroy(); SDL_DestroyWindow(w); SDL_Quit();
    puts("vk target features: PASS"); return 0;
}

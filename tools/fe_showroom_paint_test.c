#define GL_GLEXT_PROTOTYPES
#include "rhi_gl.h"
#include <SDL2/SDL_opengl.h>
#include <assert.h>
#include <stdio.h>
#include "../src/fe_showroom.c"

static void check_highlight(GLuint program, int textured, int decal,
                            float paint_alpha, int expected)
{
    glUniform1f(glGetUniformLocation(program, "uUseTex"), textured);
    glUniform1f(glGetUniformLocation(program, "uDecal"), decal);
    glUniform1f(glGetUniformLocation(program, "uAlpha"), paint_alpha);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    unsigned char rgba[4];
    glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    if (abs(rgba[0] - expected) > 1) {
        fprintf(stderr, "textured=%d decal=%d paint alpha=%g: highlight %u, expected %d\n",
                textured, decal, paint_alpha, rgba[0], expected);
        exit(1);
    }
}

static void put_u32(unsigned char *dst, uint32_t value)
{
    for (int i = 0; i < 4; i++) dst[i] = value >> (8 * i);
}

static void add_bgra_slot(unsigned char *pack, int index, uint32_t key,
                          const unsigned char pixels[12])
{
    enum { RAW_BYTES = 56, SLOT_BYTES = 16 + 1 + RAW_BYTES / 8 + RAW_BYTES };
    unsigned offset = 64 + index * SLOT_BYTES;
    unsigned char *slot = pack + 16 + index * 24;
    put_u32(slot, key);
    put_u32(slot + 4, offset);
    put_u32(slot + 8, SLOT_BYTES);
    put_u32(slot + 12, RAW_BYTES);
    put_u32(slot + 16, RAW_BYTES - 12 + 0x88);

    unsigned char raw[RAW_BYTES] = {0};
    memcpy(raw, pixels, 12);
    put_u32(raw + 12, key);
    raw[12 + 0x20] = 3;
    raw[12 + 0x22] = 1;
    raw[12 + 0x26] = 0x20;

    // A literal-only JDLZ stream.
    unsigned char *blob = pack + offset;
    memcpy(blob, "JDLZ", 4);
    put_u32(blob + 8, RAW_BYTES);
    put_u32(blob + 12, SLOT_BYTES);
    blob += 16;
    for (int i = 0; i < RAW_BYTES; i += 8) {
        blob++;
        if (i == 0) blob++;
        memcpy(blob, raw + i, 8);
        blob += 8;
    }
}

static void check_selected_paint(GLuint program)
{
    unsigned char pack[224] = {0};
    put_u32(pack, 0xb3310000);
    put_u32(pack + 4, 56);
    put_u32(pack + 8, 0x33310003);
    put_u32(pack + 12, 48);
    add_bgra_slot(pack, 0, cd_hash("RSX_DOORLINE"),
                  (const unsigned char[]){31,21,11,131, 31,21,11,131, 31,21,11,131});
    add_bgra_slot(pack, 1, cd_hash("RSX_DOORLINE_MASK"),
                  (const unsigned char[]){255,0,255,255, 0,64,0,0, 0,200,0,0});

    const CdPaint stock = {.key = 1, .rgb = {12,48,100}, .gloss = 128};
    const CdPaint selected = {.key = 2, .rgb = {13,49,101}, .gloss = 65};
    FeShowroomPaintAtlas cache = {0};
    const RhiTexture none = {0};
    RhiTexture atlas = fe_showroom_select_paint_atlas(&cache, &selected, &stock,
                                                      none, none, (FeShowroomVinyl){0}, "RSX", pack, sizeof pack, 1);
    assert(atlas.id);
    glBindTexture(GL_TEXTURE_2D, rhi_gl_texture_name(atlas));
    unsigned char rgba[12] = {0};
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    const unsigned char expected[] = {13,49,101,65, 11,34,65,97, 11,21,31,131};
    assert(memcmp(rgba, expected, sizeof expected) == 0);
    assert(fe_showroom_select_paint_atlas(&cache, &selected, &stock, none, none, (FeShowroomVinyl){0},
                                          "RSX", pack, sizeof pack, 1).id == atlas.id);
    check_highlight(program, 1, 0, selected.gloss / 255.0f, 97);
    rhi_texture_destroy(cache.texture);
}

static void check_authored_vinyl(GLuint program)
{
    unsigned char pack[224] = {0};
    put_u32(pack, 0xb3310000);
    put_u32(pack + 4, 56);
    put_u32(pack + 8, 0x33310003);
    put_u32(pack + 12, 48);
    add_bgra_slot(pack, 0, cd_hash("RSX_DOORLINE"),
                  (const unsigned char[]){31,21,11,131, 31,21,11,131, 31,21,11,131});
    add_bgra_slot(pack, 1, cd_hash("RSX_DOORLINE_MASK"),
                  (const unsigned char[]){255,0,255,255, 0,0,0,0, 0,64,0,0});

    const CdPaint paint = {.key = 2, .rgb = {13,49,101}, .gloss = 65};
    ShowroomVinylLayer vinyl = {
        .art = {.w = 3, .h = 1, .palette = {134,23,129,255}},
        .mask = {.palette = {0,0,0,255, 0,64,0,255, 0,255,0,0}},
        .art_indices = (unsigned char[]){0,0,0},
        .mask_indices = (unsigned char[]){0,1,2},
    };
    RhiTexture atlas = build_paint_atlas(&paint, "RSX", pack, sizeof pack, 1, &vinyl, 1);
    assert(atlas.id);
    glBindTexture(GL_TEXTURE_2D, rhi_gl_texture_name(atlas));
    unsigned char rgba[12] = {0};
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    const unsigned char expected[] = {13,49,101,65, 70,35,117,159, 69,21,82,192};
    assert(memcmp(rgba, expected, sizeof expected) == 0);
    check_highlight(program, 1, 0, paint.gloss / 255.0f, 159);
    rhi_texture_destroy(atlas);
}

static void check_remapped_stack(GLuint program)
{
    unsigned char pack[224] = {0};
    put_u32(pack, 0xb3310000);
    put_u32(pack + 4, 56);
    put_u32(pack + 8, 0x33310003);
    put_u32(pack + 12, 48);
    add_bgra_slot(pack, 0, cd_hash("RSX_DOORLINE"),
                  (const unsigned char[]){31,21,11,131, 31,21,11,131, 31,21,11,131});
    add_bgra_slot(pack, 1, cd_hash("RSX_DOORLINE_MASK"),
                  (const unsigned char[]){0,0,0,0, 0,0,0,0, 0,64,0,0});

    const CdPaint paint = {.key = 2, .rgb = {13,49,101}, .gloss = 65};
    ShowroomVinylLayer layers[] = {
        {
            .art = {.w = 3, .h = 1, .palette = {134,23,129,255}},
            .mask = {.palette = {0,64,0,0, 0,128,0,0, 0,255,0,0}},
            .art_indices = (unsigned char[]){0,0,0},
            .mask_indices = (unsigned char[]){0,1,2},
        },
        {
            .art = {.w = 3, .h = 1, .palette = {0,255,0,222, 255,0,0,222, 128,128,128,222,
                                                255,255,255,222, 254,2,1,222}},
            .mask = {.palette = {0,128,0,0, 0,64,0,0, 0,127,0,0}},
            .art_indices = (unsigned char[]){0,1,2},
            .mask_indices = (unsigned char[]){0,1,2},
        },
    };
    const unsigned char colors[3][4] = {{199,83,17,121}, {11,223,31,211}, {97,53,251,189}};
    remap_vinyl_palette(layers[1].art.palette, colors);
    // Retail 0x612093–0x61221b outputs these saturated and near-zero channel cases.
    const unsigned char remapped[] = {255,255,255,211, 250,53,96,188};
    assert(memcmp(layers[1].art.palette + 12, remapped, sizeof remapped) == 0);

    RhiTexture atlas = build_paint_atlas(&paint, "RSX", pack, sizeof pack, 1, layers, 2);
    assert(atlas.id);
    glBindTexture(GL_TEXTURE_2D, rhi_gl_texture_name(atlas));
    unsigned char rgba[12] = {0};
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    const unsigned char expected[] = {11,223,31,211, 112,37,192,221, 80,98,88,117};
    assert(memcmp(rgba, expected, sizeof expected) == 0);
    check_highlight(program, 1, 0, paint.gloss / 255.0f, 221);
    rhi_texture_destroy(atlas);
}

int main(void)
{
    assert(SDL_Init(SDL_INIT_VIDEO) == 0);
    SDL_Window *window = SDL_CreateWindow("showroom paint test", 0, 0, 16, 16,
                                         SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    assert(window);
    SDL_GLContext context = SDL_GL_CreateContext(window);
    assert(context);

    // Drive the production fragment shader with a pure specular highlight.
    const RhiShaderDesc desc = {
        .vertex_source =
            "varying vec4 vCarD0,vCarD1,vColor;varying vec3 vCarEnv,vNormal,vPos;"
            "varying vec2 vUV;"
            "void main(){gl_Position=gl_Vertex;vUV=vec2(0.5);"
            "vCarD0=vec4(0.0,0.0,0.0,0.5);vCarD1=vec4(0.5);"
            "vColor=vec4(1.0);vCarEnv=vNormal=vPos=vec3(0.0,0.0,1.0);}",
        .fragment_source = (const char *)room_fs,
        .label = "showroom paint"
    };
    RhiShader shader = rhi_shader_create(&desc);
    assert(shader.id);
    GLuint program = rhi_gl_shader_program(shader);
    glUseProgram(program);
    glUniform1f(glGetUniformLocation(program, "uCarModel"), 1.0f);
    glUniform1i(glGetUniformLocation(program, "uEnvCube"), 1);

    GLuint texture;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    const unsigned char texel[] = {12, 48, 100, 128};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, texel);
    const GLfloat vertices[] = {-1,-1, 3,-1, -1,3};
    glVertexPointer(2, GL_FLOAT, 0, vertices);
    glEnableClientState(GL_VERTEX_ARRAY);
    glDisable(GL_DITHER);

    // At 0x35ac and 0x35bc, these varyings make red equal the diffuse sample's alpha.
    check_highlight(program, 1, 0, 64.0f / 255.0f, 128); // diffuse atlas supplies alpha
    check_highlight(program, 0, 0, 128.0f / 255.0f, 128);
    check_highlight(program, 1, 1, 64.0f / 255.0f, 64); // decal alpha is coverage
    check_highlight(program, 0, 0, 0.0f, 0);
    check_highlight(program, 0, 0, 1.0f, 255);

    check_selected_paint(program);
    check_authored_vinyl(program);
    check_remapped_stack(program);

    glDeleteTextures(1, &texture);
    rhi_shader_destroy(shader);
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    puts("fe_showroom_paint_test: PASS");
    return 0;
}

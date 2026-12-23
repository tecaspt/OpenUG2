/* Headless draw of the NIS intro characters: scene 08 at six frames through its camera (track 0) on a plain
 * ground quad and scene 12 once, saved as one PNG. Usage: nis_render_check DATA OUTPUT.png */
#include "nis_flyover.h"
#include "nis_render.h"
#include "rhi_gl.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 640
#define H 480

static unsigned char *slurp(const char *root, const char *rel, size_t *n) {
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", root, rel);
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long l = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *b = l > 0 ? malloc((size_t)l) : NULL;
    *n = b ? fread(b, 1, (size_t)l, f) : 0; fclose(f); return b;
}

int main(int argc, char **argv) {
    if (argc != 3) { fprintf(stderr, "usage: nis_render_check DATA OUTPUT.png\n"); return 2; }
    size_t cn = 0, sn[2] = {0, 0};
    unsigned char *camera = slurp(argv[1], "GLOBAL/InGameRace.bun", &cn);
    unsigned char *scene[2] = { slurp(argv[1], "NIS/Scene_IntroNis08_BundleB.bun", &sn[0]),
                                slurp(argv[1], "NIS/Scene_IntroNis12_BundleB.bun", &sn[1]) };
    if (!camera || !scene[0] || !scene[1]) { puts("nis_render_check: SKIP (no data)"); return 77; }
    SDL_Init(SDL_INIT_VIDEO);
    rhi_prepare_window(RHI_BACKEND_DEFAULT);
    SDL_Window *win = SDL_CreateWindow("nis", 0, 0, W, H, rhi_window_flags(RHI_BACKEND_DEFAULT) | SDL_WINDOW_HIDDEN);
    RhiDeviceDesc dev = { RHI_BACKEND_DEFAULT, 0, win };
    if (rhi_device_create(&dev) != RHI_OK) { puts("rhi fail"); return 1; }
    RProg r = render_program();
    ClData light;
    assert(cl_load(&light, argv[1]));
    UG2CarPipelines pipe;
    render_car_pipelines(&r, &pipe);
    GpuMesh quad = make_quad();

    static unsigned char sheet[H * 3 * W * 3 * 3], px[W * H * 3];
    const int frames[7] = {0, 45, 90, 120, 150, 179, 100};
    for (int shot = 0; shot < 7; shot++) {
        int which = shot < 6 ? 0 : 1, frame = frames[shot];
        const char *name = which ? "IntroNis12" : "IntroNis08";
        NisFlyoverTrack track;
        assert(nis_scene_camera_load(&track, name, camera, cn, scene[which], sn[which]));
        track.ticks = (which ? 200 : 180) * 2;                   /* camera time = playhead / C (0x44ff0c) */
        NisFlyoverPose pose;
        NisAnchor origin = {{0, 0, 0}, 0};
        nis_scene_camera_sample(&track, frame * 2, &origin, &pose);
        NisSceneChars *chars = nis_scene_chars_load(scene[which], sn[which]);
        assert(chars);
        NisRender *nr = nis_render_create(chars);
        assert(nr);

        float look[3] = {pose.look[0] - pose.eye[0], pose.look[1] - pose.eye[1], pose.look[2] - pose.eye[2]};
        float view[16], proj[16], vp[16], anchor[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        mat_lookat(pose.eye, look, view);
        mat_persp(2 * atanf(tanf(pose.fov / 2) * H / W), (float)W / H, 0.1f, 500, proj);
        mat_mul(proj, view, vp);
        NisRenderPass pass = { &r, &light, view, vp, pose.eye, NULL, 0 };

        static const float sky[4] = {0.10f, 0.11f, 0.14f, 1};
        assert(rhi_frame_begin(NULL) == RHI_OK);
        rhi_cmd_clear_main(sky, 1);
        /* ground: flat grey 40 m square */
        float ground[16] = {40, 0, 0, 0, 0, 40, 0, 0, 0, 0, 1, 0, -20, -20, 0, 1};
        mat_mul(vp, ground, r.p->uMVP);
        render_model(&r, ground);
        r.p->uUnlit = 1; r.p->uUseTex = 0; r.p->uAlpha = 1; r.p->uSoft = 0; r.p->uCarModel = 0;
        r.p->uFogDensity = 0; r.p->uTex = 0;
        ug2_vec3(r.p->uColor, 0.22f, 0.22f, 0.23f);
        rhi_cmd_bind_pipeline(pipe.opaque[RHI_CULL_NONE]);
        rhi_cmd_bind_vertex_buffer(0, quad.vbo, 0);
        rhi_cmd_bind_vertex_buffer(1, quad.nbo, 0);
        rhi_cmd_bind_vertex_buffer(2, (RhiBuffer){0}, 0);
        rhi_cmd_bind_index_buffer(quad.ibo);
        rhi_cmd_draw_indexed(6, 0);
        static unsigned char before[W * H * 3];
        assert(rhi_read_pixels(0, 0, W, H, RHI_READ_RGB8, before, 0) == RHI_OK);

        int draws = nis_render_draw(nr, &pass, anchor, (float)frame, 1);
        assert(draws > chars->nactors);
        assert(rhi_read_pixels(0, 0, W, H, RHI_READ_RGB8, px, 0) == RHI_OK);
        assert(glGetError() == GL_NO_ERROR);
        int changed = 0;
        for (int i = 0; i < W * H; i++) changed += memcmp(px + i * 3, before + i * 3, 3) != 0;
        printf("%s frame %d: %d draws, %d character pixels\n", name, frame, draws, changed);
        assert(changed > 500);

        if (which) {                                         /* cost: new pose every call, GPU drained */
            const int runs = 60;
            double cpu = 0;
            Uint64 t0 = SDL_GetPerformanceCounter(), hz = SDL_GetPerformanceFrequency();
            for (int i = 0; i < runs; i++) {
                Uint64 a = SDL_GetPerformanceCounter();
                nis_render_draw(nr, &pass, anchor, (float)(frame + i), 1);
                cpu += (double)(SDL_GetPerformanceCounter() - a) / hz;
            }
            assert(rhi_read_pixels(0, 0, 1, 1, RHI_READ_RGB8, before, 0) == RHI_OK);
            printf("scene 12 draw: CPU %.2f ms (skin + upload + submit), %.2f ms with the GPU drained\n",
                   cpu * 1e3 / runs, (double)(SDL_GetPerformanceCounter() - t0) / hz * 1e3 / runs);
            assert(glGetError() == GL_NO_ERROR);
        }
        rhi_frame_end();
        for (int y = 0; y < H; y++)
            memcpy(sheet + (((shot / 3) * H + y) * 3 * W + (shot % 3) * W) * 3, px + y * W * 3, W * 3);
        nis_render_free(nr);
        nis_scene_chars_free(chars);
    }
    write_png(argv[2], W * 3, H * 3, sheet);
    printf("wrote %s\n", argv[2]);
    cl_free(&light);
    return 0;
}

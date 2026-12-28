#include "car_aux_paint.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static UG2Params *params;
static UG2Params drawn;
static RhiPipeline pipeline;
static RhiTexture texture;
static unsigned draws, restores;

void rhi_cmd_save_state(RhiStateSnapshot *state) {
    memset(state, 0, sizeof *state);
    state->opaque[0] = pipeline.id;
    state->opaque[1] = texture.id;
}
void rhi_cmd_restore_state(const RhiStateSnapshot *state) {
    pipeline.id = state->opaque[0];
    texture.id = state->opaque[1];
    restores++;
}
void rhi_cmd_bind_pipeline(RhiPipeline value) { pipeline = value; }
void rhi_cmd_bind_texture(uint32_t slot, RhiTexture value) {
    assert(slot == 0);
    texture = value;
}
void render_draw_gpumesh(const GpuMesh *mesh) {
    assert(mesh);
    drawn = *params;
    assert(texture.id == 17);
    assert(pipeline.id == (drawn.uTextureAlpha ? 22u : 21u));
    draws++;
}

static void check_mode(int requested, int authored, int expected) {
    UG2Params state = {0};
    state.uAlpha = .3f;
    state.uRimTint = 1;
    state.uColor[0] = .25f;
    state.uVColor = .75f;
    const UG2Params before = state;
    RProg rp = {.p = &state};
    UG2CarPipelines pipelines = {0};
    pipelines.opaque[RHI_CULL_NONE].id = 21;
    pipelines.glass.id = 22;
    GpuMesh mesh = {0};
    mesh.draw_mode = authored;
    mesh.cbo.id = 1;
    params = &state;
    pipeline.id = 8;
    texture.id = 9;
    car_aux_paint_draw_brake(&rp, &pipelines, &mesh, (RhiTexture){17}, requested);
    assert(drawn.uAlpha == .3f && drawn.uRimTint == 1 && drawn.uColor[0] == .25f);
    assert(drawn.uUseTex == 1 && drawn.uVColor == 2);
    assert(drawn.uAlphaTest == (expected == N2_DRAW_CUTOUT));
    assert(drawn.uTextureAlpha == (expected == N2_DRAW_BLEND));
    assert(!memcmp(&state, &before, sizeof state));
    assert(pipeline.id == 8 && texture.id == 9);
}

int main(void) {
    check_mode(N2_DRAW_OPAQUE, 0, N2_DRAW_OPAQUE);
    check_mode(N2_DRAW_CUTOUT, 0, N2_DRAW_CUTOUT);
    check_mode(N2_DRAW_BLEND, 0, N2_DRAW_BLEND);
    check_mode(N2_DRAW_BLEND, N2_DRAW_CUTOUT, N2_DRAW_CUTOUT);
    assert(draws == 4 && restores == 4);
    puts("car_aux_paint_draw_test: PASS");
    return 0;
}

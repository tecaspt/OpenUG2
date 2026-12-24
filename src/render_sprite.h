#ifndef OPENUG2_RENDER_SPRITE_H
#define OPENUG2_RENDER_SPRITE_H
/* One textured quad of render_sprites (upstream OpenUG2 93a1aa2a): centre +- ax +- ay, half extents in world
 * units; the texture's row 0 is at +ay; rgba multiplies the texel. */
typedef struct { float c[3], ax[3], ay[3], uv[4]; unsigned char rgba[4]; } RenderSprite;

/* Its four corners as x y z u v, and their colours. */
static inline void render_sprite_quad(const RenderSprite *s, float vertex[20], unsigned char colour[16]) {
    static const float corner[4][2] = { {-1,-1}, {1,-1}, {1,1}, {-1,1} };
    for (int k = 0; k < 4; k++, vertex += 5) {
        for (int a = 0; a < 3; a++) vertex[a] = s->c[a] + s->ax[a] * corner[k][0] + s->ay[a] * corner[k][1];
        vertex[3] = corner[k][0] < 0 ? s->uv[0] : s->uv[2];
        vertex[4] = corner[k][1] < 0 ? s->uv[3] : s->uv[1];
        for (int c = 0; c < 4; c++) colour[k * 4 + c] = s->rgba[c];
    }
}
#endif

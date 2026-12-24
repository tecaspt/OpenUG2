/* shop_marker_draw.h -- GL side of the shop markers: textures and one draw of all live particles.
 * Included by main.c only; the rules are in shop_fx.h. */
#ifndef OPENUG2_SHOP_MARKER_DRAW_H
#define OPENUG2_SHOP_MARKER_DRAW_H

#include "render.h"
#include "shop_fx.h"
#include "tire_marks.h"     /* tm_payload_base */

typedef struct {
    ShopMarkers m;                          /* what the live particles refer to */
    ShopFx fx;
    RhiTexture texture[SHOP_MAX_TEXTURES];
    uint8_t additive[SHOP_MAX_TEXTURES];    /* the texture's own blend mode */
    unsigned long generation;               /* city generation + 1, 0 before the first */
} ShopMarkerDraw;

/* The effects name their textures; icons are in the global pack, ring and smoke in InGameCommon. */
static inline void shop_marker_textures(ShopMarkerDraw *d, const char *dataroot) {
    int missing = d->m.ntexture;
    for (int pack = 0; pack < 2 && missing; pack++) {
        char path[1024];
        long len = 0;
        unsigned char *data;
        if (pack) data = load_global_car_data(dataroot, &len);
        else { snprintf(path, sizeof path, "%s/GLOBAL/InGameCommon.bun", dataroot); data = n2_read_file(path, &len); }
        if (!data) continue;
        N2Tpk tpk = n2_tpk_open(data, len);
        /* the shared reader skips palette bytes of 0x11 as padding (TM-15.5) */
        if (!pack) for (int b = 0; b < tpk.nblk; b++) tpk.blk[b].dbase = tm_payload_base(data, tpk.blk[b].dbase);
        for (int t = 0; t < d->m.ntexture; t++) {
            N2Tex tex = {0};
            if (d->texture[t].id || !n2_tpk_decode(data, len, tpk, cd_hash(d->m.texture[t]), &tex)) continue;
            d->texture[t] = upload_tex(&tex);
            d->additive[t] = tex.blend == 2;
            render_texture_clamp_edges(d->texture[t]);
            free(tex.rgb); free(tex.alpha); free(tex.dxt);
            missing--;
        }
        free(tpk.blk); free(data);
    }
    printf("shop markers: %d of %d textures\n", d->m.ntexture - missing, d->m.ntexture);
}

/* One frame: moves the particles by dt and draws them. generation changes when the city is swapped; the placements
 * are the whole city's, so live particles survive a swap. V and P are column-major. Returns the draws. */
static inline int shop_marker_frame(ShopMarkerDraw *d, const RProg *rp, const char *dataroot, const ShopMarkers *m,
                                    unsigned long generation, uint32_t group, float dt, int particles,
                                    const float eye[3], const float V[16], const float P[16], const float MVP[16], int width) {
    static RenderSprite sprite[RENDER_SPRITES_MAX];
    if (generation + 1 != d->generation) {
        d->generation = generation + 1;
        if (memcmp(&d->m, m, sizeof *m)) {
            for (int t = 0; t < SHOP_MAX_TEXTURES; t++) if (d->texture[t].id) rhi_texture_destroy(d->texture[t]);
            memset(d->texture, 0, sizeof d->texture);
            d->m = *m;
            shop_fx_reset(&d->fx, 1);
            if (m->nplacement) shop_marker_textures(d, dataroot);
        }
    }
    if (!d->m.nplacement || !shop_fx_step(&d->fx, &d->m, group, eye, dt, particles)) return 0;
    /* 512 pixels is retail's limit at its own resolutions; wider frames keep the look of a 1280 one [host choice]. */
    ShopFxView view = { .pixels = P[0] * 0.5f * (float)(width < 1280 ? width : 1280), .cap = 512 };
    for (int a = 0; a < 3; a++) {
        view.pos[a] = eye[a]; view.right[a] = V[4*a]; view.up[a] = V[4*a+1]; view.forward[a] = -V[4*a+2];
    }
    /* Retail draws what faces the camera first, in record order (icon, then smoke), and flat quads after. Parts that
     * share a texture and blend are drawn together here. */
    RenderSpriteBatch batch[SHOP_MAX_TEXTURES * 3];
    int nb = 0, n = 0;
    for (int pass = 0; pass < 3; pass++) for (int t = 0; t < d->m.ntexture; t++) {
        if (!d->texture[t].id || (pass < 2 && d->additive[t] != (pass == 0))) continue;
        int c = shop_fx_sprites(&d->fx, &d->m, t, pass == 2, &view, sprite + n, RENDER_SPRITES_MAX - n);
        if (c) batch[nb++] = (RenderSpriteBatch){ d->texture[t], n, c, d->additive[t] };
        n += c;
    }
    return render_sprites(rp, sprite, batch, nb, MVP);
}
#endif

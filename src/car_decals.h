#ifndef OPENUG2_CAR_DECALS_H
#define OPENUG2_CAR_DECALS_H

#include "nfsu2.h"
#include <limits.h>

/* A single atlas shared by up to one mesh per car zone. */
#define CAR_DECAL_ATLAS_KEY 0xf6d0ca11u
enum { CAR_DECAL_ZONES = 7, CAR_DECAL_PLACEMENTS = 56 };
typedef struct CarDecalBuild {
    N2Scene scene;
    N2Tex atlas;
    int before_meshes, before_triangles;
} CarDecalBuild;

static void car_decals_free(CarDecalBuild *build) {
    if (!build) return;
    n2_free_scene(&build->scene);
    free(build->atlas.rgb);
    free(build->atlas.alpha);
    free(build->atlas.dxt);
    memset(build, 0, sizeof *build);
}

typedef struct CarDecalWalk {
    const uint32_t *models;
    N2Scene zones[CAR_DECAL_ZONES];
} CarDecalWalk;

static int car_decals_chunk(const unsigned char *data, uint32_t tag,
                            long off, long end, void *user) {
    if (tag != 0x80134010u) return tag >> 28 == 8;
    CarDecalWalk *walk = user;
    N2Leaf header; int count = 0;
    n2_find_leaves(data, off, end, 0x00134011u, &header, &count, 1);
    uint32_t key = count && header.size >= 20 ? n2_u32(data + header.off + 16) : 0;
    for (int zone = 0; zone < CAR_DECAL_ZONES; zone++) {
        if (!key || key != walk->models[zone] || walk->zones[zone].count) continue;
        uint32_t keys[8];
        for (int i = 0; i < 8; i++) keys[i] = 0x910e6654u + (uint32_t)i;
        N2CarWalk object = {.scene = &walk->zones[zone], .keys = keys,
                            .nkeys = 8, .exact_object = 1};
        n2_car_chunk(data, tag, off, end, &object);
    }
    return 0;
}

/* Tile gutters repeat edge pixels, so linear filtering cannot sample a neighbour. */
typedef struct CarDecalTile { N2Tex tex; int x, y; } CarDecalTile;

static int car_decals_build(CarDecalBuild *out, const unsigned char *geometry, long length,
                            const unsigned char *textures_data, long textures_length,
                            const uint32_t models[CAR_DECAL_ZONES],
                            const uint32_t textures[CAR_DECAL_PLACEMENTS],
                            const uint32_t colours[CAR_DECAL_PLACEMENTS]) {
    if (!out || !models || !textures || !colours) return 0;
    CarDecalBuild result = {0};
    CarDecalWalk walk = {.models = models};
    CarDecalTile tiles[CAR_DECAL_PLACEMENTS] = {0};
    int needed[CAR_DECAL_PLACEMENTS] = {0};
    int ok = 0, width = 0, height = 0, x = 0, y = 0, row = 0;
    if (!geometry || length <= 0 || !textures_data || textures_length <= 0) {
        *out = result;
        return 1;
    }
    if (!asset_chunks_walk(geometry, 0, length, car_decals_chunk, &walk)) goto done;
    for (int z = 0; z < CAR_DECAL_ZONES; z++) {
        for (int i = 0; i < walk.zones[z].count; i++) {
            N2Mesh *m = &walk.zones[z].meshes[i];
            unsigned slot = m->texkey - 0x910e6654u;
            if (slot < 8 && textures[z * 8 + slot]) needed[z * 8 + slot] = 1;
        }
    }
    /* Keep native resolution. A bounded atlas prevents malformed inputs exhausting memory. */
    size_t area = 0;
    for (int i = 0; i < CAR_DECAL_PLACEMENTS; i++) if (needed[i]) {
        N2Tex *t = &tiles[i].tex;
        if (!n2_load_car_tex_by_key(textures_data, textures_length, textures[i], t) ||
            !t->rgb || t->w <= 0 || t->h <= 0 || t->w > 4094 || t->h > 4094) {
            free(t->rgb); free(t->alpha); free(t->dxt); *t = (N2Tex){0};
            needed[i] = 0;
            continue;
        }
        area += (size_t)(t->w + 2) * (size_t)(t->h + 2);
        if (t->w + 2 > width) width = t->w + 2;
    }
    if (!width) { ok = 1; goto done; }
    int ideal = 1;
    while ((size_t)ideal * (size_t)ideal < area && ideal < 4096) ideal *= 2;
    if (width < ideal) width = ideal;
    if (width > 4096) goto done;
    for (int i = 0; i < CAR_DECAL_PLACEMENTS; i++) if (needed[i]) {
        int w = tiles[i].tex.w + 2, h = tiles[i].tex.h + 2;
        if (x + w > width) { y += row; x = 0; row = 0; }
        if (y + h > 4096) goto done;
        tiles[i].x = x + 1; tiles[i].y = y + 1;
        x += w;
        if (h > row) row = h;
    }
    height = y + row;
    size_t pixels = (size_t)width * (size_t)height;
    result.atlas.w = width; result.atlas.h = height; result.atlas.afmt = 8;
    result.atlas.rgb = calloc(pixels, 3);
    result.atlas.alpha = calloc(pixels, 1);
    if (!result.atlas.rgb || !result.atlas.alpha) goto done;
    for (int i = 0; i < CAR_DECAL_PLACEMENTS; i++) if (needed[i]) {
        const N2Tex *t = &tiles[i].tex;
        for (int py = -1; py <= t->h; py++) for (int px = -1; px <= t->w; px++) {
            int sx = px < 0 ? 0 : px >= t->w ? t->w - 1 : px;
            int sy = py < 0 ? 0 : py >= t->h ? t->h - 1 : py;
            size_t src = (size_t)sy * (size_t)t->w + (size_t)sx;
            size_t dst = (size_t)(tiles[i].y + py) * (size_t)width + (size_t)(tiles[i].x + px);
            for (int c = 0; c < 3; c++) {
                unsigned value = t->rgb[3 * src + c];
                if (colours[i] & 0x1000000u) value = value * ((colours[i] >> (8 * c)) & 255u) / 255u;
                result.atlas.rgb[3 * dst + c] = (unsigned char)value;
            }
            result.atlas.alpha[dst] = t->alpha ? t->alpha[src] : 255;
        }
    }
    result.scene.meshes = calloc(CAR_DECAL_ZONES, sizeof *result.scene.meshes);
    if (!result.scene.meshes) goto done;
    result.scene.cap = CAR_DECAL_ZONES;
    for (int z = 0; z < CAR_DECAL_ZONES; z++) {
        N2Scene *src = &walk.zones[z];
        int nv = 0, ni = 0, normals = 1, any = 0, vcol = 0;
        for (int i = 0; i < src->count; i++) {
            N2Mesh *m = &src->meshes[i]; unsigned slot = m->texkey - 0x910e6654u;
            if (slot >= 8 || !needed[z * 8 + slot]) continue;
            if (!m->verts || !m->idx || m->nverts <= 0 || m->nidx <= 0 ||
                m->nverts > 65535 - nv || m->nidx > INT_MAX - ni) goto done;
            for (int j = 0; j < m->nidx; j++) if (m->idx[j] >= m->nverts) goto done;
            for (int j = 0; j < m->nverts; j++)
                if (!isfinite(m->verts[j * 5 + 3]) || !isfinite(m->verts[j * 5 + 4])) goto done;
            nv += m->nverts; ni += m->nidx; normals &= m->authored_normals != 0;
            vcol |= m->vcol != NULL; any = 1;
            result.before_meshes++; result.before_triangles += m->nidx / 3;
        }
        if (!any) continue;
        N2Mesh *dst = &result.scene.meshes[result.scene.count++];
        for (int i = 0; i < src->count; i++) {
            unsigned slot = src->meshes[i].texkey - 0x910e6654u;
            if (slot < 8 && needed[z * 8 + slot]) { *dst = src->meshes[i]; break; }
        }
        dst->verts = NULL; dst->idx = NULL; dst->vcol = NULL;
        dst->wall_verts = NULL; dst->wall_idx = NULL; dst->wall_nverts = dst->wall_nidx = 0;
        dst->nverts = nv; dst->nidx = ni; dst->authored_normals = (unsigned char)normals;
        dst->texkey = CAR_DECAL_ATLAS_KEY;
        dst->verts = malloc((size_t)nv * (normals ? 8u : 5u) * sizeof(float));
        dst->idx = malloc((size_t)ni * sizeof(uint16_t));
        if (vcol) dst->vcol = malloc((size_t)nv * 4);
        if (!dst->verts || !dst->idx || (vcol && !dst->vcol)) goto done;
        int vo = 0, io = 0;
        for (int i = 0; i < src->count; i++) {
            N2Mesh *m = &src->meshes[i]; unsigned slot = m->texkey - 0x910e6654u;
            if (slot >= 8 || !needed[z * 8 + slot]) continue;
            CarDecalTile *tile = &tiles[z * 8 + slot];
            memcpy(dst->verts + (size_t)vo * 5, m->verts, (size_t)m->nverts * 5 * sizeof(float));
            if (normals) memcpy(dst->verts + (size_t)nv * 5 + (size_t)vo * 3,
                                m->verts + (size_t)m->nverts * 5, (size_t)m->nverts * 3 * sizeof(float));
            if (vcol) {
                if (m->vcol) memcpy(dst->vcol + (size_t)vo * 4, m->vcol, (size_t)m->nverts * 4);
                else memset(dst->vcol + (size_t)vo * 4, 255, (size_t)m->nverts * 4);
            }
            for (int j = 0; j < m->nverts; j++) {
                float *v = dst->verts + (size_t)(vo + j) * 5;
                float u = fmaxf(0, fminf(1, v[3])), vcoord = fmaxf(0, fminf(1, v[4]));
                v[3] = (tile->x + u * tile->tex.w) / width;
                v[4] = (tile->y + vcoord * tile->tex.h) / height;
            }
            for (int j = 0; j < m->nidx; j++) dst->idx[io + j] = (uint16_t)(vo + m->idx[j]);
            vo += m->nverts; io += m->nidx;
        }
    }
    ok = 1;
done:
    for (int z = 0; z < CAR_DECAL_ZONES; z++) n2_free_scene(&walk.zones[z]);
    for (int i = 0; i < CAR_DECAL_PLACEMENTS; i++) {
        free(tiles[i].tex.rgb); free(tiles[i].tex.alpha); free(tiles[i].tex.dxt);
    }
    if (!ok) car_decals_free(&result);
    *out = result;
    return ok;
}
#endif

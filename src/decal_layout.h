#ifndef OPENUG2_DECAL_LAYOUT_H
#define OPENUG2_DECAL_LAYOUT_H

#include "career.h"
#include "nfsu2.h"

enum { DECAL_CATALOG_MAX = 64 };
typedef struct DecalLayout {
    uint32_t key, model;
    uint8_t zone, widebody, slot_mask, number;
    char name[40];
} DecalLayout;
typedef struct DecalCatalog {
    DecalLayout entries[DECAL_CATALOG_MAX];
    int count;
} DecalCatalog;

typedef struct DecalCatalogWalk {
    const CareerData *data;
    DecalCatalog *catalog;
    int overflow;
} DecalCatalogWalk;

static int decal_catalog_chunk(const unsigned char *data, uint32_t tag, long off, long end, void *user)
{
    if (tag != 0x80134010u) return tag >> 28 == 8;
    DecalCatalogWalk *walk = user;
    N2Leaf header; int count = 0;
    n2_find_leaves(data, off, end, 0x00134011u, &header, &count, 1);
    if (!count || header.size < 20) return 0;
    uint32_t model = n2_u32(data + header.off + 16);
    char name[64]; n2_car_mesh_name(data, off, end, name);
    const char *wide = strstr(name, "_WIDE");
    unsigned widebody = wide && wide[5] >= '1' && wide[5] <= '4' && wide[6] == '_'
                      ? (unsigned)(wide[5] - '0' + 1) : 0;
    uint32_t keys[8];
    for (unsigned i = 0; i < 8; i++) keys[i] = 0x910e6654u + i;
    for (int i = 0; i < walk->data->nvisual_part; i++) {
        const CdVisualPart *part = &walk->data->visual_part[i];
        if (part->slot < 37 || part->slot > 47 || !model || part->model_a[0] != model) continue;
        unsigned zone = part->slot <= 43 ? part->slot - 37u : part->slot - 44u + 3u;
        if ((part->slot >= 44) != (widebody != 0)) continue;
        N2Scene scene = {0};
        N2CarWalk car = {.scene = &scene, .keys = keys, .nkeys = 8, .exact_object = 1};
        n2_car_chunk(data, tag, off, end, &car);
        unsigned mask = 0;
        for (int j = 0; j < scene.count; j++) {
            uint32_t k = scene.meshes[j].texkey - keys[0];
            if (k < 8) mask |= 1u << k;
        }
        n2_free_scene(&scene);
        if (!mask) continue;
        int duplicate = 0;
        for (int j = 0; j < walk->catalog->count; j++)
            if (walk->catalog->entries[j].key == part->key &&
                walk->catalog->entries[j].model == model) { duplicate = 1; break; }
        if (duplicate) continue;
        if (walk->catalog->count >= DECAL_CATALOG_MAX) { walk->overflow = 1; return 0; }
        DecalLayout *entry = &walk->catalog->entries[walk->catalog->count++];
        *entry = (DecalLayout){.key = part->key, .model = model, .zone = (uint8_t)zone,
                               .widebody = (uint8_t)widebody, .slot_mask = (uint8_t)mask,
                               .number = part->variant};
        memcpy(entry->name, part->name, sizeof entry->name);
        entry->name[sizeof entry->name - 1] = 0;
    }
    return 0;
}

static const DecalLayout *decal_catalog_find(const DecalCatalog *catalog, uint32_t key,
                                              unsigned zone, unsigned widebody)
{
    if (!catalog || !key || zone >= CR_DECAL_ZONES) return NULL;
    for (int i = 0; i < catalog->count; i++) {
        const DecalLayout *entry = &catalog->entries[i];
        if (entry->key == key && entry->zone == zone && entry->widebody == widebody) return entry;
    }
    return NULL;
}

/* A failed parse leaves an empty catalog, including on truncated chunk trees. */
static int decal_catalog_parse(const CareerData *cd, const unsigned char *data, long len, DecalCatalog *out)
{
    if (!out) return 0;
    *out = (DecalCatalog){0};
    if (!cd || !data || len <= 0) return 0;
    DecalCatalog next = {0}; DecalCatalogWalk walk = {cd, &next, 0};
    if (!asset_chunks_walk(data, 0, len, decal_catalog_chunk, &walk) || walk.overflow) return 0;
    *out = next;
    return 1;
}

static int decal_catalog_load(const char *root, const char *car, const CareerData *cd, DecalCatalog *out)
{
    if (!out) return 0;
    *out = (DecalCatalog){0};
    if (!root || !car || !*car) return 0;
    for (const char *p = car; *p; p++)
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '_')) return 0;
    char path[1024];
    if (snprintf(path, sizeof path, "%s/CARS/%s/GEOMETRY.BIN", root, car) >= (int)sizeof path) return 0;
    long len = 0; unsigned char *data = n2_read_file(path, &len);
    if (!data) return 0;
    int ok = decal_catalog_parse(cd, data, len, out);
    free(data);
    return ok;
}

#endif

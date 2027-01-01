#include "race_intro.h"
#include <stdio.h>
#include <stdlib.h>
#include "nfsu2.h"
#include "nis_char.h"

/* First payload of chunk `want` whose first word is `key` (any first word when key is 0). */
static const uint8_t *chunk_find(const uint8_t *d, size_t n, int depth, uint32_t want, uint32_t key,
                                 size_t *size_out) {
    if (depth > 32) return NULL;
    for (size_t at = 0; at + 8 <= n; ) {
        uint32_t tag = race_intro_u32(d+at), size = race_intro_u32(d+at+4);
        at += 8;
        if (size > n - at) return NULL;
        if (tag == want && size >= 4 && (!key || race_intro_u32(d+at) == key)) { *size_out = size; return d+at; }
        if (tag & 0x80000000u) {
            const uint8_t *p = chunk_find(d+at, size, depth+1, want, key, size_out);
            if (p) return p;
        }
        at += size;
    }
    return NULL;
}
static uint32_t scene_hash(int number) {
    char name[16];
    uint32_t h = ~0u;
    snprintf(name, sizeof name, "IntroNis%02d", number);
    for (const char *p = name; *p; p++) h = h*33u + (unsigned char)*p;
    return h;
}

/* Match the character loader's scene-container traversal, including empty actor chunks. */
static int scene_has_actors(const uint8_t *d, size_t n, int depth) {
    for (size_t at = 0; at + 8 <= n;) {
        uint32_t tag = race_intro_u32(d+at), size = race_intro_u32(d+at+4);
        at += 8;
        if (size > n-at) return -1;
        if (tag == 0x00037040u) return 1;
        if (tag == 0x80037020u && depth < 4) {
            int found = scene_has_actors(d+at, size, depth+1);
            if (found) return found;
        }
        at += size;
    }
    return 0;
}

int race_intro_select_fallback(RaceIntro *ri, const uint8_t *common, size_t size, int event_id, int type, int cars,
                               int slot1, unsigned seed) {
    size_t n = 0;
    const uint8_t *p = common ? chunk_find(common, size, 0, 0x00037070u, 0, &n) : NULL;
    if (!ri || !p || n < 0x2bc || slot1 < 1 || slot1 > RACE_INTRO_CARS) return 0;
    uint32_t count = race_intro_u32(p+0xc), masks = race_intro_u32(p+0x14);
    if (count > 16 || 0x2bc + 20*(size_t)count > n || masks > 4096 || 0x37c + 12*(size_t)masks > n) return 0;
    /* Per-event candidate mask (table at +0x37c; the second table at +0x91c gives the same picks). */
    int mask = -1;
    for (uint32_t j = 0; j < masks; j++) {
        const uint8_t *m = p + 0x37c + 12*j;
        if ((m[0] | m[1]<<8) == event_id) mask = m[2] | m[3]<<8;
    }
    int scene[16], track[16], found = 0;
    for (uint32_t k = 0; k < count; k++) {
        const uint8_t *r = p + 0x2bc + 20*k;
        if (mask >= 0 && !((mask >> k) & 1)) continue;
        if (!(r[5] & 0x40) || cars < r[6] || cars > r[7]) continue;
        int number = 0;
        for (int i = 1; i < 60 && !number; i++) if (scene_hash(i) == race_intro_u32(r)) number = i;
        if (!number) continue;
        if (!(r[8] == type || (type == 3 && r[8] == 2 && cars <= 2 && number == 13))) continue;
        scene[found] = number; track[found] = r[0x0b + slot1]; found++;
    }
    if (!found) return 0;
    ri->scene = scene[seed % found]; ri->track = track[seed % found];
    return 1;
}

int race_intro_select_players(RaceIntro *ri, const uint8_t *common, size_t size, int event_id, int type, int cars,
                              const RaceIntroContext *ctx, unsigned seed) {
    size_t n = 0;
    const uint8_t *p = common ? chunk_find(common, size, 0, 0x00037070u, 0, &n) : NULL;
    if (!ri || !p || !ctx || n < 0x2bc || !ctx->slots || (ctx->slots >> RACE_INTRO_CARS) ||
        ctx->primary_slot < 1 || ctx->primary_slot > RACE_INTRO_CARS || ctx->views < 1 || ctx->views > 2) return 0;
    size_t mask_offset = ctx->alternate_masks ? 0x91c : 0x37c;
    uint32_t count = race_intro_u32(p), masks = race_intro_u32(p+(ctx->alternate_masks ? 0x18 : 0x14));
    if (count > 48 || 0x1c + 12*(size_t)count > n || masks > 4096 ||
        mask_offset + 12*(size_t)masks > n) return 0;
    uint64_t mask = UINT64_MAX;
    for (uint32_t j = 0; j < masks; j++) {
        const uint8_t *m = p + mask_offset + 12*j;
        if ((m[0] | m[1]<<8) == event_id) {
            mask = (uint64_t)race_intro_u32(m+4) | (uint64_t)(m[8] | m[9]<<8)<<32;
            break;
        }
    }
    int scene[48], track[48], found = 0;
    for (uint32_t k = 0; k < count; k++) {
        const uint8_t *r = p + 0x1c + 12*k;
        if (!(mask & ((uint64_t)1 << k)) || !(r[5] & 0x40) ||
            (r[5] & ctx->slots) != ctx->slots || cars < r[6] || cars > r[7]) continue;
        int number = 0;
        for (int i = 1; i < 60 && !number; i++) if (scene_hash(i) == race_intro_u32(r)) number = i;
        if (!number) continue;
        if (r[8] != type && !(type == 3 && r[8] == 2 && cars <= 2 && number == 13 && r[4] == 0) &&
            !(ctx->views == 2 && type == 1 && r[8] == 2)) continue;
        if (number == 15 && ctx->primary_slot == 2 && ctx->hydraulics_level <= 1) continue;
        if (ctx->suv_event && number != 8 && number != 12) continue;
        if (ctx->views == 2 && !((number == 12 && r[4] == 2) ||
                              (number == 13 && (r[4] == 0 || r[4] == 2)))) continue;
        scene[found] = number; track[found] = r[4]; found++;
    }
    if (!found) return 0;
    ri->scene = scene[seed % found]; ri->track = track[seed % found];
    return 1;
}

int race_intro_select(RaceIntro *ri, const uint8_t *common, size_t size, int event_id, int type, int cars,
                      int slot1, unsigned seed) {
    if (slot1 < 1 || slot1 > RACE_INTRO_CARS) return 0;
    RaceIntroContext ctx = {1u << (slot1-1), slot1, 1, 0, 0, 0};
    return race_intro_select_players(ri, common, size, event_id, type, cars, &ctx, seed);
}

int race_intro_timing(RaceIntro *ri, const uint8_t *scene, size_t size) {
    size_t n = 0;
    const uint8_t *p = ri && scene ? chunk_find(scene, size, 0, 0x00037030u, scene_hash(ri->scene), &n) : NULL;
    if (!p || n < 0x34) return 0;
    uint32_t a = race_intro_u32(p+0x28), b = race_intro_u32(p+0x2c), c = race_intro_u32(p+0x30);
    if (!c || c > b || b > a || a >= 18000) return 0;
    ri->cars = (int)race_intro_u32(p+0x24);
    ri->a = (int)a; ri->b = (int)b; ri->c = (int)c;
    return 1;
}

static int race_intro_load_selected(RaceIntro *ri, const char *dataroot) {
    char path[1024], name[16];
    long scene_len = 0, camera_len = 0;
    snprintf(name, sizeof name, "IntroNis%02d", ri->scene);
    snprintf(path, sizeof path, "%s/NIS/Scene_%s_BundleB.bun", dataroot, name);
    unsigned char *scene = n2_read_file(path, &scene_len);
    snprintf(path, sizeof path, "%s/GLOBAL/InGameRace.bun", dataroot);
    unsigned char *camera = n2_read_file(path, &camera_len);
    long events_len = 0;
    snprintf(path, sizeof path, "%s/NIS/Scene_%s_EvtTrk.txt", dataroot, name);
    unsigned char *events = n2_read_file(path, &events_len);
    int ok = scene && camera && scene_len > 0 && camera_len > 0 &&
        events && events_len > 0 &&
        race_intro_timing(ri, scene, (size_t)scene_len) &&
        nis_scene_camera_load_track(&ri->camera, name, camera, (size_t)camera_len, scene, (size_t)scene_len,
                                    ri->track);
    if (ok) {
        int actors = scene_has_actors(scene, (size_t)scene_len, 0);
        if (actors < 0) ok = 0;
        else if (actors) {
            NisSceneChars *chars = nis_scene_chars_load(scene, (size_t)scene_len);
            if (!chars) ok = 0;
            nis_scene_chars_free(chars);
        }
    }
    /* 0x43acf0 binds by grid slot. Scenes 22, 24 and 26 declare two cars
     * but also supply complete paths for the second row. */
    if (ok && (ri->cars < 1 || ri->cars > RACE_INTRO_CARS)) ok = 0;
    if (ok) {
        while (ri->npath < RACE_INTRO_CARS &&
               nis_car_path_load(&ri->path[ri->npath], scene, (size_t)scene_len, ri->npath+1))
            ri->npath++;
        if (ri->npath < ri->cars) ok = 0;
    }
    free(scene); free(camera); free(events);
    ri->ready = ok;
    return ok;
}

int race_intro_reload(RaceIntro *ri, const char *dataroot, int scene, int track) {
    if (!ri || !dataroot || scene < 1 || scene >= 60 || track < 0 || track > 9) return 0;
    memset(ri, 0, sizeof *ri);
    ri->scene = scene; ri->track = track;
    if (race_intro_load_selected(ri, dataroot)) return 1;
    memset(ri, 0, sizeof *ri);
    return 0;
}

int race_intro_load_players(RaceIntro *ri, const char *dataroot, int event_id, int type, int cars, int slot1,
                            const RaceIntroContext *ctx, int opening, unsigned seed) {
    char path[1024];
    long common_len = 0;
    if (!ri || !dataroot) return 0;
    memset(ri, 0, sizeof *ri);
    snprintf(path, sizeof path, "%s/GLOBAL/InGameCommon.bun", dataroot);
    unsigned char *common = n2_read_file(path, &common_len);
    if (!common || common_len <= 0) { free(common); return 0; }
    int ok = opening && race_intro_select_players(ri, common, (size_t)common_len, event_id, type, cars, ctx, seed) &&
        race_intro_load_selected(ri, dataroot);
    if (!ok) {
        memset(ri, 0, sizeof *ri);
        ok = race_intro_select_fallback(ri, common, (size_t)common_len, event_id, type, cars, slot1, seed) &&
            race_intro_load_selected(ri, dataroot);
    }
    free(common);
    if (!ok) memset(ri, 0, sizeof *ri);
    return ok;
}

int race_intro_load(RaceIntro *ri, const char *dataroot, int event_id, int type, int cars, int slot1,
                    unsigned seed) {
    if (slot1 < 1 || slot1 > RACE_INTRO_CARS) return 0;
    RaceIntroContext ctx = {1u << (slot1-1), slot1, 1, 0, 0, 0};
    return race_intro_load_players(ri, dataroot, event_id, type, cars, slot1, &ctx, 1, seed);
}

void race_intro_start(RaceIntro *ri, int restart) {
    if (!ri->ready) { ri->c = 0; ri->b = RACE_INTRO_FALLBACK_B; }
    ri->tick = restart ? 2*ri->c : 0;
    ri->running = 1;
}
void race_intro_skip(RaceIntro *ri) {
    if (ri->running && ri->tick < 2*ri->c) ri->tick = 2*ri->c;
}
int race_intro_step(RaceIntro *ri) {
    if (!ri->running) return RACE_INTRO_DONE;
    ri->tick++;
    if (ri->tick < 2*ri->c) return RACE_INTRO_CINEMATIC;
    if (ri->tick < 2*ri->b) return RACE_INTRO_COUNTDOWN;
    ri->running = 0;
    return RACE_INTRO_GO;
}
int race_intro_cinematic(const RaceIntro *ri) { return ri->ready && ri->running && ri->tick < 2*ri->c; }

int race_intro_tail_tick(const RaceIntro *ri, int tick, float speed_mps,
                         float dt, float *travel) {
    if (tick < 0 || tick > 2*ri->a) return -1;
    if (speed_mps >= 0.0f && speed_mps <= 1000.0f) *travel += dt * speed_mps;
    return *travel > 40.0f ? -1 : tick;
}

int race_intro_car_pose(const RaceIntro *ri, int car, float pos[3], float *heading) {
    if (car < 0 || car >= ri->npath) return 0;
    float local[3], yaw, c = cosf(ri->anchor.yaw), s = sinf(ri->anchor.yaw);
    nis_car_path_sample(&ri->path[car], ri->tick, local, &yaw);
    pos[0] = ri->anchor.pos[0] + c*local[0] - s*local[1];
    pos[1] = ri->anchor.pos[1] + s*local[0] + c*local[1];
    pos[2] = ri->anchor.pos[2];
    *heading = ri->anchor.yaw + yaw;
    return 1;
}

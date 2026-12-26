/* Event marker selection and GLOBALB particle templates. */
#ifndef OPENUG2_EVENT_MARKERS_H
#define OPENUG2_EVENT_MARKERS_H
#include "shop_markers.h"
#include "race.h"

enum { EVENT_CIRCUIT, EVENT_DRAG, EVENT_STREET, EVENT_DRIFT, EVENT_SPRINT, EVENT_URL, EVENT_SUV, EVENT_FAMILIES };

static inline int event_family(int suv, int category, int kind) {
    if (suv == 1) return EVENT_SUV;
    if (category == 2) return EVENT_URL;
    switch (kind) {
    case N2_RACE_CIRCUIT: return EVENT_CIRCUIT;
    case N2_RACE_DRAG: return EVENT_DRAG;
    case N2_RACE_STREETX: return EVENT_STREET;
    case N2_RACE_DRIFT: return EVENT_DRIFT;
    case N2_RACE_SPRINT: return EVENT_SPRINT;
    case N2_RACE_URL: return EVENT_URL;
    default: return -1;
    }
}

typedef struct { int index; float distance2, pos[3]; } EventChoice;
static inline void event_choices_init(EventChoice *c) {
    for (int i = 0; i < EVENT_FAMILIES; i++) { c[i].index = -1; c[i].distance2 = 200.0f * 200.0f; }
}
static inline void event_choose(EventChoice *c, int family, int index, float x, float y, const float car[3]) {
    if (family < 0 || family >= EVENT_FAMILIES) return;
    float dx = x - car[0], dy = y - car[1], d = dx * dx + dy * dy;
    if (d < c[family].distance2) { c[family].index = index; c[family].distance2 = d; c[family].pos[0] = x; c[family].pos[1] = y; }
}
static inline int event_effect_of(const char *name, int *part) {
    static const char *const family[EVENT_FAMILIES] = { "Circuit", "Drag", "Street", "Drift", "Sprint", "URL", "SUV" };
    static const char *const parts[] = { "IconA", "RingA", "SmokeA", "SmokeB" };
    const char prefix[] = "XEE_Event_";
    if (strncmp(name, prefix, sizeof prefix - 1)) return -1;
    name += sizeof prefix - 1;
    for (int i = 0; i < EVENT_FAMILIES; i++) {
        size_t n = strlen(family[i]);
        if (strncmp(name, family[i], n) || name[n] != '_') continue;
        for (int p = 0; p < SHOP_FX_PARTS; p++) {
            size_t k = strlen(parts[p]);
            if (!strncmp(name + n + 1, parts[p], k) && name[n + 1 + k] == '_') { *part = p; return i; }
        }
    }
    return -1;
}
static inline void event_defs_walk(ShopMarkers *m, const unsigned char *d, long p, long end) {
    while (p + 8 <= end) {
        uint32_t tag = shop_u32(d + p), size = shop_u32(d + p + 4);
        long b = p + 8, n = 0;
        if ((long)size > end - b) return;
        long e = b + size; const unsigned char *r;
        if (tag & 0x80000000u) event_defs_walk(m, d, b, e);
        else if (tag == 0x35021u && (r = shop_records(d, b, e, 4, SHOP_DEF_BYTES, &n))) {
            for (long i = 0; i < n && m->ndef < SHOP_MAX_DEFS; i++, r += SHOP_DEF_BYTES) {
                char name[64]; int part = 0;
                shop_text(r + 0x180, 0x40, name, sizeof name);
                int kind = event_effect_of(name, &part);
                m->ndef += shop_fx_def_read_kind(r, m, &m->def[m->ndef], kind, part);
            }
        }
        p = e;
    }
}
static inline int event_markers_read(ShopMarkers *m, const unsigned char *data, long len) {
    memset(m, 0, sizeof *m);
    if (!data) return 0;
    event_defs_walk(m, data, 0, len);
    shop_markers_walk(m, data, 0, len, 2);
    return m->nplacement;
}
#endif

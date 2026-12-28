/* Original world-tip particle definitions and templates. */
#ifndef OPENUG2_WORLD_TIP_ASSETS_H
#define OPENUG2_WORLD_TIP_ASSETS_H
#include "shop_markers.h"
static inline void world_tip_defs_walk(ShopMarkers *m, const unsigned char *d, long p, long end) {
    while (p + 8 <= end) {
        uint32_t tag = shop_u32(d + p), size = shop_u32(d + p + 4);
        long b = p + 8, n = 0;
        if ((long)size > end - b) return;
        long e = b + size; const unsigned char *r;
        if (tag & 0x80000000u) world_tip_defs_walk(m, d, b, e);
        else if (tag == 0x35021u && (r = shop_records(d, b, e, 4, SHOP_DEF_BYTES, &n))) {
            for (long i = 0; i < n && m->ndef < SHOP_MAX_DEFS; i++, r += SHOP_DEF_BYTES) {
                char name[64]; int part = -1;
                shop_text(r + 0x180, 0x40, name, sizeof name);
                if (!strcmp(name, "XEE_Game_Tip_IconA_01")) part = SHOP_FX_ICON;
                else if (!strcmp(name, "XEE_Game_Tip_RingA_01")) part = SHOP_FX_RING;
                m->ndef += shop_fx_def_read_kind(r, m, &m->def[m->ndef], part < 0 ? -1 : 0, part);
            }
        }
        p = e;
    }
}
static inline int world_tip_markers_read(ShopMarkers *m, const unsigned char *data, long len) {
    memset(m, 0, sizeof *m);
    if (!data || len <= 0) return 0;
    world_tip_defs_walk(m, data, 0, len);
    shop_markers_walk(m, data, 0, len, 2);
    return m->nplacement;
}
#endif

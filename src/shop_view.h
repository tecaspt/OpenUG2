/* Part preview views of the shops and the garage: which retail preset a menu
 * slot takes, where the presets are in the user's own speed2.exe, and our own
 * views for installs whose presets cannot be read.
 *
 * Ported from the shop preview cameras of upstream OpenUG2 (src/shop_cam.h at
 * 195410bb and 05eb4ccc, PROVENANCE SHOP-12): the slot-to-preset mapping, the
 * whole car on a category carousel and the preset once a category is open.
 * Differences, all from the retail code:
 *  - upstream carries the presets as literals; here they are read at run time.
 *  - upstream's XRot is the eye's own x and its XEye the target's x. The mover
 *    takes both points separately (0x451200), in room coordinates.
 *  - upstream picks SUV rows by car name; retail by the car class byte.
 *  - vinyls use their own rows by design group (0x4a5551-0x4a559a).
 *
 * The room and the camera's side of it stay fixed and the car turns: yaw 270
 * shows its front, 90 its rear, 0 its right side and 180 its left. */
#ifndef OPENUG2_SHOP_VIEW_H
#define OPENUG2_SHOP_VIEW_H
#include "car_config.h"
#include "career.h"
#include "garage.h"
#include "pe_image.h"
#include <math.h>

typedef struct { float yaw, steer, fov, target[3], eye[3]; } ShopView;

/* 0x7f4608: 49 rows of 60 bytes for each car class, then the Hummer engine
 * row 0x7f5d00, 7 vinyl rows for each class at 0x7f5d40 and the two whole-car
 * records of 48 bytes at 0x7f6088. */
enum { SHOP_VIEW_ROWS = 49, SHOP_VIEW_VINYLS = 7, SHOP_VIEW_ROW = 60, SHOP_VIEW_WHOLE = 48,
       SHOP_VIEW_BYTES = 0x1ae0 };
#define SHOP_VIEW_VA 0x7f4608u

typedef struct {
    int ready;
    uint32_t slot[2][SHOP_VIEW_ROWS];
    ShopView part[2][SHOP_VIEW_ROWS], hummer_engine, vinyl[2][SHOP_VIEW_VINYLS], whole[2];
} ShopViews;

/* Retail slot of a menu slot, 0 for none. The garage's own slots stand for the
 * retail slots of the same parts; the rest are retail slots already. Retail has
 * no row for spinners (31) or for the paint of the spinner, roof scoop, mirrors
 * and trunk (72, 74-76); they take the row of the part itself. */
static inline int shop_view_slot(int slot) {
    static const unsigned char part[GARAGE_SLOTS + 1] = {
        [N2_PART_FRONT] = 1, [N2_PART_REAR] = 2, [N2_PART_SKIRT] = 11, [N2_PART_HOOD] = 9,
        [N2_PART_HEADLIGHT] = 14, [N2_PART_TAILLIGHT] = 15, [N2_PART_ENGINE] = 13,
        [N2_PART_AUDIO] = 34, [N2_PART_SPOILER] = 12, [N2_PART_EXHAUST] = 16, [N2_PART_SCOOP] = 7,
        [GARAGE_KIT] = 6, [GARAGE_RIM] = 29
    };
    if (slot >= CR_VIS_LEGACY) {
        slot -= CR_VIS_LEGACY;
        return slot < (int)(sizeof part) ? part[slot] : 0;
    }
    if (slot >= 34 && slot <= 46) return 34;                  /* 0x4a5540 */
    if (slot >= 97 && slot <= 152) return 52 + (slot - 97) / 8; /* 0x50e5a0 */
    switch (slot) {
    case 31: case 74: return 29;
    case 72: return 34;
    case 75: return 7;
    case 76: return 32;
    }
    return slot > 0 && slot < CD_VISUAL_SLOTS ? slot : 0;
}

/* Row of the vinyl table for a design category, -1 for the common vinyl row. */
static inline int shop_view_vinyl(int category) {
    static const int row[SHOP_VIEW_VINYLS] = {
        CR_VINYL_CAT_HOODS, CR_VINYL_CAT_MANUFACTURER, CR_VINYL_CAT_BODY, CR_VINYL_CAT_UNIQUE,
        CR_VINYL_CAT_TOP, CR_VINYL_CAT_ARTFACTORY, CR_VINYL_CAT_CONTEST
    };
    for (int i = 0; i < SHOP_VIEW_VINYLS; i++) if (row[i] == category) return i;
    return -1;
}

static inline int shop_view_read(const unsigned char *p, ShopView *v) {
    v->yaw = pe_f32(p); v->steer = pe_f32(p + 4); v->fov = pe_f32(p + 8);
    for (int i = 0; i < 3; i++) {
        v->target[i] = pe_f32(p + 12 + 4*i);
        v->eye[i] = pe_f32(p + 24 + 4*i);
        if (!(fabsf(v->target[i]) < 20.0f) || !(fabsf(v->eye[i]) < 20.0f)) return 0;
    }
    return v->yaw >= 0 && v->yaw < 360.0f && fabsf(v->steer) <= 45.0f &&
           v->fov >= 5.0f && v->fov <= 60.0f && v->target[1] - v->eye[1] > 1.0f;
}

/* The preset bytes, or 0 when they are protected or from another version. */
static inline int shop_view_parse(const unsigned char *p, ShopViews *out) {
    ShopViews v = {0};
    for (int c = 0; c < 2; c++) {
        for (int i = 0; i < SHOP_VIEW_ROWS; i++) {
            const unsigned char *row = p + (c * SHOP_VIEW_ROWS + i) * SHOP_VIEW_ROW;
            v.slot[c][i] = pe_u32(row + 8);
            /* both classes list the same slots in the same order */
            if (pe_u32(row) > 1 || (c && v.slot[1][i] != v.slot[0][i]) ||
                !shop_view_read(row + 12, &v.part[c][i])) return 0;
        }
        for (int i = 0; i < SHOP_VIEW_VINYLS; i++)
            if (!shop_view_read(p + 0x1738 + (c * SHOP_VIEW_VINYLS + i) * SHOP_VIEW_ROW + 12, &v.vinyl[c][i])) return 0;
        if (!shop_view_read(p + 0x1a80 + c * SHOP_VIEW_WHOLE + 4, &v.whole[c])) return 0;
    }
    if (!shop_view_read(p + 0x16f8 + 12, &v.hummer_engine)) return 0;
    v.ready = 1;
    *out = v;
    return 1;
}

/* From the executable image, else from the optional side file with the same bytes. */
static inline int shop_view_load(const unsigned char *exe, size_t n, const unsigned char *side,
                                 size_t side_n, ShopViews *out) {
    const unsigned char *p = exe ? pe_at(exe, n, SHOP_VIEW_VA, SHOP_VIEW_BYTES) : NULL;
    memset(out, 0, sizeof *out);
    return (p && shop_view_parse(p, out)) ||
           (side && side_n == SHOP_VIEW_BYTES && shop_view_parse(side, out));
}

/* Lookup 0x4a5510. NULL when the slot has no preset. */
static inline const ShopView *shop_view_find(const ShopViews *v, int slot, int suv, int hummer, int vinyl) {
    if (!v->ready || slot <= 0) return NULL;
    suv = suv != 0;
    if (suv && hummer && (slot == 13 || slot == 68 || slot == 155)) return &v->hummer_engine;
    if (slot >= 64 && slot <= 67) {
        if (vinyl >= 0 && vinyl < SHOP_VIEW_VINYLS) return &v->vinyl[suv][vinyl];
        slot = 64;
    }
    for (int i = 0; i < SHOP_VIEW_ROWS; i++)
        if (v->slot[suv][i] == (uint32_t)slot) return &v->part[suv][i];
    return NULL;
}

/* The part of the screen the shop menus leave free, in clip space: the top bar
 * ends at 151 of the menu's 480 lines and the buttons start at 430. The menu
 * fills the height at every aspect, and so does the showroom lens. The width is
 * that of a 4:3 screen, the narrowest; a wider one shows more at the sides. */
#define SHOP_VIEW_FREE_TOP .37f
#define SHOP_VIEW_FREE_BOTTOM (-.79f)

/* Clip-space bounds (min x, max x, min y, max y) at 4:3 of a body-space box on
 * a car parked at `centre`, body origin `z` high. The lens is fe_showroom_draw's. */
static inline void shop_view_bounds(const ShopView *v, const float box[6], const float centre[2],
                                    float z, float out[4]) {
    const float a = v->yaw * (3.14159265358979323846f / 180.0f), c = cosf(a), s = sinf(a);
    const float fx = v->target[0] - v->eye[0], fy = v->target[1] - v->eye[1], fz = v->target[2] - v->eye[2];
    const float flat = hypotf(fx, fy), length = hypotf(flat, fz);
    const float sx = 1.0f / tanf(atanf(1.0f / 3.1534307f) * v->fov / 32.0f);
    const float sy = 1.0f / tanf(atanf(1.0f / 3.8433506f) * v->fov / 32.0f);
    out[0] = out[2] = 1e9f;
    out[1] = out[3] = -1e9f;
    for (int i = 0; i < 8; i++) {
        const float bx = box[(i & 1) ? 3 : 0], by = box[(i & 2) ? 4 : 1], bz = box[(i & 4) ? 5 : 2];
        const float x = centre[0] + c * bx - s * by - v->eye[0];
        const float y = centre[1] + s * bx + c * by - v->eye[1], h = z + bz - v->eye[2];
        const float along = (x * fx + y * fy) / flat;
        const float depth = fmaxf(.3f, (along * flat + h * fz) / length);
        const float right = (x * fy - y * fx) / flat / depth * sx;
        const float up = (h * flat - along * fz) / length / depth * sy;
        out[0] = fminf(out[0], right); out[1] = fmaxf(out[1], right);
        out[2] = fminf(out[2], up);    out[3] = fmaxf(out[3], up);
    }
}

/* Our own views for installs whose presets cannot be read. None of the numbers
 * is retail's. A slot takes one of eleven sides of the car and one of four sizes,
 * a multiple of the size the car has in the whole-car view. */
enum { SHOP_FRONT, SHOP_FRONT_ABOVE, SHOP_QUARTER, SHOP_QUARTER_ABOVE, SHOP_REAR, SHOP_REAR_ABOVE,
       SHOP_REAR_QUARTER, SHOP_WHEELS, SHOP_RIGHT, SHOP_LEFT_REAR, SHOP_LEFT_FRONT };
static inline int shop_view_side(int slot, int vinyl, float *size) {
    *size = 1.0f;
    switch (slot) {
    case 1: *size = 1.25f; return SHOP_FRONT;                    /* front bumper */
    case 14: case 93: case 159: case 160: return SHOP_FRONT;     /* headlights, doors */
    case 9: case 94: return SHOP_FRONT_ABOVE;                    /* hood */
    case 13: case 68: case 155: case 32: case 52:                /* engine, mirrors, hood decal */
        *size = 1.5f; return SHOP_FRONT_ABOVE;
    case 53: *size = 2.0f; return SHOP_FRONT_ABOVE;              /* windshield decal */
    case 11: *size = 1.25f; return SHOP_QUARTER;                 /* skirts */
    case 27: case 70: case 56: case 58: *size = 2.0f; return SHOP_QUARTER;   /* brakes, right decals */
    case 6: case 63: return SHOP_QUARTER_ABOVE;                  /* wide body, paint */
    case 7: *size = 2.0f; return SHOP_QUARTER_ABOVE;             /* roof scoop */
    case 2: return SHOP_REAR;                                    /* rear bumper */
    case 157: *size = 1.5f; return SHOP_REAR_ABOVE;              /* trunk neon */
    case 34: case 54: case 96: *size = 2.0f; return SHOP_REAR_ABOVE;         /* trunk, rear window */
    case 12: case 15: case 16: case 69: case 71: return SHOP_REAR_QUARTER;   /* spoiler, taillights, exhaust */
    case 29: case 73: *size = 1.25f; return SHOP_WHEELS;         /* rims */
    case 153: return SHOP_WHEELS;                                /* window tint */
    case 55: *size = 2.0f; return SHOP_LEFT_REAR;                /* left door decal */
    case 57: *size = 2.0f; return SHOP_LEFT_FRONT;               /* left quarter decal */
    case 95: return SHOP_RIGHT;
    case 64: case 65: case 66: case 67:                          /* vinyls, by shop_view_vinyl */
        if (vinyl == 0) { *size = 1.5f; return SHOP_FRONT_ABOVE; }
        return vinyl == 2 ? SHOP_LEFT_FRONT : vinyl < 0 || vinyl == 4 ? SHOP_RIGHT : SHOP_QUARTER_ABOVE;
    }
    return SHOP_QUARTER;
}

/* Frames `slot` on a car with body bounds `car` (min xyz, max xyz; x forward,
 * y left). The car turns to the slot's side and the lens and aim put it in the
 * middle of the free area. At the two smaller sizes all of the car stays in that
 * area; at the larger ones the part does, whose bounds are `part` (NULL for
 * none), and the view centres between it and the car. `open` is the part with
 * its panel swung open, NULL when it stays shut. A lid that ends more than half
 * a metre behind the car is a roof over the trunk, and all of it must fit too.
 * Any other rises over the opening, and its top may go behind the menu bar.
 *
 * The view into the trunk follows the lid: a third of its tilt from upright. A
 * flat boot lid is seen from above. An upright tailgate swings out level over
 * the opening, and from above it would hide the trunk. */
static inline ShopView shop_view_fit(const ShopView *whole, int slot, int vinyl, const float *part, const float *open,
                                     const float car[6], const float centre[2], float z) {
    static const struct { float yaw, above, steer; } side[] = {
        [SHOP_FRONT] = {255, 3, 20},          [SHOP_FRONT_ABOVE] = {255, 12, 20},
        [SHOP_QUARTER] = {310, 3, 25},        [SHOP_QUARTER_ABOVE] = {310, 12, 25},
        [SHOP_REAR] = {75, 3, 20},            [SHOP_REAR_ABOVE] = {80, 22, 0},
        [SHOP_REAR_QUARTER] = {110, 3, 20},   [SHOP_WHEELS] = {40, 5, -25},
        [SHOP_RIGHT] = {0, 3, 20},
        [SHOP_LEFT_REAR] = {150, 3, -20},     [SHOP_LEFT_FRONT] = {210, 3, 20}
    };
    const float middle = .5f * (SHOP_VIEW_FREE_TOP + SHOP_VIEW_FREE_BOTTOM);
    const float room[2] = {1.9f, .98f * (SHOP_VIEW_FREE_TOP - SHOP_VIEW_FREE_BOTTOM)};
    float size, b[4];
    const int at = shop_view_side(slot, vinyl, &size);
    ShopView v = *whole;
    shop_view_bounds(whole, car, centre, z, b);
    const float want = size * sqrtf((b[1] - b[0]) * (b[3] - b[2]));
    const int close = part && size >= 1.5f;
    float above = side[at].above * (3.14159265358979323846f / 180.0f);
    if (part && at == SHOP_REAR_ABOVE) above = atan2f(part[3] - part[0], part[5] - part[2]) / 3.0f;
    if (open && open[0] < car[0] - .5f) part = open;
    v.yaw = side[at].yaw;
    v.steer = side[at].steer;
    v.target[0] = centre[0];
    v.target[1] = centre[1];
    v.target[2] = z + .5f * (car[2] + car[5]);
    v.eye[2] = v.target[2] + (v.target[1] - v.eye[1]) * tanf(above);
    for (int i = 0; i < 16; i++) {
        shop_view_bounds(&v, car, centre, z, b);
        float grow = want / sqrtf((b[1] - b[0]) * (b[3] - b[2]));
        float dx = .5f * (b[0] + b[1]), dy = .5f * (b[2] + b[3]);
        if (close) {
            /* half way between the part and the car, as far as the part allows */
            shop_view_bounds(&v, part, centre, z, b);
            const float x = .5f * (b[0] + b[1]), y = .5f * (b[2] + b[3]);
            const float play[2] = {fmaxf(0, .5f * (room[0] - b[1] + b[0])), fmaxf(0, .5f * (room[1] - b[3] + b[2]))};
            dx = x + fmaxf(-play[0], fminf(play[0], .5f * (dx - x)));
            dy = y + fmaxf(-play[1], fminf(play[1], .5f * (dy - y)));
        }
        grow = fminf(grow, fminf(room[0] / (b[1] - b[0]), room[1] / (b[3] - b[2])));
        const float distance = hypotf(v.target[1] - v.eye[1], v.target[2] - v.eye[2]);
        v.target[0] += dx * distance * tanf(atanf(1.0f / 3.1534307f) * v.fov / 32.0f);
        v.target[2] += (dy - middle) * distance * tanf(atanf(1.0f / 3.8433506f) * v.fov / 32.0f);
        v.fov = fmaxf(8.0f, fminf(45.0f, v.fov / grow));
    }
    return v;
}
#endif

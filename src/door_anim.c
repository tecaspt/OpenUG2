#include "door_anim.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t r32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t r16(const unsigned char *p) { return (uint16_t)(p[0] | p[1] << 8); }
static float rf(const unsigned char *p) { uint32_t u = r32(p); float f; memcpy(&f, &u, 4); return f; }

/* One relocated bank: a .data copy plus the bank symbol's offset. .rel.data entries are R_MIPS_32 (type 2):
 * *P = S + A, S = the symbol's value when it is defined in .data (else 0); results are .data offsets. */
typedef struct { unsigned char *data; size_t size; uint32_t bank; } Bank;

static int in(const Bank *b, size_t off, size_t len) { return off <= b->size && len <= b->size - off; }

static int open_bank(const unsigned char *p, size_t n, Bank *b) {
    size_t e = 0;
    if (n >= 4 && !memcmp(p, "\x7f" "ELF", 4)) e = 0;
    else if (n >= 12 && !memcmp(p + 8, "\x7f" "ELF", 4)) e = 8;     /* 8 bytes of 0x11 filler */
    else return 0;
    const unsigned char *h = p + e; size_t hn = n - e;
    if (hn < 0x34) return 0;
    uint32_t shoff = r32(h + 0x20); uint16_t shnum = r16(h + 0x30), shstrndx = r16(h + 0x32);
    if (shnum == 0 || shnum > 64 || shstrndx >= shnum || shoff > hn || (size_t)shnum * 40 > hn - shoff) return 0;
    const unsigned char *sh = h + shoff;
    uint32_t stro = r32(sh + shstrndx * 40 + 16), strsz = r32(sh + shstrndx * 40 + 20);
    if (stro > hn || strsz > hn - stro) return 0;
    int data = -1, symtab = -1, strtab = -1, rel = -1;
    for (int i = 0; i < shnum; i++) {
        uint32_t nm = r32(sh + i * 40);
        if (nm >= strsz) continue;
        const char *s = (const char *)h + stro + nm;
        size_t room = strsz - nm;
        if (!memchr(s, 0, room)) continue;
        if (!strcmp(s, ".rel.data")) rel = i;
        else if (!strcmp(s, ".data")) data = i; else if (!strcmp(s, ".symtab")) symtab = i; else if (!strcmp(s, ".strtab")) strtab = i;
    }
    if (data < 0 || symtab < 0 || strtab < 0) return 0;
    uint32_t doff = r32(sh + data * 40 + 16), dsz = r32(sh + data * 40 + 20);
    uint32_t so = r32(sh + symtab * 40 + 16), ssz = r32(sh + symtab * 40 + 20);
    uint32_t to = r32(sh + strtab * 40 + 16), tsz = r32(sh + strtab * 40 + 20);
    if (doff > hn || dsz > hn - doff || so > hn || ssz > hn - so || to > hn || tsz > hn - to) return 0;
    unsigned char *copy = malloc(dsz ? dsz : 1);
    if (!copy) return 0;
    memcpy(copy, h + doff, dsz);
    if (rel >= 0) {
        uint32_t ro = r32(sh + rel * 40 + 16), rsz = r32(sh + rel * 40 + 20);
        if (ro > hn || rsz > hn - ro) { free(copy); return 0; }
        for (size_t i = 0; i < rsz / 8 * 8; i += 8) {
            uint32_t off = r32(h + ro + i), info = r32(h + ro + i + 4), si = info >> 8, S = 0;
            if ((info & 0xff) != 2 || off > dsz || dsz - off < 4) { free(copy); return 0; }
            if ((size_t)si * 16 + 16 <= ssz && r16(h + so + si * 16 + 14) == (uint16_t)data) S = r32(h + so + si * 16 + 4);
            uint32_t v = r32(copy + off) + S;
            copy[off] = (unsigned char)v; copy[off + 1] = (unsigned char)(v >> 8);
            copy[off + 2] = (unsigned char)(v >> 16); copy[off + 3] = (unsigned char)(v >> 24);
        }
    }
    for (size_t i = 0; i < ssz / 16 * 16; i += 16) {
        uint32_t nm = r32(h + so + i), val = r32(h + so + i + 4);
        if (nm >= tsz) continue;
        const char *s = (const char *)h + to + nm;
        if (!memchr(s, 0, tsz - nm)) continue;
        if (!strncmp(s, "__AnimationBank:::", 18)) {
            b->data = copy; b->size = dsz; b->bank = val;
            if (in(b, val, 0x18)) return 1;
            break;
        }
    }
    free(copy);
    return 0;
}

/* Finds the anim named `name`; returns its .data offset or UINT32_MAX. */
static uint32_t find_anim(const Bank *b, const char *name) {
    uint32_t cnt = r32(b->data + b->bank + 4), arr = r32(b->data + b->bank + 0x10), nms = r32(b->data + b->bank + 0x14);
    if (cnt > 4096 || !in(b, arr, (size_t)cnt * 4) || !in(b, nms, (size_t)cnt * 4)) return UINT32_MAX;
    for (uint32_t k = 0; k < cnt; k++) {
        uint32_t np = r32(b->data + nms + 4 * k);
        if (np >= b->size) continue;
        const char *s = (const char *)b->data + np;
        size_t len = strlen(name);
        if (b->size - np > len && !memcmp(s, name, len) && s[len] == 0) return r32(b->data + arr + 4 * k);
    }
    return UINT32_MAX;
}

/* Decodes a delta channel (or a type 0x0f compound with one child) into keys[k][0..ncomp). */
static int decode(const Bank *b, uint32_t ap, float keys[DOOR_ANIM_KEYS][4]) {
    if (!in(b, ap, 0x10)) return 0;
    if (r16(b->data + ap) == 0x0f) {                      /* compound: u16 nchild at +8, child at +0xc */
        if (r16(b->data + ap + 8) != 1) return 0;
        ap = r32(b->data + ap + 0xc);                      /* the single child's offset */
        if (!in(b, ap, 0x10)) return 0;
    }
    if (r16(b->data + ap) != 0x0b) return 0;
    size_t qp = r32(b->data + ap + 4); int n = r16(b->data + ap + 8);
    if (n != DOOR_ANIM_KEYS || !in(b, qp, 4)) return 0;
    int nc = r16(b->data + qp), bits = b->data[qp + 2];
    if (nc != 4 || (bits != 16 && bits != 8 && bits != 4) || !in(b, qp + 4, (size_t)nc * 12)) return 0;
    size_t row = bits == 16 ? (size_t)nc * 2 : bits == 8 ? (size_t)nc : (size_t)(nc + 1) / 2;
    size_t kb = qp + 4 + (size_t)nc * 12;
    if (!in(b, kb, row * (size_t)(n - 1))) return 0;
    for (int c = 0; c < nc; c++) {
        keys[0][c] = rf(b->data + qp + 4 + c * 12 + 8);
        if (!isfinite(keys[0][c])) return 0;
    }
    for (int k = 0; k + 1 < n; k++) {
        const unsigned char *r = b->data + kb + row * (size_t)k;
        for (int c = 0; c < nc; c++) {
            unsigned code = bits == 16 ? r16(r + 2 * c) : bits == 8 ? r[c] : (unsigned)(r[c >> 1] >> (4 * (c & 1))) & 15u;
            float dmin = rf(b->data + qp + 4 + c * 12), dscale = rf(b->data + qp + 4 + c * 12 + 4);
            float v = keys[k][c] + dmin + dscale * (float)code;
            if (!isfinite(v)) return 0;
            keys[k + 1][c] = v;
        }
    }
    return 1;
}

/* Type 0x15 has two active components (Y/Z) and one bind component (X).
 * Each eight-key block starts with fresh anchors. See M9-NIS section 8. */
static int decode_translation(const Bank *b, uint32_t ap, float keys[DOOR_ANIM_KEYS][3]) {
    if (!in(b, ap, 16) || r16(b->data + ap) != 0x0f || r16(b->data + ap + 8) != 1)
        return 0;
    ap = r32(b->data + ap + 12);
    if (!in(b, ap, 20) || r16(b->data + ap) != 0x15 ||
        r16(b->data + ap + 12) != DOOR_ANIM_KEYS ||
        r16(b->data + ap + 14) != 2 || r16(b->data + ap + 16) != 0x0103)
        return 0;
    const size_t quant = (size_t)ap + 20;
    const size_t blocks = quant + 24;
    if (!in(b, quant, 24) || !in(b, blocks, 11 * 18 + 8)) return 0;

    for (int c = 0; c < 2; c++) {
        const unsigned char *q = b->data + quant + c * 12;
        float base = rf(q), range = rf(q + 4);
        float bias = range * (2.0f * r16(q + 8) / 65535.0f - 1.0f);
        float step = 2.0f * range * r16(q + 10) / (65535.0f * 255.0f);
        for (int k = 0; k < DOOR_ANIM_KEYS; k += 8) {
            const unsigned char *block = b->data + blocks + k / 8 * 18;
            float v = base + range * r16(block + c * 2) / 65535.0f;   /* 0x6e7967-0x6e798c */
            for (int j = 0; j < 8 && k + j < DOOR_ANIM_KEYS; j++) {
                if (j) v += bias + step * block[4 + (j - 1) * 2 + c];
                if (!isfinite(v)) return 0;
                keys[k + j][c + 1] = v;
            }
        }
    }
    return 1;
}

static const uint32_t models[DOOR_ANIM_PANELS] = {
    0x10246183, 0x142ef2a4, 0x183983c5, 0x1c4414e6
};

static int read_matrix(const unsigned char *p, float m[16]) {
    for (int i = 0; i < 16; i++) {
        m[i] = rf(p + i * 4);
        if (!isfinite(m[i])) return 0;
    }
    return 1;
}

static void compose(const float a[16], const float b[16], float out[16]) {
    for (int col = 0; col < 4; col++) {
        for (int row = 0; row < 4; row++) {
            out[col * 4 + row] = a[row] * b[col * 4] + a[4 + row] * b[col * 4 + 1]
                               + a[8 + row] * b[col * 4 + 2] + a[12 + row] * b[col * 4 + 3];
        }
    }
}

static int inverse_affine(const float a[16],float out[16]) {
    for(int i=0;i<16;i++)if(!isfinite(a[i]))return 0;
    if(a[3]!=0 || a[7]!=0 || a[11]!=0 || a[15]!=1)return 0;
    double A=a[0],B=a[4],C=a[8],D=a[1],E=a[5],F=a[9],G=a[2],H=a[6],I=a[10];
    double det=A*(E*I-F*H)-B*(D*I-F*G)+C*(D*H-E*G);
    if(!isfinite(det) || det==0)return 0;
    double v[9]={(E*I-F*H)/det,(F*G-D*I)/det,(D*H-E*G)/det,
                 (C*H-B*I)/det,(A*I-C*G)/det,(B*G-A*H)/det,
                 (B*F-C*E)/det,(C*D-A*F)/det,(A*E-B*D)/det};
    float tmp[16]={0};tmp[15]=1;
    for(int col=0;col<3;col++)for(int row=0;row<3;row++) {
        tmp[col*4+row]=(float)v[col*3+row];if(!isfinite(tmp[col*4+row]))return 0;
    }
    for(int row=0;row<3;row++) {
        tmp[12+row]=(float)(-((double)tmp[row]*a[12]+(double)tmp[4+row]*a[13]+(double)tmp[8+row]*a[14]));
        if(!isfinite(tmp[12+row]))return 0;
    }
    memcpy(out,tmp,sizeof tmp);return 1;
}

/* The shop message names a zone. Several shops use the same clip, each
 * with its own placement. Keep roots and tracks, never pointers to the BUN. */
static int load_group(DoorAnim *d,const unsigned char *l4ra,size_t size,
                      DoorAnimZone *zones,int capacity,uint32_t only) {
    const uint32_t group=0xb8a18038, opening=0xffcc6a4b;
    const unsigned char *root=NULL;
    int count=0;
    const unsigned char *nodes[DOOR_ANIM_PANELS] = {0};
    unsigned banks = 0;
    int group_found = 0;
    if (!d) return 0;
    d->loaded = 0;
    memset(d->root,0,sizeof d->root);
    if (!l4ra || !zones || capacity<1) return 0;

    for (size_t at=0; at<size;) {
        if(size-at<8)return 0;
        uint32_t tag = r32(l4ra + at), len = r32(l4ra + at + 4);
        at += 8;
        if (len > size - at) return 0;
        const unsigned char *p = l4ra + at;
        if (tag == 0x37090 && len >= 0x88 && r32(p+0x0c) == group) {
            uint32_t area[2]={r32(p+0x28),r32(p+0x2c)};
            for(int j=0;j<2;j++) {
                if(!area[j] || (j && area[1]==area[0]) || (only && only!=area[j]))continue;
                int k=0;
                while(k<count && zones[k].zone!=area[j])k++;
                if(k<count) {
                    /* Mark an ambiguous placement unusable, even on a third match. */
                    memset(zones[k].root,0,sizeof zones[k].root);
                    continue;
                }
                if(count>=capacity)return 0;
                zones[count++].zone=area[j];
                if(!read_matrix(p+0x48,zones[k].root))memset(zones[k].root,0,sizeof zones[k].root);
            }
        } else if (tag == 0x37110 && len >= 12 && r32(p + 8) == group) {
            group_found = 1;
        } else if (tag == 0x37080 && len >= 0x78 && r32(p + 0x28) == group) {
            uint32_t node = r32(p + 0x0c), parent = r32(p + 0x10), model = r32(p + 0x14);
            if (node == group && parent == 0 && model == 0xc1035785)
                root = p + 0x38;
            if (parent == group) {
                for (int i = 0; i < DOOR_ANIM_PANELS; i++)
                    if (model == models[i]) nodes[i] = p + 0x38;
            }
        } else if (tag == 0x00e34010 && banks != 0xf) {
            Bank b;
            if (open_bank(p, len, &b)) {
                for (int i = 0; i < DOOR_ANIM_PANELS; i++) {
                    if (banks & (1u << i)) continue;
                    char name[64];
                    snprintf(name, sizeof name, "ANM_DoorAnim_RB_00_XO_DoorPiece%c_1a_RB_00_t", 'A' + i);
                    uint32_t t = find_anim(&b, name);
                    if (t == UINT32_MAX) continue;
                    name[strlen(name) - 1] = 'q';
                    if (decode_translation(&b, t, d->panels[i].t) &&
                        decode(&b, find_anim(&b, name), d->panels[i].q))
                        banks |= 1u << i;
                }
                free(b.data);
            }
        }
        at += len;
    }

    float root_bind[16];
    if (!group_found || !root || banks != 0xf || !read_matrix(root,root_bind))return 0;
    int used=0;
    for(int k=0;k<count;k++) {
        float combined[16],inv[16];
        compose(zones[k].root,root_bind,combined);
        if(!inverse_affine(combined,inv))continue;
        if(!used || zones[k].zone==opening)memcpy(d->root,combined,sizeof combined);
        zones[used].zone=zones[k].zone;
        memcpy(zones[used++].root,combined,sizeof combined);
    }
    if(!used)return 0;
    for (int i = 0; i < DOOR_ANIM_PANELS; i++) {
        if (!nodes[i]) return 0;
        float x = rf(nodes[i] + 48);
        if (!isfinite(x)) return 0;
        for (int k = 0; k < DOOR_ANIM_KEYS; k++) d->panels[i].t[k][0] = x;
    }
    d->loaded=1;
    return used;
}

int door_anim_load_zones(DoorAnim *d,const unsigned char *data,size_t size,DoorAnimZone *zones,int capacity) {
    return load_group(d,data,size,zones,capacity,0);
}

int door_anim_select(DoorAnim *d,const DoorAnimZone *zones,int count,uint32_t zone) {
    if(!d || !d->loaded || !zones || count<=0 || !zone)return 0;
    const DoorAnimZone *found=NULL;
    for(int i=0;i<count;i++)if(zones[i].zone==zone) {if(found)return 0;found=&zones[i];}
    float inv[16];if(!found || !inverse_affine(found->root,inv))return 0;
    memcpy(d->root,found->root,sizeof d->root);return 1;
}
int door_anim_load(DoorAnim *d,const unsigned char *data,size_t size) {
    DoorAnimZone opening;
    return load_group(d,data,size,&opening,1,0xffcc6a4b);
}

int door_anim_panel_count(const DoorAnim *d) {
    return d && d->loaded ? DOOR_ANIM_PANELS : 0;
}

uint32_t door_anim_panel_model(const DoorAnim *d, int i) {
    return i >= 0 && i < door_anim_panel_count(d) ? models[i] : 0;
}

static void local_pose(const DoorAnim *d, int panel, int k, float u, float m[16]) {
    int next = k < DOOR_ANIM_KEYS - 1 ? k + 1 : k;
    const float *q0 = d->panels[panel].q[k], *q1 = d->panels[panel].q[next];
    const float *t0 = d->panels[panel].t[k], *t1 = d->panels[panel].t[next];
    float q[4];
    for (int c = 0; c < 4; c++) q[c] = q0[c] + (q1[c] - q0[c]) * u;
    float x = q[0], y = q[1], z = q[2], w = q[3];
    const float pose[16] = {
        1 - 2*(y*y + z*z), 2*(x*y + z*w),     2*(x*z - y*w),     0,
        2*(x*y - z*w),     1 - 2*(x*x + z*z), 2*(y*z + x*w),     0,
        2*(x*z + y*w),     2*(y*z - x*w),     1 - 2*(x*x + y*y), 0,
        t0[0] + (t1[0] - t0[0]) * u, t0[1] + (t1[1] - t0[1]) * u,
        t0[2] + (t1[2] - t0[2]) * u, 1
    };
    memcpy(m, pose, sizeof pose);
}

int door_anim_closed(const DoorAnim *d, const DoorAnimZone *zone, int panel, float out[16]) {
    if (!door_anim_panel_model(d, panel) || !zone || !out) return 0;
    float local[16];
    local_pose(d, panel, 0, 0, local);
    compose(zone->root, local, out);
    for (int c = 0; c < 16; c++) if (!isfinite(out[c])) return 0;
    return 1;
}

void door_anim_pose(const DoorAnim *d, int i, float key, float m[16]) {
    const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    if (!door_anim_panel_model(d, i) || !(key > 0)) {
        memcpy(m, identity, sizeof identity);
        return;
    }
    key = fminf(key, DOOR_ANIM_KEYS - 1);
    int k = (int)key;
    float local[16], closed[16], world[16], inverse[16];
    local_pose(d, i, 0, 0, local);
    compose(d->root, local, closed);
    local_pose(d, i, k, key - k, local);
    compose(d->root, local, world);

    if (!inverse_affine(closed,inverse)) { memcpy(m,identity,sizeof identity); return; }
    compose(world, inverse, m);
}

float door_open_to_key(float open01) {
    return open01 * (DOOR_ANIM_KEYS - 1);
}

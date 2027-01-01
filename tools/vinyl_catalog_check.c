/* vinyl_catalog_check DATAROOT: every car's VINYLS.BIN against the parts list that sells it.
 * Each group-0..27 design must have its picture and mask, a group, a price for levels 1-3, and fit the shop's list. */
#include "nfsu2.h"
#include "career.h"
#include "fe_vinyl.h"
#include <dirent.h>

static CareerData cd;
static CdVinylPart parts[1024];
static int fails;

static int has(const uint32_t *keys, int n, const char *name)
{
    uint32_t key = cd_hash(name);
    for (int i = 0; i < n; i++) if (keys[i] == key) return 1;
    return 0;
}

/* Exercise malformed streams as well as both literal and copy decoding. */
static int check_jdlz_safety(void)
{
    unsigned char src[32] = { 'J','D','L','Z', 2,0x10,0,0, 1,0,0,0, 19,0,0,0,
                              0,0,'A' };
    unsigned char out[8];
    int bad = n2_jdlz(src, 19, out, sizeof out) != 1 || out[0] != 'A';
    src[8] = 4; src[12] = 21; src[16] = 2; src[17] = 1; src[18] = 'A'; src[19] = 0; src[20] = 0;
    bad += n2_jdlz(src, 21, out, sizeof out) != 4 || memcmp(out, "AAAA", 4);
    src[12] = 16; bad += n2_jdlz(src, 16, out, sizeof out) != 0; /* flags */
    src[12] = 17; bad += n2_jdlz(src, 17, out, sizeof out) != 0;
    src[12] = 18; src[16] = 0; bad += n2_jdlz(src, 18, out, sizeof out) != 0; /* literal */
    src[12] = 20; src[16] = 2; bad += n2_jdlz(src, 20, out, sizeof out) != 0; /* copy */
    src[12] = 20; src[16] = 1; src[18] = 0; src[19] = 0; src[8] = 3;
    bad += n2_jdlz(src, 20, out, sizeof out) != 0; /* distance before start */
    src[12] = 21; src[16] = 2; src[18] = 'A'; src[8] = 3;
    bad += n2_jdlz(src, 21, out, sizeof out) != 0; /* match exceeds size */
    src[8] = 4; bad += n2_jdlz(src, 21, out, 3) != 0; /* complete stream exceeds capacity */
    /* Seventeen literals and a length-three match at distance 17. */
    const unsigned char distant[] = {
        'J','D','L','Z', 2,16,0,0, 20,0,0,0, 39,0,0,0,
        0,0,'A','B','C','D','E','F','G','H', 0,'I','J','K','L','M','N','O','P',
        2,'Q',0,0
    };
    unsigned char copy[20];
    bad += n2_jdlz(distant, sizeof distant, copy, sizeof copy) != 20 ||
           memcmp(copy, "ABCDEFGHIJKLMNOPQABC", sizeof copy);
    if (bad) printf("JDLZ safety: %d failures\n", bad);
    return bad;
}

/* Compare the selectors with the decoded record and every base-level pixel. */
static int check_slot(const unsigned char *data, long len, const unsigned char *slot,
                      const char *car)
{
    uint32_t key = n2_u32(slot), off = n2_u32(slot + 4), enc = n2_u32(slot + 8),
             dec = n2_u32(slot + 12);
    unsigned char *raw = NULL, *indices = NULL;
    N2SlotHdr hdr;
    N2Tex tex = {0};
    char name[25];
    int ok = 0;
    if (off > (uint64_t)len || enc > (uint64_t)len - off || enc < 20 || enc > INT_MAX ||
        dec <= 144 || dec > 256u * 1024 * 1024) goto done;
    raw = malloc(dec);
    if (!raw) goto done;
    if ((!memcmp(data + off, "JDLZ", 4) ? n2_jdlz(data + off, enc, raw, dec) :
         n2_huff(data + off + 16, enc - 16, raw, dec)) != dec) goto done;
    const unsigned char *rec = raw + dec - 144;
    if (!n2_car_tex_name_by_key(data, len, key, name, sizeof name) ||
        !n2_car_slot_header(data, len, key, &hdr) || strcmp(name, hdr.name) ||
        strncmp(name, (const char *)rec, 24) || n2_u32(rec + 0x18) != key ||
        hdr.key != key || !hdr.has_palette) goto done;
    long n = (long)hdr.w * hdr.h;
    uint32_t pal = n2_u32(rec + 0x2c);
    if (n <= 0 || (uint64_t)n + 144 > dec || (uint64_t)pal + 64 + 1024 > dec - 144 ||
        memcmp(hdr.palette, raw + pal + 64, 1024)) goto done;
    indices = n2_car_slot_indices(data, len, &hdr);
    if (!indices || memcmp(indices, raw, (size_t)n) ||
        !n2_load_car_tex_by_key(data, len, key, &tex) || !tex.rgb ||
        tex.w != hdr.w || tex.h != hdr.h) goto done;
    for (long i = 0; i < n; i++) {
        const unsigned char *c = hdr.palette + 4 * indices[i];
        if (tex.rgb[3*i] != c[2] || tex.rgb[3*i+1] != c[1] ||
            tex.rgb[3*i+2] != c[0] || (tex.alpha ? tex.alpha[i] : 255) != c[3]) goto done;
    }
    ok = 1;
done:
    if (!ok) printf("  %s: slot %08x failed selector check\n", car, key);
    free(raw); free(indices); free(tex.rgb); free(tex.alpha); free(tex.dxt);
    return ok;
}

static void put32(unsigned char *p, uint32_t v)
{
    p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}

/* A one-slot BIN with a literal-only JDLZ stream and the smallest valid image. */
static int check_jdlz_slot_fixture(void)
{
    enum { pixels = 64, palette = 128, raw_size = palette + 1024 + 144,
           stream_size = 16 + 2 + raw_size + (raw_size - 1) / 8,
           stream_off = 40, bin_size = stream_off + stream_size };
    const uint32_t key = 0x12345678;
    unsigned char raw[raw_size] = {0}, bin[bin_size] = {0};
    unsigned char *rec = raw + raw_size - 144, *stream = bin + stream_off;
    const unsigned char colours[8] = { 3, 5, 7, 255, 11, 13, 17, 91 };
    N2SlotHdr hdr;
    N2Tex tex = {0};
    unsigned char *indices = NULL;
    int ok = 0, pos = 16;

    for (int i = 0; i < pixels; i++) raw[i] = i & 1;
    memcpy(raw + palette, colours, sizeof colours);
    memcpy(rec, "FIXTURE_VINYL", sizeof "FIXTURE_VINYL");
    put32(rec + 0x18, key);
    put32(rec + 0x28, palette);
    put32(rec + 0x2c, pixels);
    rec[0x38] = 8; rec[0x3a] = 8;
    put32(rec + 0x84, 0x29);

    put32(bin, 0xb3310000); put32(bin + 4, 32);
    put32(bin + 8, 0x33310003); put32(bin + 12, 24);
    put32(bin + 16, key); put32(bin + 20, stream_off);
    put32(bin + 24, stream_size); put32(bin + 28, raw_size);
    memcpy(stream, "JDLZ", 4); stream[4] = 2; stream[5] = 0x10;
    put32(stream + 8, raw_size); put32(stream + 12, stream_size);
    for (int i = 0; i < raw_size; i++) {
        if (!(i % 8)) stream[pos++] = 0; /* literal flags */
        if (!i) stream[pos++] = 0;       /* copy flags, unused */
        stream[pos++] = raw[i];
    }
    if (pos != stream_size || !check_slot(bin, sizeof bin, bin + 16, "synthetic JDLZ") ||
        !n2_car_slot_header(bin, sizeof bin, key, &hdr) || hdr.key != key ||
        strcmp(hdr.name, "FIXTURE_VINYL") || hdr.w != 8 || hdr.h != 8 ||
        hdr.kind != N2_SLOT_PAL || hdr.bg != 0 || hdr.bytes != raw_size ||
        !hdr.has_palette || memcmp(hdr.palette, raw + palette, 1024)) goto done;
    indices = n2_car_slot_indices(bin, sizeof bin, &hdr);
    if (!indices || !n2_load_car_tex_by_key(bin, sizeof bin, key, &tex) ||
        !tex.rgb || !tex.alpha || tex.w != 8 || tex.h != 8) goto done;
    for (int i = 0; i < pixels; i++) {
        const unsigned char *c = colours + 4 * (i & 1);
        if (indices[i] != (i & 1) || tex.rgb[3*i] != c[2] ||
            tex.rgb[3*i+1] != c[1] || tex.rgb[3*i+2] != c[0] ||
            tex.alpha[i] != c[3]) goto done;
    }
    ok = 1;
done:
    if (!ok) printf("synthetic JDLZ slot: failed\n");
    free(indices); free(tex.rgb); free(tex.alpha); free(tex.dxt);
    return !ok;
}

int main(int argc, char **argv)
{
    char path[1024];
    if (argc < 2 || !cd_load(&cd, argv[1])) { fprintf(stderr, "usage: vinyl_catalog_check DATAROOT\n"); return 2; }
    snprintf(path, sizeof path, "%s/GLOBAL/GLOBALB.BUN", argv[1]);
    long len = 0;
    unsigned char *data = n2_read_file(path, &len);
    int count = data ? cd_parse_vinyl_parts(parts, 1024, data, (size_t)len) : 0, cars = 0;
    int jdlz_slots = 0, huff_controls = 0;
    fails += check_jdlz_safety();
    fails += check_jdlz_slot_fixture();
    free(data);
    static CareerState s;
    s.started = s.stage = s.nowned = 1;
    snprintf(path, sizeof path, "%s/CARS", argv[1]);
    DIR *dir = opendir(path);
    for (struct dirent *e; dir && (e = readdir(dir));) {
        static uint32_t keys[4096];
        snprintf(path, sizeof path, "%s/CARS/%s/VINYLS.BIN", argv[1], e->d_name);
        data = n2_read_file(path, &len);
        if (!data) continue;
        int n = n2_car_tex_keys(data, len, keys, 4096), sold = 0, rewards = 0, price[4] = {0}, bad = 0;
        uint32_t slots_size = 0;
        const unsigned char *slots = n2_tpk_slots(data, len, &slots_size);
        int huff_checked = 0;
        for (uint32_t i = 0; slots && i + 0x18 <= slots_size; i += 0x18) {
            const unsigned char *slot = slots + i;
            uint32_t off = n2_u32(slot + 4), enc = n2_u32(slot + 8);
            if (off > (uint64_t)len || enc > (uint64_t)len - off || enc < 4) {
                printf("  %s: invalid slot extent\n", e->d_name);
                fails++;
                continue;
            }
            if (!memcmp(data + off, "JDLZ", 4)) {
                jdlz_slots++;
                if (!check_slot(data, len, slot, e->d_name)) fails++;
            } else if (!huff_checked && !memcmp(data + off, "HUFF", 4)) {
                /* A named palettised vinyl is the positive control. */
                N2SlotHdr hdr;
                if (n2_car_slot_header(data, len, n2_u32(slot), &hdr) && hdr.has_palette) {
                    huff_checked = 1; huff_controls++;
                    if (!check_slot(data, len, slot, e->d_name)) fails++;
                }
            }
        }
        free(data);
        if (!n) continue;                             /* parts folders and traffic */
        int playable = 0;
        for (int i = 0; i < count; i++) {
            char name[72], mask[80];
            snprintf(name, sizeof name, "%.20s_%s", e->d_name, parts[i].texture);
            snprintf(mask, sizeof mask, "%s_MASK", name);
            if (!has(keys, n, name)) continue;
            const CdVisualPart *part = cr_vinyl_part(&cd, name, e->d_name);
            if (!part) continue;                      /* the debug and sponsor-film group */
            if (part->level == 4 || part->variant == 22) { rewards++; continue; }
            sold++; playable = 1;
            for (int u = 0; u < cd.nulk; u++) for (int l = 0; l < 3; l++) cd.ulk[u].l[l].type = CD_ULK_START;
            int cost = cr_vinyl_price(&s, &cd, name, e->d_name);
            if (cost <= 0 || !part->name[0] || strlen(name) >= sizeof ((FeVinylDesign *)0)->token ||
                (parts[i].remap && (!part->colours || !has(keys, n, mask))) || (!parts[i].remap && part->colours)) {
                if (bad++ < 5) printf("  %s: price %d colours %d\n", name, cost, part->colours);
            }
            price[part->level] = cost;
        }
        if (!playable) continue;                      /* a rival-only car without art */
        printf("%-12s %d for sale, %d rewards, prices $%d $%d $%d\n", e->d_name, sold, rewards, price[1], price[2], price[3]);
        fails += bad || sold > FEV_MAX;
        cars++;
    }
    if (dir) closedir(dir);
    printf("selector checks: %d JDLZ slots, %d HUFF controls\n", jdlz_slots, huff_controls);
    printf("vinyl_catalog_check: %d cars, %s\n", cars, fails || !cars ? "FAIL" : "PASS");
    return fails || !cars;
}

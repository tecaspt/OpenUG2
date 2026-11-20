/* Task AT2 probe (fix 1 proof part 1): find the DECAL_ICON_<NAME> texture record inside a
 * retail bundle with the project's own TPK reader (n2_tpk_*), decode it, and write the
 * alpha-composited art + the raw alpha mask as PPMs for the pixel-probe comparison.
 * usage: at_tex_dump BUNFILE KEYHEX OUTPREFIX */
#include "nfsu2.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void write_ppm(const char *path, int w, int h, const unsigned char *rgb) {
    FILE *f = fopen(path, "wb");
    if (!f) { printf("cannot write %s\n", path); return; }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    fwrite(rgb, 1, (size_t)w * h * 3, f);
    fclose(f);
    printf("wrote %s\n", path);
}

int main(int argc, char **argv) {
    if (argc != 4) { fprintf(stderr, "usage: %s BUNFILE KEYHEX OUTPREFIX\n", argv[0]); return 2; }
    long len = 0;
    unsigned char *d = n2_read_file(argv[1], &len);
    if (!d) { fprintf(stderr, "cannot read %s\n", argv[1]); return 1; }
    N2Tpk t = n2_tpk_open(d, len);
    uint32_t key = (uint32_t)strtoul(argv[2], NULL, 16);
    N2Tex tex;
    if (!n2_tpk_decode(d, len, t, key, &tex)) { printf("key %08x: decode failed\n", key); return 1; }
    long px = (long)tex.w * tex.h;
    printf("key %08x decoded %dx%d afmt=%d\n", key, tex.w, tex.h, tex.afmt);
    unsigned char *rgb = malloc((size_t)px * 3), *msk = malloc((size_t)px * 3);
    long art = 0, opaque = 0;
    for (long i = 0; i < px; i++) {
        int a = tex.alpha ? tex.alpha[i] : 255;
        if (a > 8) opaque++;
        if (tex.rgb[i*3] > 16 || tex.rgb[i*3+1] > 16 || tex.rgb[i*3+2] > 16) art++;
        for (int c = 0; c < 3; c++) {
            rgb[i*3+c] = (unsigned char)((tex.rgb[i*3+c] * a + 127) / 255);
            msk[i*3+c] = (unsigned char)a;
        }
    }
    printf("art(non-black rgb)=%ld opaque(alpha>8)=%ld of %ld\n", art, opaque, px);
    char p[1024];
    snprintf(p, sizeof p, "%s.ppm", argv[3]); write_ppm(p, tex.w, tex.h, rgb);
    snprintf(p, sizeof p, "%s-alpha.ppm", argv[3]); write_ppm(p, tex.w, tex.h, msk);
    free(rgb); free(msk);
    free(tex.rgb); free(tex.alpha); free(tex.dxt);
    free(t.blk); free(d);
    return 0;
}

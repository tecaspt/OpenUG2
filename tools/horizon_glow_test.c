#include "horizon_glow.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static void put(unsigned char *d, int at, uint32_t v) { memcpy(d + at, &v, 4); }
static void putf(unsigned char *d, int at, float v) { memcpy(d + at, &v, 4); }

int main(int argc, char **argv) {
    static unsigned char d[512]; HorizonGlow g[HORIZON_GLOWS];
    put(d, 0, 0x34250); put(d, 4, 8 + 16 + 300 - 8 + 8); put(d, 24, 2); put(d, 28, 3);
    for (int i = 0; i < 3; i++) {
        int r = 32 + i*100;
        put(d, r + 8, i == 1 ? 2 : 6);
        for (int a = 0; a < 3; a++) { putf(d, r + 12 + 4*a, 100); putf(d, r + 32 + 4*a, a ? 0 : 1000.0f*(i + 1)); }
        putf(d, r + 44, 600); putf(d, r + 52, i == 2 ? 700 : 300);   /* the last one is damaged: no strength before full */
    }
    assert(horizon_glow_load(d, 400, g, HORIZON_GLOWS) == 1 && g[0].pos[0] == 1000 && g[0].none == 300 && g[0].full == 600);
    assert(!horizon_glow_load(d, 100, g + 1, 1) && !horizon_glow_load(NULL, 0, g + 1, 1));

    /* looking along +x: clip w = x, picture x from -y, picture y from z */
    const float mvp[16] = {0,0,1,1, -1,0,0,0, 0,1,0,0, 0,0,0,0}, look[3] = {1,0,0};
    HorizonSpot s[HORIZON_GLOWS]; float eye[3] = {0,0,0};
    assert(horizon_glow_spots(g, 1, eye, look, mvp, 640, 480, s) == 1 && s[0].x == 320 && s[0].y == 240 && s[0].strength == 1);
    eye[0] = 550; horizon_glow_spots(g, 1, eye, look, mvp, 640, 480, s); assert(fabsf(s[0].strength - .5f) < 1e-5f);
    eye[0] = 750; assert(!horizon_glow_spots(g, 1, eye, look, mvp, 640, 480, s));    /* too near */
    eye[0] = 2000; assert(!horizon_glow_spots(g, 1, eye, look, mvp, 640, 480, s));   /* behind */
    eye[0] = 0; horizon_glow_spots(g, 1, eye, look, mvp, 640, 480, s);

    /* Projection follows the picture dimensions. The falloff stays in pixels. */
    const int sizes[][2] = {{640,480}, {2360,1640}};
    for (int i = 0; i < 2; i++) {
        int w=sizes[i][0], h=sizes[i][1];
        HorizonSpot spot[HORIZON_GLOWS]; unsigned char a[4];
        assert(horizon_glow_spots(g, 1, eye, look, mvp, w, h, spot)==1);
        assert(spot[0].x==w*.5f && spot[0].y==h*.5f);
        horizon_glow_at(spot,1,spot[0].x+280,spot[0].y,1,a); assert(a[0]>0);
        horizon_glow_at(spot,1,spot[0].x+285,spot[0].y,1,a); assert(!a[0]);
        horizon_glow_at(spot,1,spot[0].x,spot[0].y+280,1,a); assert(a[0]>0);
        horizon_glow_at(spot,1,spot[0].x,spot[0].y+285,1,a); assert(!a[0]);
        horizon_glow_at(spot,1,spot[0].x+w*.25f,spot[0].y,1,a);
        assert(i ? !a[0] : a[0]>0);
        horizon_glow_at(spot,1,spot[0].x,spot[0].y,.4f,a); assert(!a[3]);
        horizon_glow_at(spot,1,spot[0].x,spot[0].y,.5f,a); assert(a[3]==42);
        HorizonGlow shifted=g[0]; shifted.pos[1]=-500; shifted.pos[2]=250;
        assert(horizon_glow_spots(&shifted,1,eye,look,mvp,w,h,spot)==1);
        assert(fabsf(spot[0].x-w*.75f)<1e-4f && fabsf(spot[0].y-h*.375f)<1e-4f);
    }
    for (int row=0; row<10; row++) {
        assert(fabsf(horizon_row_depth(row)-(.9995f-.0001f*row))<1e-7f);
        if (row) assert(fabsf(horizon_row_depth(row-1)-horizon_row_depth(row)-.0001f)<1e-7f);
        assert(horizon_grid_sample(640,row)==(640/9)*row);
        assert(horizon_grid_sample(641,row)==(641/9)*row);
        assert(horizon_grid_sample(1640,row)==(1640/9)*row);
    }

    unsigned char at[4], edge[4], off[4], low[4];
    horizon_glow_at(s, 1, 320, 240, 1, at); assert(at[0] == 162 && at[3] == (unsigned char)(255 * fminf(486.0f/384, 1)));
    horizon_glow_at(s, 1, 420, 240, 1, edge); assert(edge[0] < at[0] && edge[0] > 0);
    horizon_glow_at(s, 1, 620, 240, 1, off); assert(!off[0] && !off[3]);
    horizon_glow_at(s, 1, 320, 240, .3f, low); assert(!low[3]);                 /* never over the road */
    HorizonSpot two[2] = {s[0], s[0]};
    horizon_glow_at(two, 2, 320, 240, 1, edge); assert(edge[0] == at[0]);       /* a second light has nothing left to add */
    if (argc > 1) {
        FILE *f = fopen(argv[1], "rb"); assert(f);
        fseek(f, 0, SEEK_END); long len = ftell(f); rewind(f);
        unsigned char *t = malloc((size_t)len); assert(t && fread(t, 1, (size_t)len, f) == (size_t)len); fclose(f);
        int n = horizon_glow_load(t, len, g, HORIZON_GLOWS); printf("%s: %d lights\n", argv[1], n); assert(n > 0); free(t);
    }
    puts("horizon glow: ok"); return 0;
}

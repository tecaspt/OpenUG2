#include "door_anim.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int near(int panel, const char *what, float got, float want, float tolerance) {
    if (fabsf(got - want) <= tolerance) return 1;
    fprintf(stderr, "door-anim-test: panel %c %s got %.6f, expected %.6f\n",
            'A' + panel, what, got, want);
    return 0;
}

static int check_panels(const DoorAnim *d) {
    const uint32_t models[] = {0x10246183, 0x142ef2a4, 0x183983c5, 0x1c4414e6};
    const float dy[] = {8.74f, 7.25f, 5.75f, 4.26f};
    const float dz[] = {0.02f, 1.52f, 3.01f, 4.51f};
    const float z[] = {23.673f, 22.179f, 20.685f, 19.191f};
    /* Closed world origins from the STREAML4RA placement rows in M9-NIS.
     * Local X/Y axes from the car-lot matrix at L4RA offset 0x56050. */
    const float x_axis[] = {0.019248003f, -0.999815047f};
    const float y_axis[] = {0.999815047f, 0.019248003f};

    if (door_anim_panel_count(d) != 4 ||
        door_open_to_key(0) != 0 || door_open_to_key(0.5f) != 45 ||
        door_open_to_key(1) != 90) return 0;

    int ok = 1;
    for (int i = 0; i < 4; i++) {
        const float pivot[] = {-719.997f, -876.376f, z[i]};
        float m[16], delta[3];
        if (door_anim_panel_model(d, i) != models[i]) return 0;
        door_anim_pose(d, i, 0, m);
        for (int j = 0; j < 16; j++)
            ok &= near(i, "key-zero identity", m[j], j % 5 == 0 ? 1 : 0, 0);

        /* Anchors have no factor 2 (0x6e7967-0x6e798c): no jumps at 8-key block boundaries. */
        float prev[3] = {pivot[0], pivot[1], pivot[2]}, step = 0;
        for (int k = 0; k <= 90; k++) {
            float s = 0;
            door_anim_pose(d, i, (float)k, m);
            for (int row = 0; row < 3; row++) {
                float p = m[row] * pivot[0] + m[4 + row] * pivot[1] +
                          m[8 + row] * pivot[2] + m[12 + row];
                s += (p - prev[row]) * (p - prev[row]);
                prev[row] = p;
            }
            if (sqrtf(s) > step) step = sqrtf(s);
        }
        ok &= near(i, "largest step", step < 0.2f ? 0 : step, 0, 0);

        door_anim_pose(d, i, 90, m);
        for (int row = 0; row < 3; row++)
            delta[row] = m[row] * pivot[0] + m[4 + row] * pivot[1] +
                         m[8 + row] * pivot[2] + m[12 + row] - pivot[row];
        ok &= near(i, "local pivot delta X", delta[0] * x_axis[0] + delta[1] * x_axis[1], 0, 0.01f);
        ok &= near(i, "local pivot delta Y", delta[0] * y_axis[0] + delta[1] * y_axis[1], dy[i], 0.01f);
        ok &= near(i, "local pivot delta Z", delta[2], dz[i], 0.01f);

        /* A -90 degree fold leaves X fixed, sends Y to -Z and Z to Y. */
        for (int row = 0; row < 3; row++) {
            ok &= near(i, "folded X", m[row] * x_axis[0] + m[4 + row] * x_axis[1],
                       row < 2 ? x_axis[row] : 0, 0.01f);
            ok &= near(i, "folded Y", m[row] * y_axis[0] + m[4 + row] * y_axis[1],
                       row == 2 ? -1 : 0, 0.01f);
            ok &= near(i, "folded Z", m[8 + row], row < 2 ? y_axis[row] : 0, 0.01f);
        }
    }
    return ok;
}

static void mul(const float a[16], const float b[16], float out[16]) {
    float r[16];
    for (int c = 0; c < 4; c++) for (int row = 0; row < 4; row++) {
        r[c*4+row] = 0;
        for (int k = 0; k < 4; k++) r[c*4+row] += a[k*4+row] * b[c*4+k];
    }
    for (int i = 0; i < 16; i++) out[i] = r[i];
}

/* Invert a column-major affine transform, including the two authored scale roots. */
static int inverse(const float m[16], float out[16]) {
    float a=m[0], b=m[4], c=m[8], d=m[1], e=m[5], f=m[9], g=m[2], h=m[6], i=m[10];
    float det=a*(e*i-f*h)-b*(d*i-f*g)+c*(d*h-e*g);
    if (!isfinite(det) || fabsf(det)<1e-8f) return 0;
    float q=1/det;
    float r[16]={ (e*i-f*h)*q, (f*g-d*i)*q, (d*h-e*g)*q, 0,
                  (c*h-b*i)*q, (a*i-c*g)*q, (b*g-a*h)*q, 0,
                  (b*f-c*e)*q, (c*d-a*f)*q, (a*e-b*d)*q, 0, 0,0,0,1 };
    for(int row=0;row<3;row++)
        r[12+row]=-(r[row]*m[12]+r[4+row]*m[13]+r[8+row]*m[14]);
    for(int n=0;n<16;n++)out[n]=r[n];
    return 1;
}

static int check_zones(DoorAnim *d,const unsigned char *bun,size_t size) {
    float opening[16];memcpy(opening,d->root,sizeof opening);
    DoorAnimZone zones[24];
    int count=door_anim_load_zones(d,bun,size,zones,24);
    if(count!=23)return 0;
    int ok=1, rigid=0, scaled=0, initial=-1;
    for(int n=0;n<count;n++) {
        for(int j=0;j<n;j++) if(zones[n].zone==zones[j].zone) ok=0;
        float sx=hypotf(hypotf(zones[n].root[0],zones[n].root[1]),zones[n].root[2]);
        float sy=hypotf(hypotf(zones[n].root[4],zones[n].root[5]),zones[n].root[6]);
        float sz=hypotf(hypotf(zones[n].root[8],zones[n].root[9]),zones[n].root[10]);
        if(fabsf(sx-1)<1e-4f && fabsf(sy-1)<1e-4f && fabsf(sz-1)<1e-4f) rigid++;
        else if(fabsf(sx-.75f)<1e-4f && fabsf(sy-1)<1e-4f && fabsf(sz-.75f)<1e-4f) scaled++;
        else ok=0;
        for(int k=0;k<16;k++)if(!isfinite(zones[n].root[k]))ok=0;
        if(zones[n].zone==0xffcc6a4bu && !memcmp(zones[n].root,opening,sizeof opening))initial=n;
    }
    if(rigid!=21 || scaled!=2 || initial<0)return 0;

    DoorAnim saved=*d;
    DoorAnimZone small[22];
    if(door_anim_load_zones(d,bun,size,small,22)!=0)return 0;
    if(d->loaded || door_anim_load_zones(d,bun,size-1,zones,24)!=0 || d->loaded)return 0;
    if(door_anim_load_zones(d,bun,size,zones,24)!=count)return 0;
    *d=saved;
    if(door_anim_select(d,zones,count,0xffffffffu) || memcmp(d->root,saved.root,sizeof d->root))ok=0;
    DoorAnimZone dup[24];for(int n=0;n<count;n++)dup[n]=zones[n];dup[count-1]=dup[0];
    if(door_anim_select(d,dup,count,zones[0].zone) || memcmp(d->root,saved.root,sizeof d->root))ok=0;
    DoorAnimZone singular=zones[0];
    memset(singular.root,0,3*sizeof(float));
    if(door_anim_select(d,&singular,1,singular.zone) || memcmp(d->root,saved.root,sizeof d->root))ok=0;
    singular=zones[0];singular.root[13]=NAN;
    if(door_anim_select(d,&singular,1,singular.zone) || memcmp(d->root,saved.root,sizeof d->root))ok=0;
    if(!door_anim_select(d,zones,count,zones[initial].zone))return 0;

    float inv_initial[16];
    if(!inverse(zones[initial].root,inv_initial))return 0;
    const float keys[]={0,1,45,90};
    for(int n=0;n<count;n++) {
        float map[16];mul(zones[n].root,inv_initial,map);
        if(!door_anim_select(d,zones,count,zones[n].zone))return 0;
        for(int panel=0;panel<4;panel++)for(unsigned k=0;k<sizeof keys/sizeof keys[0];k++) {
            float pi[16],pz[16],lhs[16],rhs[16];
            /* Door pose must commute with the measured opening-lot-to-zone affine map. */
            if(!door_anim_select(d,zones,count,zones[initial].zone))return 0;
            door_anim_pose(d,panel,keys[k],pi);
            if(!door_anim_select(d,zones,count,zones[n].zone))return 0;
            door_anim_pose(d,panel,keys[k],pz);
            mul(pz,map,lhs);mul(map,pi,rhs);
            for(int j=0;j<16;j++)ok &= near(panel,"zone pose parity",lhs[j],rhs[j],0.01f);
        }
    }
    printf("door zones: %d rigid, %d scaled, %d panels checked per zone\n",rigid,scaled,DOOR_ANIM_PANELS);
    return ok;
}

int main(void) {
    const char *root = getenv("OPENUG2_DATA") ? getenv("OPENUG2_DATA") : "data";
    char path[1024];
    snprintf(path, sizeof path, "%s/TRACKS/L4RA.BUN", root);
    FILE *f = fopen(path, "rb");
    if (!f) {
        if (errno == ENOENT) {
            puts("door-anim-test: SKIP (L4RA.BUN absent)");
            return 0;
        }
        perror(path);
        return 1;
    }

    long len = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
    unsigned char *bun = len > 0 && fseek(f, 0, SEEK_SET) == 0 ? malloc((size_t)len) : NULL;
    DoorAnim d;
    int loaded = bun && fread(bun, 1, (size_t)len, f) == (size_t)len &&
                 door_anim_load(&d, bun, (size_t)len);
    fclose(f);
    int ok = loaded && check_panels(&d) && check_zones(&d,bun,(size_t)len);
    free(bun);
    if (!ok) {
        fputs("door-anim-test: FAIL\n", stderr);
        return 1;
    }
    puts("door-anim-test: PASS");
    return 0;
}

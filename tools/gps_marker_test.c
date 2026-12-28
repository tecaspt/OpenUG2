/* gps_marker_test -- M9 U4: the 3D GPS arrow (src/gps_marker.h).
 *
 * Pose math is checked with synthetic numbers and always runs. The solid
 * check needs the game data: with $OPENUG2_DATA unset the test exits 77
 * (SKIP) after the pose checks. No retail bytes live in this file. */
#define GPS_MARKER_NO_GPU
#include "../src/gps_marker.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int fails = 0, checks = 0;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); \
    printf(__VA_ARGS__); printf("\n"); } } while (0)
static int near(float a, float b, float eps) { return fabsf(a - b) <= eps; }

/* world = M * (x, y, z, 1), column-major */
static void xform(const float m[16], const float p[3], float o[3]) {
    for (int r = 0; r < 3; r++) o[r] = m[r] * p[0] + m[4 + r] * p[1] + m[8 + r] * p[2] + m[12 + r];
}

static void mip_checks(void) {
    /* Five DXT1 blocks: four red base blocks followed by one blue mip. */
    unsigned char raw[40]={0};
    for(int i=0;i<4;i++){raw[i*8]=0;raw[i*8+1]=0xf8;}
    raw[32]=0x1f;
    GpsMarkerMips m={0};
    CHECK(gps_marker_mips_decode(raw,sizeof raw,8,8,1,&m),"valid authored chain");
    CHECK(m.authored_levels==2 && m.levels==4,"authored levels and complete pyramid");
    if(m.levels==4) {
        CHECK(m.rgba[0][0]==255 && m.rgba[0][2]==0 && m.rgba[0][3]==255,"base red");
        CHECK(m.rgba[1][0]==0 && m.rgba[1][2]==255 && m.rgba[1][3]==255,"authored blue mip retained");
        CHECK(m.rgba[2][2]==255 && m.rgba[3][2]==255,"tail generated from authored mip");
    }
    gps_marker_mips_free(&m);
    CHECK(!gps_marker_mips_decode(raw,sizeof raw-1,8,8,1,&m),"reject truncated level");
    CHECK(!gps_marker_mips_decode(raw,sizeof raw,7,8,1,&m),"reject NPOT chain");
    CHECK(!gps_marker_mips_decode(raw,sizeof raw,8,8,2,&m),"reject unknown compression");
    unsigned char dxt3[16]={0};
    memset(dxt3,0x88,8);dxt3[8]=0;dxt3[9]=0xf8;
    CHECK(gps_marker_mips_decode(dxt3,sizeof dxt3,4,4,3,&m),"decode DXT3");
    if(m.levels)CHECK(m.rgba[0][0]==255 && m.rgba[0][3]==136 && m.rgba[2][3]==136,
                      "DXT3 colour and alpha survive tail");
    gps_marker_mips_free(&m);
}

static void configuration_checks(void) {
    GpsMarkerPose p={6,2.5f,0,1};
    CHECK(gps_marker_parse("30,12,-55,2",&p),"valid pose");
    CHECK(p.ahead_m==30 && p.height_m==12 && p.pitch_deg==-55 && p.scale==2,"parsed fields");
    const char *bad[]={"","1,2,3","1,2,3,4,5","1,,3,4","1,2,3,4x","nan,2,3,4", "1,inf,3,4", "1,2,1e99,4","-1,2,3,4","1,2,181,4","1,2,3,0","1,2,3,-1"};
    for(unsigned i=0;i<sizeof bad/sizeof bad[0];i++) {
        GpsMarkerPose before=p;
        CHECK(!gps_marker_parse(bad[i],&p),"reject %s",bad[i]);
        CHECK(!memcmp(&p,&before,sizeof p),"atomic reject %s",bad[i]);
    }
    CHECK(gps_marker_parse(" 0 , -1 , -180 , 0.01  ",&p),"whitespace and boundary");
    CHECK(!gps_marker_parse(NULL,&p) && !gps_marker_parse("1,2,3,4",NULL),"null inputs");
    for(int bits=0;bits<16;bits++) CHECK(gps_marker_visible(bits&1,bits&2,bits&4,bits&8)==(bits==1),"visibility mask %d",bits);
    CHECK(gps_marker_pass_depth_write(0) && !gps_marker_pass_depth_write(1),"core writes depth, additive rim does not");
    p=(GpsMarkerPose){30,12,-90,2};float at[3]={1,2,3},m[16],o[3];
    gps_marker_model_configured(&p,at,0,m);
    xform(m,(float[]){0,0,-1},o);
    CHECK(near(o[0],1,1e-5f)&&near(o[1],2,1e-5f)&&near(o[2],1,1e-5f),"negative pitch points tip down");
    p.pitch_deg=90;gps_marker_model_configured(&p,at,0,m);xform(m,(float[]){0,0,-1},o);
    CHECK(near(o[2],5,1e-5f),"positive pitch points tip up");
    p.pitch_deg=-37;gps_marker_model_configured(&p,at,.71f,m);
    for(int i=0;i<3;i++)for(int j=0;j<3;j++) {
        float dot=0;for(int r=0;r<3;r++)dot+=m[i*4+r]*m[j*4+r];
        CHECK(near(dot,i==j?4:0,1e-5f),"orthogonal scaled basis %d/%d",i,j);
    }
    float det=m[0]*(m[5]*m[10]-m[9]*m[6])-m[4]*(m[1]*m[10]-m[9]*m[2])+m[8]*(m[1]*m[6]-m[5]*m[2]);
    CHECK(near(det,8,1e-4f),"proper tilted basis determinant");
    /* Symmetric perspective, translated eye (10,20,30), looking along -Z. */
    const float vp[16]={2,0,0,0, 0,3,0,0, 0,0,-1,-1, -20,-60,29,30};
    p=gps_marker_defaults();
    CHECK(gps_marker_camera_transform(&p,vp,0,m),"camera transform");
    CHECK(near(m[12],10,1e-4f)&&near(m[13],20+GPS_MARKER_HEIGHT_M,1e-4f)&&
          near(m[14],30-GPS_MARKER_AHEAD_M,1e-4f),"camera-relative origin");
    float turned[16];
    CHECK(gps_marker_camera_transform(&p,vp,1.57079632679f,turned),"turned transform");
    for(int i=12;i<15;i++)CHECK(near(m[i],turned[i],1e-5f),"bearing does not move origin %d",i);
    xform(turned,(float[]){0,0,-1},o);
    CHECK(near(o[1],turned[13]+1,1e-5f),"tip follows route at unit scale");
    /* Frame 3000 main-view projection, transposed into column-major form. */
    const float capture_vp[16]={-.92774f,-.01659f,-.64980f,-.64978f,
        .79307f,.01418f,-.76015f,-.76012f,-.01792f,1.48686f,0,0,
        916.54773f,-12.57615f,-132.12596f,-131.62155f};
    CHECK(gps_marker_camera_transform(&p,capture_vp,0,m),"capture camera transform");
    float clip[4];for(int i=0;i<4;i++)clip[i]=capture_vp[i]*m[12]+capture_vp[4+i]*m[13]+capture_vp[8+i]*m[14]+capture_vp[12+i];
    CHECK(near(clip[0],0,0.02f)&&near(clip[1],3.70397f,0.02f)&&
          near(clip[3],7.72353f,0.02f),"capture origin clip %.4f %.4f %.4f",clip[0],clip[1],clip[3]);
    float invalid[16]={0};
    CHECK(!gps_marker_camera_transform(&p,invalid,0,turned),"degenerate camera rejected");
    float vertices[15]={-.5f,-.5f,0,0,0, .5f,-.5f,0,0,0, 0,.5f,0,0,0};
    uint16_t indices[3]={0,1,2};N2Mesh mesh={0};mesh.verts=vertices;mesh.idx=indices;mesh.nidx=3;
    GpsMarkerGeom geom={0};geom.scene.meshes=&mesh;geom.scene.count=1;
    float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},box[4]={0};
    CHECK(gps_marker_project_bounds(&geom,identity,identity,100,100,box),"synthetic projection");
    CHECK(near(box[0],25,1e-5f)&&near(box[1],25,1e-5f)&&near(box[2],75,1e-5f)&&near(box[3],75,1e-5f),"projected bounds");
    float before[4],behind[16];memcpy(before,box,sizeof box);memcpy(behind,identity,sizeof behind);behind[15]=-1;
    CHECK(!gps_marker_project_bounds(&geom,identity,behind,100,100,box)&&!memcmp(before,box,sizeof box),"behind-camera projection rejects atomically");
    unsigned char dark[12]={1,2,3,255,4,5,6,255,7,8,9,255};
    unsigned char bright[12]={200,210,220,255,200,210,220,255,200,210,220,255};
    N2Mesh range[2]={mesh,mesh};range[0].nverts=range[1].nverts=3;
    range[0].vcol=dark;range[1].vcol=bright;geom.scene.meshes=range;geom.scene.count=2;
    CHECK(gps_marker_core_range(&geom)==0,"core selected from source prelight");
    range[0].vcol=bright;range[1].vcol=dark;CHECK(gps_marker_core_range(&geom)==1,"range order independent");
    range[0].vcol=dark;CHECK(gps_marker_core_range(&geom)==-1,"ambiguous material colours fail closed");
    range[1].vcol=NULL;CHECK(gps_marker_core_range(&geom)==-1,"missing colours fail closed");
    geom.scene.count=1;CHECK(gps_marker_core_range(&geom)==-1,"unsupported range count fail closed");
    N2Sub sub[2]={{0}};sub[0].count=sub[1].count=3;sub[1].start=3;sub[1].mat=1;
    uint32_t slots[2]={0x12345678u,0x87654321u};geom.scene.count=2;
    CHECK(gps_marker_bind_ranges(&geom,slots,2,sub,2),"exact synthetic range binding");
    CHECK(range[0].texkey==slots[0]&&range[1].texkey==slots[1],"distinct range textures retained");
    sub[1].mat=0;CHECK(gps_marker_bind_ranges(&geom,slots,2,sub,2)&&range[1].texkey==slots[0],"binding follows slot index rather than range order");
    sub[1].mat=2;uint32_t kept=range[1].texkey;
    CHECK(!gps_marker_bind_ranges(&geom,slots,2,sub,2)&&range[1].texkey==kept,"invalid slot rejects atomically");
    sub[1].mat=1;sub[1].start=4;CHECK(!gps_marker_bind_ranges(&geom,slots,2,sub,2),"gapped material partition rejected");
    sub[1].start=3;sub[1].count=6;CHECK(!gps_marker_bind_ranges(&geom,slots,2,sub,2),"index count mismatch rejected");
    sub[1].count=3;slots[1]=0;CHECK(!gps_marker_bind_ranges(&geom,slots,2,sub,2),"unbound source slot rejected");
    CHECK(!gps_marker_bind_ranges(&geom,slots,2,sub,1)&&!gps_marker_bind_ranges(NULL,slots,2,sub,2),"missing material records rejected");
    printf("configuration: %s\n",fails?"FAIL":"ok");
}

static void pose_checks(void) {
    const float car[3] = {100.0f, 200.0f, 10.0f};
    float pos[3], yaw, m[16];

    /* bearing 0 = +X; t = 0 -> no bob */
    gps_marker_pose(car, 0.0f, 0, pos, &yaw);
    CHECK(near(pos[0], 100.0f + GPS_MARKER_AHEAD_M, 1e-4f) && near(pos[1], 200.0f, 1e-4f) &&
          near(pos[2], 10.0f + GPS_MARKER_HEIGHT_M, 1e-4f) && near(yaw, 0.0f, 1e-6f),
          "bearing 0 pose (%.3f %.3f %.3f) yaw %.3f", pos[0], pos[1], pos[2], yaw);

    /* bearing +pi/2 = +Y (counter-clockwise, HudState.nav_bearing convention) */
    gps_marker_pose(car, 1.5707963f, 0, pos, &yaw);
    CHECK(near(pos[0], 100.0f, 1e-3f) && near(pos[1], 200.0f + GPS_MARKER_AHEAD_M, 1e-3f),
          "bearing pi/2 pose (%.3f %.3f)", pos[0], pos[1]);

    /* The captured transform has no periodic translation. */
    gps_marker_pose(car, 0.0f, 400, pos, &yaw);
    CHECK(near(pos[2], 10.0f + GPS_MARKER_HEIGHT_M, 1e-4f), "no synthetic bob at 400 ms");
    gps_marker_pose(car, 0.0f, 1200, pos, &yaw);
    CHECK(near(pos[2], 10.0f + GPS_MARKER_HEIGHT_M, 1e-4f), "no synthetic bob at 1200 ms");

    /* model matrix: the authored tip (-Z) leads along the bearing, +Y is up,
       +X is the right of travel, and the rotation is proper (no mirror). */
    const float bearings[] = {0.0f, 0.7f, 2.5f, -1.2f};
    for (int i = 0; i < 4; i++) {
        float b = bearings[i], at[3] = {5, -3, 1}, tip[3], up[3], right[3], ctr[3];
        GpsMarkerPose flat={6,2.5f,0,1};
        gps_marker_model_configured(&flat,at,b,m);
        const float mt[3] = {0, 0, -1}, mu[3] = {0, 1, 0}, mr[3] = {1, 0, 0}, mo[3] = {0, 0, 0};
        xform(m, mt, tip); xform(m, mu, up); xform(m, mr, right); xform(m, mo, ctr);
        for (int a = 0; a < 3; a++) { tip[a] -= at[a]; up[a] -= at[a]; right[a] -= at[a]; }
        CHECK(near(ctr[0], 5, 1e-5f) && near(ctr[1], -3, 1e-5f) && near(ctr[2], 1, 1e-5f), "origin b=%.2f", b);
        CHECK(near(tip[0], cosf(b), 1e-5f) && near(tip[1], sinf(b), 1e-5f) && near(tip[2], 0, 1e-6f),
              "tip b=%.2f -> (%.3f %.3f %.3f)", b, tip[0], tip[1], tip[2]);
        CHECK(near(up[0], 0, 1e-6f) && near(up[1], 0, 1e-6f) && near(up[2], 1, 1e-6f), "up b=%.2f", b);
        CHECK(near(right[0], sinf(b), 1e-5f) && near(right[1], -cosf(b), 1e-5f), "right b=%.2f", b);
        float det = m[0] * (m[5] * m[10] - m[9] * m[6]) - m[4] * (m[1] * m[10] - m[9] * m[2]) +
                    m[8] * (m[1] * m[6] - m[5] * m[2]);
        CHECK(near(det, 1, 1e-4f), "det %.4f", det);
    }
    printf("pose: %s\n", fails ? "FAIL" : "ok");
}

int main(void) {
    configuration_checks();
    pose_checks();
    mip_checks();
    const char *root = getenv("OPENUG2_DATA");
    if (!root || !*root) {
        printf("SKIP solid check: OPENUG2_DATA unset\n");
        return fails ? 1 : 77;
    }
    GpsMarkerGeom g;
    unsigned char *bundle=NULL;long bundle_len=0;
    int tris = gps_marker_geom_load(root, &g, &bundle, &bundle_len);
    printf("%s: %d ranges, %d triangles, texkey %08x\n", GPS_MARKER_SOLID, g.scene.count, tris, g.texkey);
    printf("bbox (%.3f %.3f %.3f) .. (%.3f %.3f %.3f)\n", g.bb_min[0], g.bb_min[1], g.bb_min[2],
           g.bb_max[0], g.bb_max[1], g.bb_max[2]);
    CHECK(tris > 0, "no %s triangles", GPS_MARKER_SOLID);
    if (tris > 0) {
        N2Tpk tpk=n2_tpk_open(bundle,bundle_len);
        for(int i=0;i<2;i++) {
            GpsMarkerMips m={0};N2Tex base={0};
            uint32_t key=g.scene.meshes[i].texkey;
            CHECK(gps_marker_mips_from_tpk(bundle,bundle_len,tpk,key,&m),"authored mip texture %08x",key);
            CHECK(n2_tpk_decode(bundle,bundle_len,tpk,key,&base),"base texture %08x",key);
            if(m.levels && base.rgb) {
                CHECK((m.w==128 && m.h==256 && m.authored_levels==5) ||
                      (m.w==64 && m.h==64 && m.authored_levels==4),"recorded authored level count");
                int same=1;
                for(int p=0;p<m.w*m.h;p++)
                    if(memcmp(m.rgba[0]+p*4,base.rgb+p*3,3) ||
                       m.rgba[0][p*4+3]!=(base.alpha?base.alpha[p]:255)) {same=0;break;}
                CHECK(same,"base level equals independent TPK decode");
            }
            free(base.rgb);free(base.alpha);free(base.dxt);gps_marker_mips_free(&m);
        }
        free(tpk.blk);
        CHECK(gps_marker_core_range(&g)>=0,"core/rim material identity unavailable");
        CHECK(g.scene.count==2 && g.scene.meshes[0].texkey && g.scene.meshes[1].texkey &&
              g.scene.meshes[0].texkey!=g.scene.meshes[1].texkey,"core atlas and rim band resolve distinct authored slots");
        float span[3], c[3] = {0, 0, 0};
        for (int a = 0; a < 3; a++) span[a] = g.bb_max[a] - g.bb_min[a];
        /* sane: a metres-scale object, every axis 0.1..10 m, longest = the
           authored arrow axis Z (the pose relies on it) */
        for (int a = 0; a < 3; a++) CHECK(span[a] > 0.1f && span[a] < 10.0f, "span[%d] %.3f", a, span[a]);
        CHECK(span[2] > span[0] && span[2] > span[1], "longest axis is not Z");
        /* Captured runtime mesh centres Y while retaining authored X and Z. */
        float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
        for (int i = 0; i < g.scene.count; i++) {
            const N2Mesh *m = &g.scene.meshes[i];
            for (int k = 0; k < m->nidx; k++)
                for (int a = 0; a < 3; a++) {
                    float v = m->verts[(size_t)m->idx[k] * 5 + a];
                    if (v < lo[a]) lo[a] = v;
                    if (v > hi[a]) hi[a] = v;
                }
            CHECK(m->vcol != NULL, "range %d has no vertex colour", i);
        }
        for (int a = 0; a < 3; a++) c[a] = 0.5f * (lo[a] + hi[a]);
        CHECK(near(c[0],0.000904f,0.0001f) && near(c[1],0,0.0001f) &&
              near(c[2],-0.975344f,0.0001f),"captured mesh origin %.6f %.6f %.6f",c[0],c[1],c[2]);
        /* the tip (narrowest end) is on -Z: the vertices within 0.2 m of each
           Z end, widest |x| at that end -- the -Z end must be the narrow one */
        float wneg = 0, wpos = 0;
        for (int i = 0; i < g.scene.count; i++) {
            const N2Mesh *m = &g.scene.meshes[i];
            for (int k = 0; k < m->nidx; k++) {
                const float *p = m->verts + (size_t)m->idx[k] * 5;
                if (p[2] < lo[2] + 0.2f && fabsf(p[0]) > wneg) wneg = fabsf(p[0]);
                if (p[2] > hi[2] - 0.2f && fabsf(p[0]) > wpos) wpos = fabsf(p[0]);
            }
        }
        printf("tip check: half-width at -Z end %.3f, at +Z end %.3f\n", wneg, wpos);
        CHECK(wneg < wpos, "-Z end is not the tip");
    }
    gps_marker_geom_free(&g);
    free(bundle);
    printf("%d checks, %d failures\n",checks,fails);
    printf("%s\n", fails ? "gps_marker_test: FAIL" : "gps_marker_test: PASS");
    return fails ? 1 : 0;
}

/* car_lighting: loaders against the retail data, material constants and SH properties.
 * Data facts checked here are recorded in CAR-FX.md (workspace branch). */
#include "car_lighting.h"
#include "career_data.h"
#include "nfsu2.h"
#include "render_params.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define NEAR(a,b) (fabsf((a)-(b))<1e-4f)
static float sh_eval(float sh[10][4],int c,const float n[3]){
    float x=n[0],y=n[1],z=n[2];
    return sh[0][c]+sh[1][c]*x*x+sh[2][c]*y*y+sh[3][c]*z*z+sh[4][c]*x*y+sh[5][c]*x*z+sh[6][c]*y*z+sh[7][c]*x+sh[8][c]*y+sh[9][c]*z;
}
static void check_fallback_light_set(void) {
    const ClLightSet *fallback = cl_find_set(&(ClData){0}, "SHOWROOM");
    assert(fallback);
    const float angles[3][2] = {{149, 100}, {303, 36}, {76, 22}};
    for (int i = 0; i < 3; i++) {
        const ClLight *light = &fallback->light[i];
        assert(light->camera_relative == 1 && light->intensity == .2f);
        assert(light->heading == angles[i][0] && light->elevation == angles[i][1]);
        for (int c = 0; c < 3; c++) assert(light->rgb[c] == 1.f);
    }

    ClLightSet unrelated = {.hash = 0x12345678};
    const ClData data = {.sets = &unrelated, .nsets = 1};
    assert(cl_find_set(&data, "CARLOT01") == fallback);
}
/* Character light fixtures (event 4011 on STREAML4RA, scene 08 track 0 frame 0): red terms of the SH in world
 * space for the anchor yaw and the track camera, without lamps, with the lamps at actor 0, and the driving rig. */
static void check_character_set(const char *root,const ClData *d){
    const float anchor[3]={-892.321f,-401.809f,21.527f},yaw=212.52f*(float)M_PI/180;
    const float eye[3]={-2.133f,2.668f,1.532f},look[3]={1.966f,-6.453f,-.465f},actor[3]={-.136f,.026f,-.025f};
    const float c=cosf(yaw),s=sinf(yaw);
    float v[3],f[3],r[3],u[3],at[3],v2w[9];
    for(int i=0;i<3;i++)v[i]=look[i]-eye[i];
    f[0]=c*v[0]-s*v[1];f[1]=s*v[0]+c*v[1];f[2]=v[2];
    float n=sqrtf(f[0]*f[0]+f[1]*f[1]+f[2]*f[2]);for(int i=0;i<3;i++)f[i]/=n;
    n=hypotf(f[0],f[1]);r[0]=f[1]/n;r[1]=-f[0]/n;r[2]=0;
    u[0]=r[1]*f[2]-r[2]*f[1];u[1]=r[2]*f[0]-r[0]*f[2];u[2]=r[0]*f[1]-r[1]*f[0];
    for(int i=0;i<3;i++){v2w[3*i]=r[i];v2w[3*i+1]=u[i];v2w[3*i+2]=-f[i];}
    at[0]=anchor[0]+c*actor[0]-s*actor[1];at[1]=anchor[1]+s*actor[0]+c*actor[1];at[2]=anchor[2]+actor[2];
    static const float I[9]={1,0,0,0,1,0,0,0,1};
    float sh[10][4];
    #define CLOSE(a,b) (fabsf((a)-(b))<.002f)
    #define L2(out) do{float t=0;for(int i=0;i<10;i++)t+=sh[i][0]*sh[i][0];(out)=sqrtf(t);}while(0)
    float l2;
    cl_build_sh_ex(cl_character_set(),NULL,0,0,v2w,I,sh);L2(l2);
    assert(CLOSE(sh[0][0],.1629f)&&CLOSE(l2,.3139f));
    assert(CLOSE(sqrtf(sh[7][0]*sh[7][0]+sh[8][0]*sh[8][0]+sh[9][0]*sh[9][0]),.1374f));
    cl_build_sh_ex(cl_driving_set(),NULL,0,0,v2w,I,sh);L2(l2);
    assert(CLOSE(sh[0][0],.1555f)&&CLOSE(l2,.4841f));
    const float mat[2][3]={{0,1.5f,.5f},{0,1.25f,-.25f}};
    const uint32_t hash[2]={0xf8e74c37u,0x00746a34u};
    for(int i=0;i<2;i++){
        const ClMaterial *m=cl_find_material(d,hash[i]);assert(m);
        ClMatConsts k;cl_material_consts(m->f,0,0,&k);
        assert(CLOSE(k.diffuse_min[0],mat[i][1])&&CLOSE(k.diffuse_range[0],mat[i][2]));
    }
    char path[1024];snprintf(path,sizeof path,"%s/TRACKS/STREAML4RA.BUN",root);
    long len=0;unsigned char *bun=n2_read_file(path,&len);assert(bun);
    static N2LightSrc lamp[8192];int nl=n2_load_light_sources(bun,len,lamp,8192);free(bun);
    ClWorldLight wl[10];int got=0;
    for(int i=0;i<nl&&got<10;i++){
        float w[3]={lamp[i].pos[0]-at[0],lamp[i].pos[1]-at[1],lamp[i].pos[2]-at[2]};
        float d2=w[0]*w[0]+w[1]*w[1]+w[2]*w[2],o2=lamp[i].r_out*lamp[i].r_out;
        if(d2>=o2)continue;
        float k=cl_world_light_attenuation(d2,lamp[i].r_in*lamp[i].r_in,o2)*.75f/255,inv=1/sqrtf(d2);
        for(int j=0;j<3;j++){wl[got].dir[j]=w[j]*inv;wl[got].rgb[j]=(float)((lamp[i].rgba>>(8*j))&255)*k;}
        got++;
    }
    cl_build_sh_ex(cl_character_set(),wl,got,0,v2w,I,sh);L2(l2);
    assert(CLOSE(sh[0][0],.2524f)&&CLOSE(l2,.3684f));
    assert(CLOSE(sh[7][0],.1371f)&&CLOSE(sh[8][0],.0630f)&&CLOSE(sh[9][0],.1334f));
    #undef CLOSE
    #undef L2
}
int main(int argc,char **argv){
    check_fallback_light_set();
    /* Retail spatial fade is linear in squared distance, with no time input. */
    assert(cl_world_light_attenuation(0,4,36)==1);
    assert(cl_world_light_attenuation(4,4,36)==1);
    assert(NEAR(cl_world_light_attenuation(12,4,36),.75f));
    assert(NEAR(cl_world_light_attenuation(20,4,36),.5f));
    assert(cl_world_light_attenuation(36,4,36)==0);
    assert(cl_world_light_attenuation(40,4,36)==0);
    {   /* Rotated part and camera: c14-c16 take local reflection to right/down/forward. */
        ClMaterial mat={.hash=1}; ClData data={.mats=&mat,.nmats=1}; UG2Params p={0};
        const float view[16]={0,1,0,0,-1,0,0,0,0,0,1,0,2,3,4,1};
        const float model[16]={0,0,1,0,1,0,0,0,0,1,0,0,5,6,7,1};
        const float expected[3][4]={{0,0,-1,-4},{0,-1,0,-8},{-1,0,0,-11}};
        assert(cl_draw_setup(&data,cl_driving_set(),NULL,0,1,2.78f,&p,view,model,(float[3]){0,0,0},1,0));
        for(int i=0;i<3;i++)for(int j=0;j<4;j++)assert(NEAR(p.uCarView[i][j],expected[i][j]));
    }
    const char *root=argc>1?argv[1]:(getenv("OPENUG2_DATA") ? getenv("OPENUG2_DATA") : "data");
    /* synthetic single light, non camera-relative, elevation 90: straight up (+z) */
    ClLightSet s;memset(&s,0,sizeof s);s.light[0]=(ClLight){0,0,90,{1,1,1},1};
    float I[9]={1,0,0,0,1,0,0,0,1},sh[10][4];
    cl_build_sh(&s,I,I,sh);
    float up[3]={0,0,1},down[3]={0,0,-1},side[3]={1,0,0};
    assert(sh_eval(sh,0,up)>sh_eval(sh,0,side) && sh_eval(sh,0,side)>sh_eval(sh,0,down));
    /* even terms x0.95, odd x1.05 (per-light back term of -0.05) */
    assert(NEAR(sh[9][0],0.5f*1.05f) && NEAR(sh[3][0],0.234375f*2.f*0.95f));
    float w=0;for(int i=0;i<10;i++)w+=sh[i][3]*sh[i][3];assert(NEAR(sqrtf(w),0.8f));
    /* 0x48a310 truncates the polar angle in 16-bit turn units. */
    s.light[0].elevation = 89.996f;
    cl_build_sh(&s,I,I,sh);
    assert(sh[7][0] == 0.f);
    s.light[0].elevation = 89.994f;
    cl_build_sh(&s,I,I,sh);
    const float retail_one_unit_x = 0.0000958738f;
    assert(fabsf(sh[7][0] + 0.525f * retail_one_unit_x) < 1e-8f);
    s.light[0].elevation = 90.006f;
    cl_build_sh(&s,I,I,sh);
    assert(fabsf(sh[7][0] - 0.525f * retail_one_unit_x) < 1e-8f);
    ClData d;
    if(!cl_load(&d,root)){printf("car_lighting_test: SKIP data not found at %s\n",root);return 77;}
    assert(d.nsets==10 && d.nmats==186);
    const ClLightSet *show=cl_find_set(&d,"SHOWROOM"),*lot=cl_find_set(&d,"CARLOT01");
    assert(show && lot && show->light[0].camera_relative==1 && NEAR(show->light[0].heading,149) && NEAR(show->light[0].intensity,.4f));
    assert(lot->light[0].camera_relative==0 && NEAR(lot->light[0].elevation,73.714f));
    /* DDAY_PLAYER_CAR body paint and the logged trunk slice, compared with frame 2030 M6. */
    char path[1024]; snprintf(path,sizeof path,"%s/GLOBAL/GLOBALB.BUN",root);
    long len=0; unsigned char *global=n2_read_file(path,&len); assert(global);
    static CdPaint paints[CD_MAX_PAINT]; int np=cd_parse_paint(paints,global,(size_t)len); free(global);
    const CdPaint *paint=NULL;
    for(int i=0;i<np;i++) if(paints[i].key==cd_hash("METAL_L2_COLOR10")) paint=&paints[i];
    assert(paint && paint->material==0x0b67cf92u);
    assert(cl_paint_material(N2_MAT_CARSKIN,paint->material)==paint->material);
    assert(cl_paint_material(N2_MAT_CARSKIN,0)==N2_MAT_CARSKIN);
    assert(cl_paint_material(N2_MAT_DECAL,paint->material)==N2_MAT_DECAL);
    UG2Params params={0}; const float ident[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    assert(cl_draw_setup(&d,cl_driving_set(),NULL,0,1,2.78f,&params,ident,ident,(float[3]){0,0,3},
                         cl_paint_material(N2_MAT_CARSKIN,paint->material),0x180));
    const float captured[4][4]={{.3768f,.3926f,.3992f,1.046f},{.5621f,.9039f,.5552f,.177f},
                                {.9972f,.9883f,.9883f,0},{.7241f,.5013f,-.6559f,0}};
    for(int i=0;i<4;i++) for(int j=0;j<4;j++) assert(fabsf(params.uCarMat[i][j]-captured[i][j])<.00015f);
    assert(NEAR(params.uCarMat[6][0],4.1294f) && NEAR(params.uCarMat[6][1],.154f));
    const ClMaterial *chrome=cl_find_material(&d,0x54949afdu);   /* CHROME */
    assert(chrome);
    ClMatConsts c;cl_material_consts(chrome->f,0x180,1,&c);
    assert(NEAR(c.diffuse_min[0],0) && NEAR(c.pow[0],4.4f) && NEAR(c.pow[1],2) && NEAR(c.env_min[0],0.57f));
    cl_material_consts(chrome->f,0x180,0,&c);assert(c.env_min[0]==0 && c.env_range[0]==0);
    const ClMaterial *windshield=cl_find_material(&d,0x471a1dcau);
    assert(windshield);
    cl_material_consts(windshield->f,0x180,1,&c);
    assert(NEAR(c.diffuse_min[3],.3f) && NEAR(c.diffuse_range[3],.7f));
    assert(NEAR(c.env_min[0],.45f) && NEAR(c.env_range[0],-.396f));
    /* RSX GEOMETRY.BIN +0x9bc4 has 0x4080, with lighting only. */
    cl_material_consts(windshield->f,0x4080,1,&c);
    assert(c.env_min[0]==0 && c.env_range[0]==0);
    assert(NEAR(c.diffuse_min[3],.3f) && NEAR(c.diffuse_range[3],.7f));
    cl_material_consts(windshield->f,0x100,1,&c);
    const float zero[4]={0};
    assert(!memcmp(c.diffuse_min,zero,sizeof zero) && !memcmp(c.diffuse_range,zero,sizeof zero));
    assert(!memcmp(c.spec_min,zero,sizeof zero) && !memcmp(c.spec_range,zero,sizeof zero));
    assert(NEAR(c.env_min[0],.45f) && NEAR(c.env_range[0],-.396f));
    cl_material_consts(windshield->f,0x100,0,&c);
    assert(c.env_min[0]==0 && c.env_range[0]==0);
    assert(NEAR(c.diffuse_min[3],.3f) && NEAR(c.diffuse_range[3],.7f));
    float eye[4];cl_local_eye((float[3]){0,0,1},eye);assert(NEAR(eye[2],2.78f));
    cl_local_eye((float[3]){0,20,0},eye);assert(NEAR(eye[1],8.f));
    check_character_set(root,&d);
    cl_free(&d);
    {   /* driving rig 0x7f3f00 and the 0x82dae4 RGB normalisation */
        const ClLightSet *d=cl_driving_set();
        assert(d->light[0].heading==200.f&&d->light[0].elevation==90.f&&d->light[0].intensity==.5f);
        assert(d->light[2].heading==219.f&&d->light[2].intensity==.1f);
        static const float I[9]={1,0,0,0,1,0,0,0,1};float a[10][4],b[10][4];
        cl_build_sh(d,I,I,a);cl_build_sh_ex(d,NULL,0,0,I,I,b);assert(!memcmp(a,b,sizeof a));
        ClWorldLight moon={{0,0,1},{.1f,.1f,.2f}};cl_build_sh_ex(d,&moon,1,1,I,I,b);
        float big=0;for(int c=0;c<3;c++){float n=0;for(int i=0;i<10;i++)n+=b[i][c]*b[i][c];if(n>big)big=n;}
        assert(fabsf(sqrtf(big)-1.f)<1e-4f);
        float w=0;for(int i=0;i<10;i++)w+=b[i][3]*b[i][3];assert(fabsf(sqrtf(w)-.8f)<1e-4f);
        assert(b[9][2]>b[9][0]);   /* the bluish moon tints the blue channel apart from red */
    }
    printf("car_lighting_test: PASS\n");return 0;
}

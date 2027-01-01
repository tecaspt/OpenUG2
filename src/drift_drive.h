/* Drift-only resources from the user's executable, or this project's own values when it cannot be read. */
#ifndef OPENUG2_DRIFT_DRIVE_H
#define OPENUG2_DRIFT_DRIVE_H
#include <math.h>
#include "pe_image.h"
typedef struct { unsigned count;float start,step,value[16]; } DriftCurve;
typedef struct {
    int loaded;
    float profile[3][22],yaw[3][3],blend[3],rear_scale[3];
    float yaw_curve[2][7][2],rate_scale;
    DriftCurve counter,rear;
} DriftDriveData;
static inline float drift_curve(const DriftCurve *c,float x) {
    double p=((double)x-c->start)*c->step;
    if(p<=0)return c->value[0];
    if(p>=c->count-1)return c->value[c->count-1];
    unsigned k=(unsigned)p;
    return (float)(c->value[k]+(p-k)*((double)c->value[k+1]-c->value[k]));
}
static inline int drift_read_curve(const unsigned char *exe,size_t n,uint32_t va,DriftCurve *c) {
    const unsigned char *p=pe_at(exe,n,va,20);if(!p)return 0;
    c->count=pe_u32(p);c->start=pe_f32(p+4);c->step=pe_f32(p+12);
    if(c->count<2||c->count>16||!isfinite(c->start)||!isfinite(c->step)||c->step<=0)return 0;
    p=pe_at(exe,n,pe_u32(p+16),4*c->count);if(!p)return 0;
    for(unsigned i=0;i<c->count;i++){c->value[i]=pe_f32(p+4*i);if(!isfinite(c->value[i])||c->value[i]<0||c->value[i]>100)return 0;}
    return 1;
}
/* Fixed PE addresses are the PC 1.2 layout; reject protected/other layouts atomically. */
static inline int drift_drive_parse(const unsigned char *exe,size_t n,DriftDriveData *out) {
    DriftDriveData d={0};const unsigned char *p;
    for(int k=0;k<3;k++) {
        p=pe_at(exe,n,0x7fc2d0+0x144*k,0x6c);if(!p)return 0;
        for(int i=0;i<3;i++){d.yaw[k][i]=pe_f32(p+4*i);if(!isfinite(d.yaw[k][i])||fabsf(d.yaw[k][i])>100)return 0;}
        d.blend[k]=pe_f32(p+12);d.rear_scale[k]=pe_f32(p+16);
        if(!(d.blend[k]>=0&&d.blend[k]<=1)||!(d.rear_scale[k]>0&&d.rear_scale[k]<=10))return 0;
        for(int i=0;i<22;i++){d.profile[k][i]=pe_f32(p+20+4*i);if(!isfinite(d.profile[k][i])||fabsf(d.profile[k][i])>10)return 0;}
        for(int i=2;i<6;i++)if(d.profile[k][i]<=0||d.profile[k][i+11]<=0)return 0;
        for(int i=7;i<11;i++)if(d.profile[k][i]<0||d.profile[k][i+11]<0)return 0;
    }
    if(!drift_read_curve(exe,n,0x7e9ec4,&d.counter)||!drift_read_curve(exe,n,0x7fc910,&d.rear))return 0;
    p=pe_at(exe,n,0x783ae8,4);if(!p)return 0;d.rate_scale=pe_f32(p);
    if(!(d.rate_scale>0&&d.rate_scale<1000))return 0;
    /* Static initialization writes seven (angle,value) knots with C7 05 stores.
     * Read immediates, checking every destination rather than executing code. */
    for(int k=0;k<2;k++)for(int i=0;i<14;i++) {
        uint32_t dest=(k?0x86b5e8:0x86b5b0)+4*i;
        p=pe_at(exe,n,(k?0x77dfb0:0x77e040)+10*i,10);
        if(!p||p[0]!=0xc7||p[1]!=5||pe_u32(p+2)!=dest)return 0;
        float v=pe_f32(p+6);if(!isfinite(v)||v<0||v>4)return 0;
        d.yaw_curve[k][i/2][i%2]=v;
        if(!(i%2)&&i&&v<=d.yaw_curve[k][i/2-1][0])return 0;
    }
    d.loaded=1;*out=d;return 1;
}
/* For a protected executable. These are our own round numbers, not the original's: one set for rear drive and
 * one for the rest, fitted to how two cars slide in the running game (docs/parity/DRIFT-DRIVE.md).
 * Upgrades do not change them. */
static inline void drift_drive_builtin(DriftDriveData *out) {
    DriftDriveData d={0};
    for(int k=0;k<3;k++) {
        const int rear=k==2;                  /* DRV_CLASS_C */
        const float front_grip=1.05f,rear_grip=rear?1.06f:.96f,slide=1.07f;
        for(int e=0;e<2;e++) {
            float *p=d.profile[k]+11*e;
            p[1]=rear?0:.04f;                 /* drive moved to the rear */
            p[2]=p[3]=p[5]=1;p[4]=.94f;       /* aero, mass, turning inertia */
            p[7]=front_grip;p[8]=rear_grip;p[9]=front_grip*slide;p[10]=rear_grip*slide;
        }
        for(int e=0;e<3;e++)d.yaw[k][e]=.25f;
        d.rear_scale[k]=1;
    }
    static const float bump[7]={0,.5f,.87f,1,.87f,.5f,0};
    for(int k=0;k<2;k++)for(int i=0;i<7;i++){d.yaw_curve[k][i][0]=i/6.0f;d.yaw_curve[k][i][1]=bump[i];}
    d.rate_scale=148;
    d.counter=d.rear=(DriftCurve){.count=2,.step=1,.value={1,1}};
    d.loaded=1;*out=d;
}
static inline float drift_yaw_curve(const DriftDriveData *d,int type_two,float x) {
    const float (*p)[2]=d->yaw_curve[!!type_two];
    if(x<=p[0][0])return p[0][1];
    for(int i=1;i<7;i++)if(x<p[i][0])return p[i-1][1]+(p[i][1]-p[i-1][1])*(x-p[i-1][0])/(p[i][0]-p[i-1][0]);
    return p[6][1];
}
#endif

#include "../src/tune_range.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static void eq(float a,float b) { assert(fabsf(a-b)<0.0001f); }
static void put(unsigned char *r,unsigned off,float x) { memcpy(r+0x110+off,&x,4); }
int main(void) {
    CdTuneDesc d={0,1,0,0,-.2f,.3f}; float l,h;
    assert(tune_range_apply(&d,1,3,2,&l,&h)); eq(l,1); eq(h,2.3f);
    d.id=3; assert(tune_range_apply(&d,1,3,2,&l,&h)); eq(l,1.7f); eq(h,3);
    d.rule=1; assert(tune_range_apply(&d,1,3,2,&l,&h)); eq(l,1.8f); eq(h,2.3f);
    d.rule=2; assert(tune_range_apply(&d,1,3,2,&l,&h)); eq(l,1.4f); eq(h,3);
    d.id=0; assert(tune_range_apply(&d,1,3,2,&l,&h)); eq(l,1); eq(h,2.6f);
    d.rule=3; assert(tune_range_apply(&d,1,3,2,&l,&h)); eq(l,1.6f); eq(h,2.6f);
    d.rule=4; assert(tune_range_apply(&d,1,3,2,&l,&h)); eq(l,-.2f); eq(h,.3f);
    unsigned char row[0x890]={0}; TuneBaseline base={{0},{{0}}}; TuneRange out;
    put(row,0x174,10); put(row,0x194,20); put(row,0x5c4,30); put(row,0x5e4,40);
    base.scalar[0]=20; d.id=0; d.rule=2; d.a=-.2f; d.b=.1f;
    assert(tune_range_car(row,sizeof row,&base,&d,0,1,&out)); eq(out.low,4); eq(out.high,23.9f); eq(out.baseline,20);
    d.id=10; assert(!tune_range_car(row,sizeof row,&base,&d,0,1,&out));
    d.id=23; assert(!tune_range_car(row,sizeof row,&base,&d,0,1,&out));
    /* Flat captured curve: maximum power occurs at max RPM, so at the
     * last point the envelope is capped to the captured value. */
    d.id=24; d.rule=1; d.a=-.5f; d.b=.5f;
    for (unsigned i=0;i<9;i++) { put(row,0x224+4*i,1); put(row,0x510+4*i,2); base.curve[1][i]=1; }
    assert(tune_curve_range(row,sizeof row,&base,&d,8,1000,7000,&out));
    eq(out.car_high,1); eq(out.low,.5f); eq(out.high,1);
    assert(tune_curve_range(row,sizeof row,&base,&d,0,1000,7000,&out));
    eq(out.car_high,2.5f); eq(out.high,1.5f);
    assert(!tune_curve_range(row,sizeof row,&base,&d,9,1000,7000,&out));
    assert(!tune_curve_range(row,sizeof row,&base,&d,0,0,7000,&out));
    float curve[9]={1,1,1,1,1,1,1,1,1};
    float target=tune_curve_sum(curve);
    curve[0]+=0.9f; tune_curve_correct(curve,target);
    eq(curve[0],1.8f); for(int i=1;i<9;i++) eq(curve[i],.9f);
    eq(tune_curve_sum(curve),target);
    curve[0]+=0.0005f; float before=curve[0];
    tune_curve_correct(curve,tune_curve_sum(curve)-0.0005f); assert(curve[0]==before);
    float primary[9]={10,20,30}, secondary[9]={2,3,4};
    assert(tune_curve_set(primary,secondary,23,1,25,5,12));
    eq(primary[1],15); eq(secondary[1],3); eq(primary[0],10); eq(primary[2],30);
    assert(tune_curve_set(primary,secondary,24,1,1,2,8));
    eq(primary[1],14); eq(secondary[1],2); eq(primary[1]-secondary[1],12);
    /* Retail returns before clamping when the raw request equals the old value. */
    assert(tune_curve_set(primary,secondary,24,1,2,4,8)); eq(secondary[1],2);
    assert(!tune_curve_set(primary,secondary,23,9,0,0,1));
    assert(!tune_curve_set(primary,secondary,22,0,0,0,1));
    eq(primary[1],14);
    {
        float p[9],s[9]={0},low[9],high[9],baseline[9];
        const float weights[9]={.25f,.25f,-.25f,-.25f,-.25f,-.25f,-.25f,-.25f,0};
        for(int i=0;i<9;i++){p[i]=baseline[i]=1;low[i]=0;high[i]=2;}
        assert(tune_curve_propagate(p,s,23,4,1.4f,low,high,weights));
        eq(p[4],1.4f);eq(p[3],1.1f);eq(p[5],1.1f);
        for(int i=0;i<9;i++)if(i!=3 && i!=4 && i!=5)eq(p[i],.9f);
        uint8_t bytes[9];
        assert(tune_curve_export(p,s,23,baseline,low,high,bytes));
        assert(bytes[4]==120 && bytes[3]==105 && bytes[5]==105 && bytes[0]==95);

        for(int i=0;i<9;i++)p[i]=1;
        assert(tune_curve_propagate(p,s,23,0,1.4f,low,high,weights));
        eq(p[1],1.1f);eq(p[2],1.1f);eq(p[8],.9f);
        for(int i=0;i<9;i++)p[i]=1;
        assert(tune_curve_propagate(p,s,23,4,.6f,low,high,weights));
        eq(p[4],.6f);eq(p[3],.9f);eq(p[5],.9f);eq(p[0],1.1f);

        for(int i=0;i<9;i++){p[i]=1;s[i]=0;high[i]=2;}
        high[4]=1.2f;
        assert(tune_curve_propagate(p,s,23,4,3,low,high,weights));
        eq(p[4],1.2f);eq(p[3],1.5f);eq(p[5],1.5f);eq(p[0],.5f);

        float zero[9]={0};
        for(int i=0;i<9;i++){p[i]=1.5f;s[i]=.5f;high[i]=2;}
        assert(tune_curve_propagate(p,s,24,4,1,low,high,zero));
        eq(s[4],1);eq(s[3],0); /* Revisit and use the residual after nine weights. */
        for(int i=0;i<9;i++)eq(p[i]-s[i],1);
        for(int i=0;i<9;i++){p[i]=1;s[i]=0;low[i]=high[i]=1;}
        low[4]=0;high[4]=2;
        assert(tune_curve_propagate(p,s,23,4,1.4f,low,high,weights));
        eq(p[4],1.4f);for(int i=0;i<9;i++)if(i!=4)eq(p[i],1);
        float before_p[9],before_s[9];memcpy(before_p,p,sizeof p);memcpy(before_s,s,sizeof s);
        low[0]=0;high[0]=-1;
        assert(!tune_curve_propagate(p,s,24,4,1,low,high,weights));
        assert(!memcmp(p,before_p,sizeof p) && !memcmp(s,before_s,sizeof s));
        memset(bytes,17,sizeof bytes);
        assert(!tune_curve_export(p,s,24,baseline,low,high,bytes) && bytes[0]==17);
    }
    puts("tune range tests passed"); return 0;
}

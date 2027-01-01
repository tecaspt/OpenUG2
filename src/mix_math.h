/* Installed mixer controls. Gains use Q15, levels use hundredths of a dB. */
#ifndef OPENUG2_MIX_MATH_H
#define OPENUG2_MIX_MATH_H
#include <math.h>

static inline float mix_unit(float x) {
    return isfinite(x) ? fminf(1, fmaxf(0,x)) : 0;
}

/* Player speed channel 3 reaches full scale at 140 mph. */
static inline int mix_speed_input(float speed_mps) {
    double mps=isfinite(speed_mps)?fabs((double)speed_mps):0;
    return (int)(32767*fmin(1,mps*2.237/140));
}

/* Nearest integer gain after applying a bank multiplier. */
static inline int mix_scale(int a,int b) {
    return (a*b+16383)/32767;
}

/* 0x467ff0 and 0x468050 use 602 hundredths per octave and a 9-bit
 * normalized logarithm. The end of an octave is an exact halving.
 * Each left shift during normalization fills the low bit with one. */
static inline int mix_q15(int db) {
    if (db>=0) return 32767;
    if (db<=-10000) return 0;
    int m=-db,r=m%602;
    int q=r==601 ? 16384 : (int)(32768*pow(10.,-(r+1)/2000.));
    q>>=m/602;
    return q>=50?q:0;
}

static inline int mix_db(int q) {
    if (q<=0) return -10000;
    if (q>=32767) return -1;
    int octaves=0;
    while (q<16384) { q=q*2+1; octaves++; }
    int mantissa=q>>5;
    int db=(int)floor(2000*log10(mantissa/1024.));
    return (db < -602 ? -602 : db)-602*octaves;
}

/* Signed attenuation is split into an offset and a multiplier. The
 * secondary control acts on dB after the main control acts on gain. */
static inline int mix_modifier(int amount,int primary,int secondary) {
    int a=amount<0?-amount:amount;
    int q=32767-(((32767-primary)*(32767-mix_q15(-a)))>>15);
    int scaled=((amount>0?amount:0)+mix_db(q))*secondary;
    return scaled<0?-((-scaled+32767)/32768):scaled/32768;
}

/* A quarter turn spans 511 equal intervals. Compute the two required
 * endpoints directly and interpolate with the mixer's masked fraction. */
static inline int mix_quarter(unsigned i) {
    return i<511 ? (int)(32767.*cos(i*(1.5707963267948966/511.))) : 0;
}

static inline int mix_curve_sample(int kind,int q) {
    if (q<0) q=0;
    if (q>32767) q=32767;
    unsigned i=(unsigned)q>>6;
    int w=(q&30)*512+1023;
    int a,b;
    if (kind==0 || kind==2) {
        a=mix_quarter(i);
        b=mix_quarter(i+1);
    } else if (kind==4 || kind==6) {
        a=32767-mix_quarter(511-i);
        b=32767-mix_quarter(512-i);
    } else return 0;
    int level=(a*(32768-w)+b*w)>>15;
    return kind==2 || kind==6 ? (level*level)>>15 : level;
}

static inline int mix_master_input(float master,float effects) {
    master=mix_unit(master);
    effects=mix_unit(effects);
    int q=32767-(int)(32767.*master);
    float curve=mix_curve_sample(0,q)*(1.f/32767.f);
    return (int)(32767.*(1.-(double)master*effects*curve));
}
#endif

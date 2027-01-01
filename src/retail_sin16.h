#ifndef RETAIL_SIN16_H
#define RETAIL_SIN16_H
#include <math.h>

/* Retail 16-bit-angle sine: 0x43c350 converts radians to a 16-bit phase and
 * 0x43c2b0 folds it into +-pi/2 before the four polynomial terms. */
static inline float retail_sin16_units(unsigned angle)
{
    angle&=65535u;
    float x=angle*9.58738019107841e-5f,sign=1.f;
    if(x>=4.71238899230957f)x-=6.2831854820251465f;
    else if(x>=1.5707963705062866f){x-=3.1415927410125732f;sign=-1.f;}
    float x2=x*x;
    return sign*x*(1.f+x2*(-.1666666716f+x2*(.0083333338f+
                                          x2*(-.0001984127f+x2*.000002755732f))));
}
static inline float retail_sin16(double phase)
{
    unsigned angle=(unsigned)(int)trunc(fmod(phase*10430.3779296875,65536.0));
    return retail_sin16_units(angle);
}
#endif

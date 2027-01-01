/* Race times and gaps as text, shared by the race display and the results. */
#ifndef OPENUG2_RACE_CLOCK_H
#define OPENUG2_RACE_CLOCK_H
#include <math.h>
#include <stdio.h>
#include <string.h>
static inline int race_clock_text(double seconds,int signed_gap,char out[64]) {
    out[0]=0;
    if(!isfinite(seconds)||fabs(seconds)>=360000)return 0;
    unsigned cs=(unsigned)floor(fabs(seconds)*4000+.5)/40;
    const char *sign=signed_gap?(seconds<0?"-":"+"):"";
    if(cs<6000)snprintf(out,64,"%s%u.%02u",sign,cs/100,cs%100);
    else if(cs<360000)snprintf(out,64,"%s%u:%02u.%02u",sign,cs/6000,cs/100%60,cs%100);
    else snprintf(out,64,"%s%uh:%02u:%02u",sign,cs/360000,cs/6000%60,cs/100%60);   /* seen as 4h:36:10 */
    return 1;
}
/* A signed time whose first number has two digits gives up its last one: +7.13, +11.1 (0x576e86). */
static inline int race_split_text(double seconds,char out[64]) {
    if(!race_clock_text(seconds,1,out))return 0;
    if(out[1]>='0'&&out[1]<='9'&&out[2]>='0'&&out[2]<='9')out[strlen(out)-1]=0;
    return 1;
}
#endif

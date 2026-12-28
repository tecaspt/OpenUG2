#ifndef OPENUG2_OUTRUN_TEXT_H
#define OPENUG2_OUTRUN_TEXT_H
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* Language keys and formatting for the single-player encounter. */
static inline uint32_t outrun_start_key(int leading) {
    return leading ? 0x783202b0u : 0x18b97380u;
}
static inline uint32_t outrun_lead_key(int leading) {
    return leading ? 0xbfd1936fu : 0x9b2af3c7u;
}
static inline int outrun_result_text(char *out,size_t cap,int won,int reward_present,
                                    const char *result,const char *time_label,
                                    const char *time,const char *reward_label,
                                    const char *reward) {
    if(!out || !cap)return 0;
    out[0]=0;
    if(!result || !*result || !time_label || !*time_label || !time || !*time)return 0;
    int n;
    if(won && reward_present && reward_label && *reward_label && reward && *reward)
        n=snprintf(out,cap,"%s\n%s %s\n%s %s",result,time_label,time,reward_label,reward);
    else n=snprintf(out,cap,"%s\n%s %s",result,time_label,time);
    if(n<0 || (size_t)n>=cap){out[0]=0;return 0;}
    return 1;
}
#endif

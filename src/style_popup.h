#ifndef OPENUG2_STYLE_POPUP_H
#define OPENUG2_STYLE_POPUP_H
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "ugui/ugui_core.h"

static inline const char *style_popup_caption(const UgStrTab *language,uint32_t key) {
    return ug_strtab_or(language,key,"");
}

enum { STYLE_POPUP_CAPACITY=39 };
typedef struct {
    int row,score,multiplier,phase,timed,award;
    double updated;
} StylePopupEntry;
typedef struct { StylePopupEntry entry[STYLE_POPUP_CAPACITY]; int count; } StylePopupQueue;
static inline int style_popup_find(const StylePopupQueue *q,int row) {
    for(int i=0;i<q->count;i++)if(q->entry[i].row==row)return i;
    return -1;
}
static inline int style_popup_feed(StylePopupQueue *q,int row,int score,int multiplier,
                                   int phase,int timed,double now) {
    if(!q || row<0 || row>=STYLE_POPUP_CAPACITY || phase<1 || phase>4 || !isfinite(now))return 0;
    int i=style_popup_find(q,row);
    if(i<0){
        if(phase!=1 || q->count>=STYLE_POPUP_CAPACITY)return 0;
        i=score<=0?q->count:0;
        if(i<q->count)memmove(q->entry+1,q->entry,(size_t)q->count*sizeof q->entry[0]);
        q->count++;q->entry[i]=(StylePopupEntry){.row=row};
    }
    StylePopupEntry *e=q->entry+i;
    e->score=score;e->multiplier=multiplier;e->phase=phase;e->timed=!!timed;e->updated=now;
    return 1;
}
static inline int style_popup_select(StylePopupQueue *q,double now,int split,int busy,int timed,StylePopupEntry *out) {
    if(!q || !out || !isfinite(now))return 0;
    for(int i=0;i<q->count;) {
        double age=now-q->entry[i].updated;
        if(age<0 || age>(split?500.0:1000.0)){
            q->count--;memmove(q->entry+i,q->entry+i+1,(size_t)(q->count-i)*sizeof q->entry[0]);
        }else i++;
    }
    if(busy || !q->count)return 0;
    int selected=timed?0:-1;
    for(int i=0;i<q->count;i++)if(!q->entry[i].timed){selected=i;break;}
    if(selected<0)return 0;
    *out=q->entry[selected];q->count--;
    memmove(q->entry+selected,q->entry+selected+1,(size_t)(q->count-selected)*sizeof q->entry[0]);
    return 1;
}
static inline int style_popup_take(StylePopupQueue *q,double now,int split,int busy,StylePopupEntry *out) {
    return style_popup_select(q,now,split,busy,1,out);
}
static inline void style_popup_format(char *out,size_t cap,int score,int multiplier,int crash) {
    if(!out || !cap)return;
    if(multiplier<1)multiplier=1;
    int base=score/multiplier;
    if(multiplier>1)snprintf(out,cap,"%s%dx%d",score>0&&!crash?"+":"",base,multiplier);
    else snprintf(out,cap,"%s%d",score>0&&!crash?"+":"",base);
}
#endif

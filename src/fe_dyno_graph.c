#include "fe_dyno_graph.h"
#include <math.h>
#include <string.h>
#include <stddef.h>
/* 0x5b2c00's bounded propagation across neighboring points. */
static int graph_propagate(float value[9], const float lo[9], const float hi[9], int point, float target) {
    /* The ninth table word is 0x00000003, a subnormal float. It still
     * advances the visitation order even when its product rounds to zero. */
    static const float weight[9] = {.25f,.25f,-.25f,-.25f,-.25f,-.25f,-.25f,-.25f,0x1.8p-148f};
    if (!value || !lo || !hi || point < 0 || point >= 9 || !isfinite(target)) return 0;
    for (int i=0;i<9;i++) if (!isfinite(value[i]) || !isfinite(lo[i]) || !isfinite(hi[i]) || lo[i]>hi[i]) return 0;
    float old=value[point];
    float chosen=fmaxf(lo[point],fminf(hi[point],target));
    float delta=chosen-old;
    if (delta==0) return 0;
    value[point]=chosen;
    float residual=delta;
    int offset=0, step=0;
    while (step<20 && fabsf(residual)>1e-7f) {
        float change = step<9 ? delta*weight[step] : -residual;
        if ((residual>0 && change < -residual) || (residual<0 && change > -residual)) change=-residual;
        offset=-offset;
        if (offset>=0 && ++offset>=9) offset=1;
        int i=point+offset;
        if (i<0 || i>=9) continue;
        float next=fmaxf(lo[i],fminf(hi[i],value[i]+change));
        residual+=(next-value[i]);
        value[i]=next;
        step++;
    }
    return 1;
}

int fe_dyno_graph_configure(FeDynoGraph *g, const float base[9], const float low[9],
                            const float high[9], const float value[9]) {
    if (!g) return 0;
    memset(g,0,sizeof *g);
    if (!base || !low || !high || !value) return 0;
    for(int i=0;i<9;i++)
        if(!isfinite(base[i]) || !isfinite(low[i]) || !isfinite(high[i]) || !isfinite(value[i]) ||
           !(high[i]>low[i]) || !isfinite(high[i]-low[i])) return 0;
    memcpy(g->base,base,sizeof g->base); memcpy(g->low,low,sizeof g->low);
    memcpy(g->high,high,sizeof g->high); memcpy(g->value,value,sizeof g->value);
    memcpy(g->display,value,sizeof g->display);
    g->valid=1; return 1;
}
void fe_dyno_graph_load(FeDynoGraph *g, const uint8_t bytes[9]) {
    if (!g || !g->valid || !bytes) return;
    for (int i=0;i<9;i++)
        g->display[i]=g->base[i]+((float)bytes[i]-100.f)*.01f*(g->high[i]-g->low[i]);
}
int fe_dyno_graph_step(FeDynoGraph *g, int point, int direction, uint8_t bytes[9]) {
    if (!g || !g->valid || !bytes || !direction || point<0 || point>=9) return 0;
    float width=g->high[point]-g->low[point];
    float target=fmaxf(g->low[point],fminf(g->high[point],g->display[point]+(direction<0?-.1f:.1f)*width));
    if(!graph_propagate(g->value,g->low,g->high,point,target)) return 0;
    for(int i=0;i<9;i++) {
        float physical=fmaxf(g->low[i], fminf(g->high[i], g->value[i]));
        float x=100.f+100.f*(physical-g->base[i])/(g->high[i]-g->low[i]);
        bytes[i]=(uint8_t)floorf(fmaxf(0.f,fminf(200.f,x))+.5f);
    }
    fe_dyno_graph_load(g,bytes);
    return 1;
}

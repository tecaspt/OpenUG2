#include "flight_rec.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static struct { FILE *f; char buf[65536]; size_t used; long written; int full; double now, flushed; long second[8]; } R;

int fr_on(void) { return R.f!=NULL; }
int fr_open(const char *path) {
    char prev[1100];
    if (R.f || !path || !*path || snprintf(prev,sizeof prev,"%s.prev",path)>=(int)sizeof prev) return 0;
    remove(prev); rename(path,prev);
    FILE *f=fopen(path,"wb"); if(!f) return 0;
    memset(&R,0,sizeof R); R.f=f;
    for(int i=0;i<8;i++) R.second[i]=-1;
    return 1;
}
void fr_flush(void) {
    if(!R.f) return;
    if(R.used && fwrite(R.buf,1,R.used,R.f)!=R.used) R.full=1;
    R.written+=(long)R.used; R.used=0; R.flushed=R.now; fflush(R.f);
}
void fr_close(void) { if(R.f) { fr_flush(); fclose(R.f); R.f=NULL; } }
void fr_line(char tag,const char *fmt,...) {
    char line[512]; va_list ap;
    if(!R.f || R.full) return;
    int n=snprintf(line,sizeof line,"%.2f\t%c\t",R.now,tag);
    va_start(ap,fmt); int m=vsnprintf(line+n,sizeof line-(size_t)n-1,fmt,ap); va_end(ap);
    if(m<0) return;
    n+=m; if(n>(int)sizeof line-2) n=(int)sizeof line-2;
    line[n++]='\n';
    if(R.written+(long)R.used+n>FR_CAP) { R.full=1; fr_flush(); return; }
    if(R.used+(size_t)n>sizeof R.buf) fr_flush();
    memcpy(R.buf+R.used,line,(size_t)n); R.used+=(size_t)n;
}
void fr_frame(double seconds) { if(!R.f) return; R.now=seconds; if(seconds-R.flushed>=2.0) fr_flush(); }
int fr_changed(FrWatch *w,const float *v,int n,float rel,float abs_min) {
    if(n>FR_WATCH_MAX) n=FR_WATCH_MAX;
    int hit=w->n!=n;
    for(int i=0;i<n;i++) {
        float d=fabsf(v[i]-w->v[i]);
        if(d>abs_min && d>rel*fmaxf(fabsf(v[i]),fabsf(w->v[i]))) hit=1;
        w->v[i]=v[i];
    }
    w->n=n; return hit;
}
int fr_every_second(int slot) {
    if(!R.f || slot<0 || slot>7) return 0;
    long s=(long)R.now; if(s==R.second[slot]) return 0;
    R.second[slot]=s; return 1;
}

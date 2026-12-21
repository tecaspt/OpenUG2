#include "render.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
/* Project a world point through the retail projector; uv in [0,1] inside the beam. */
static int project(const float o[3],const float f[3],const float r[3],const float s[4],
                   const float p[3],float uv[2],float *depth){
    float up[3]={r[1]*f[2]-r[2]*f[1],r[2]*f[0]-r[0]*f[2],r[0]*f[1]-r[1]*f[0]};
    float d[3]={p[0]-o[0],p[1]-o[1],p[2]-o[2]};
    float t=d[0]*f[0]+d[1]*f[1]+d[2]*f[2];
    *depth=t;
    if(t<=1e-6f)return 0;
    uv[0]=0.5f+s[0]*(d[0]*r[0]+d[1]*r[1]+d[2]*r[2])/t;
    uv[1]=0.5f+s[1]*(d[0]*up[0]+d[1]*up[1]+d[2]*up[2])/t;
    return 1;
}
int main(void){
    const float model[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    const float pos[3]={0,0,0.5f};
    float o[3],f[3],r[3],s[4],uv[2],depth;
    render_headlight_projector(pos,model,o,f,r,s);
    assert(fabsf(o[2]-1.25f)<1e-5f && o[0]==0 && o[1]==0);   /* +0.75 along model up */
    assert(f[0]>0 && f[2]<0 && fabsf(f[0]*f[0]+f[1]*f[1]+f[2]*f[2]-1)<1e-5f);
    assert(fabsf(r[2])<1e-6f && fabsf(r[1]+1)<1e-5f);
    assert(s[2]==1.0f && s[3]==100.0f && s[0]>0 && s[1]>0);
    /* road point straight ahead */
    const float ahead[3]={10,0,0};
    assert(project(o,f,r,s,ahead,uv,&depth));
    assert(depth>0 && uv[0]>=0 && uv[0]<=1 && uv[1]>=0 && uv[1]<=1);
    assert(fabsf(uv[0]-0.5f)<1e-5f);
    /* road point behind */
    const float behind[3]={-10,0,0};
    int ok=project(o,f,r,s,behind,uv,&depth);
    assert(!ok && depth<0);
    /* footprint corners project back to the uv corners with (lower rays hit the road ahead; upper rays may miss it) */
    float c[4][3],dp[4];
    assert(render_headlight_footprint(o,f,r,s,0.0f,c,dp));
    for(int k=0;k<4;k++){
        float d2;
        if(k&2) assert(dp[k]<0 || dp[k]>0); /* upper rays may rise above the road plane */
        if(!(k&2)) assert(dp[k]>0);
        if(dp[k]<=0) continue;
        assert(project(o,f,r,s,c[k],uv,&d2));
        assert(fabsf(uv[0]-((k&1)?1.f:0.f))<1e-3f && fabsf(uv[1]-((k&2)?1.f:0.f))<1e-3f);
    }
    puts("headlight_projector_test: ok");
    return 0;
}

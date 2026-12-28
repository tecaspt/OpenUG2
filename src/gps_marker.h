/* gps_marker.h -- the 3D GPS guidance arrow (M9 U4, AMEND-M9 "GPS marker").
 *
 * Retail guides the player with a solid arrow floating above the road in
 * front of the car [observed]. The solid ships as the object MARKER_GPS_AID in
 * GLOBAL/InGameCommon.bun: two material ranges over one 158-vertex pool, a
 * dark-blue core and a light-blue shell. The core uses its opaque arrow atlas;
 * the rim uses an additive horizontal light band [data]. The generic world
 * loader's unresolved-slot fallback assigned that band to both ranges; this
 * loader recovers each range's recorded slot. Prelight supplies the face blue
 * [data]. Channel gains match the stills [observed]; pass/lighting interpretation
 * and intermediate turning poses remain [inferred]. Source bytes stay intact.
 *
 * The solid is authored pointing DOWN (tip at -Z of its own frame, the flat
 * faces along +-Y) [data]. The fitted pose raises it far above/ahead of the
 * car; local-X pitch adjusts tilt and flattens for side bearings. Two stills
 * constrain straight/turn screen bounds [observed], but cannot identify unique
 * metric placement, interpolation or bob [inferred].
 * See GPS-ARROW.md for the calibration assumptions and remaining captures.
 *
 * Header-only, static functions. The GPU half needs render.h (SDL/RHI); a GL-
 * free tool defines GPS_MARKER_NO_GPU before including this and gets the
 * geometry loader and the pose math only. */
#ifndef OPENUG2_GPS_MARKER_H
#define OPENUG2_GPS_MARKER_H

#include "nfsu2.h"
#include <math.h>
#include <errno.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GPS_MARKER_BUNDLE        "GLOBAL/InGameCommon.bun"
#define GPS_MARKER_SOLID         "MARKER_GPS_AID"     /* [data] */
#define GPS_MARKER_AHEAD_M       7.72353f /* captured camera-forward depth */
#define GPS_MARKER_HEIGHT_M      2.49087f /* captured camera-up offset */
#define GPS_MARKER_PITCH_DEG      0.0f
#define GPS_MARKER_SCALE         1.0f /* captured transform basis length */
/* [observed] Side-view framing fit; metric offsets/interpolation are inferred. */

/* Route guidance tuning [inferred]: metres and seconds. */
/* Retail aims at the route point max(100 m, 1.5 x speed in m/s) ahead (0x40a2a0, 0x5f3d59-0x5f3d7d). */
#define GPS_LOOKAHEAD_M 100.0f
#define GPS_LOOKAHEAD_SECONDS 1.5f
#define GPS_OFF_ROUTE_M 30.0f
#define GPS_OFF_ROUTE_SECONDS 1.5f
#define GPS_RETRY_MOVE_M 30.0f

typedef struct {
    int segment, bearing_valid;
    float fraction, bearing, off_seconds, solve_x, solve_y;
    float speed;   /* m/s, for the lookahead; 0 gives the minimum */
} GpsRouteState;

typedef struct { float x, y, distance, remaining; int segment; } GpsRouteSample;

/* Project on all segments for deviation, but never retreat along the route.
   Degenerate links are harmless; paths with invalid indices fail closed. */
static int gps_route_sample(GpsRouteState *s,const float *xy,int nn,const int *path,int count,
                            float x,float y,GpsRouteSample *out) {
    if (!s || !xy || !path || !out || count<2) return 0;
    for(int i=0;i<count;i++) if(path[i]<0 || path[i]>=nn) return 0;
    float nearest=1e30f,best=1e30f,bt=0; int bi=s->segment;
    if(bi<0 || bi>=count-1) bi=0;
    for(int i=0;i<count-1;i++) {
        int a=path[i]*2,b=path[i+1]*2;
        float dx=xy[b]-xy[a],dy=xy[b+1]-xy[a+1],len2=dx*dx+dy*dy;
        float t=len2>1e-8f?((x-xy[a])*dx+(y-xy[a+1])*dy)/len2:0;
        t=fmaxf(0,fminf(1,t));
        float ex=x-(xy[a]+t*dx),ey=y-(xy[a+1]+t*dy),d=ex*ex+ey*ey;
        if(d<nearest) nearest=d;
        if(i<s->segment) continue;
        if(i==s->segment && t<s->fraction) t=s->fraction;
        ex=x-(xy[a]+t*dx);ey=y-(xy[a+1]+t*dy);d=ex*ex+ey*ey;
        if(d<best) {best=d;bi=i;bt=t;}
    }
    s->segment=bi;s->fraction=bt;
    int a=path[bi]*2,b=path[bi+1]*2;
    float px=xy[a]+bt*(xy[b]-xy[a]),py=xy[a+1]+bt*(xy[b+1]-xy[a+1]);
    float left=fmaxf(GPS_LOOKAHEAD_M,GPS_LOOKAHEAD_SECONDS*fabsf(s->speed)),remaining=0,tx=px,ty=py; int picked=0;
    for(int i=bi;i<count-1;i++) {
        int end=path[i+1]*2; float dx=xy[end]-px,dy=xy[end+1]-py,len=sqrtf(dx*dx+dy*dy);
        remaining+=len;
        if(!picked && len>1e-6f && left<=len) {tx=px+dx*left/len;ty=py+dy*left/len;picked=1;}
        if(!picked) {left-=len;tx=xy[end];ty=xy[end+1];}
        px=xy[end];py=xy[end+1];
    }
    *out=(GpsRouteSample){tx,ty,sqrtf(nearest),remaining,bi}; return 1;
}

/* Owner retail observation, 2026-12-21, build 27 feedback item 6:
   the arrow snaps to the new direction after a reroute. */
static float gps_route_bearing(GpsRouteState *s,float target,float dt) {
    (void)dt;
    s->bearing=target; s->bearing_valid=1;
    return target;
}

/* CPU geometry: only the MARKER_GPS_AID ranges, recentred on their joint
   bounding box so the pose places the arrow's middle. */
typedef struct {
    N2Scene  scene;
    float    bb_min[3], bb_max[3];   /* source bounds, before recentring */
    int      tris;
    uint32_t texkey;                 /* first range's diffuse key, 0 if none */
} GpsMarkerGeom;

static void gps_marker_geom_free(GpsMarkerGeom *g) {
    if (!g) return;
    n2_free_scene(&g->scene);
    memset(g, 0, sizeof *g);
}

/* The generic world loader substitutes its last resolved texture when no
   pack-key set is supplied. Recover this solid's exact range/slot bindings. */
static int gps_marker_bind_ranges(GpsMarkerGeom *g,const uint32_t *slots,int ns,
        const N2Sub *ranges,int nr) {
    if(!g || !slots || !ranges || !g->scene.meshes || nr!=g->scene.count || nr<=0 || ns<=0)return 0;
    uint32_t chain=0;
    for(int i=0;i<nr;i++) {
        if(ranges[i].mat>=(uint32_t)ns || !slots[ranges[i].mat] ||
           ranges[i].count!=(uint32_t)g->scene.meshes[i].nidx || ranges[i].start!=chain)return 0;
        if(ranges[i].count>UINT32_MAX-chain)return 0;
        chain+=ranges[i].count;
    }
    for(int i=0;i<nr;i++)g->scene.meshes[i].texkey=slots[ranges[i].mat];
    return 1;
}
typedef struct { GpsMarkerGeom *g; int matches,valid; } GpsMarkerBindings;
static int gps_marker_bind_chunk(const unsigned char *data,uint32_t tag,long beg,long end,void *context) {
    GpsMarkerBindings *b=context;
    if(tag!=0x80134010u)return (tag>>28)==8;
    char name[128];n2_mesh_name(data,beg,end,name,sizeof name);
    if(strcmp(name,GPS_MARKER_SOLID))return 0;
    b->matches++;uint32_t slots[64];N2Sub ranges[64];
    int ns=n2_mesh_texslots(data,beg,end,slots,64),nr=n2_mesh_submeshes(data,beg,end,ranges,64);
    b->valid=gps_marker_bind_ranges(b->g,slots,ns,ranges,nr);return 0;
}

/* Extract the solid from the bundle bytes. Returns the triangle count, 0 when
   the solid is absent (scene left empty). */
static int gps_marker_geom_from_bundle(const unsigned char *data, long len, GpsMarkerGeom *g) {
    memset(g, 0, sizeof *g);
    N2Scene all;
    n2_load_scene(data, len, &all, NULL, 0);
    for (int a = 0; a < 3; a++) { g->bb_min[a] = 1e30f; g->bb_max[a] = -1e30f; }
    for (int i = 0; i < all.count; i++) {
        N2Mesh *m = &all.meshes[i];
        if (strcmp(m->sname, GPS_MARKER_SOLID) || m->nidx < 3 || m->nverts < 3) continue;
        if (g->scene.count == g->scene.cap) {
            int cap = g->scene.cap ? g->scene.cap * 2 : 4;
            N2Mesh *grown = (N2Mesh *)realloc(g->scene.meshes, (size_t)cap * sizeof *grown);
            if (!grown) break;
            g->scene.meshes = grown; g->scene.cap = cap;
        }
        g->scene.meshes[g->scene.count++] = *m;   /* takes ownership of the buffers */
        memset(m, 0, sizeof *m);
    }
    n2_free_scene(&all);
    for (int i = 0; i < g->scene.count; i++) {
        const N2Mesh *m = &g->scene.meshes[i];
        if (!g->texkey) g->texkey = m->texkey;
        g->tris += m->nidx / 3;
        for (int k = 0; k < m->nidx; k++) {
            const float *p = m->verts + (size_t)m->idx[k] * 5;
            for (int a = 0; a < 3; a++) {
                if (p[a] < g->bb_min[a]) g->bb_min[a] = p[a];
                if (p[a] > g->bb_max[a]) g->bb_max[a] = p[a];
            }
        }
    }
    if (!g->tris) { gps_marker_geom_free(g); return 0; }
    GpsMarkerBindings bindings={g,0,0};
    asset_chunks_walk(data,0,len,gps_marker_bind_chunk,&bindings);
    if(bindings.matches!=1 || !bindings.valid){gps_marker_geom_free(g);return 0;}
    g->texkey=g->scene.meshes[0].texkey;
    /* Captured runtime vertices retain source X/Z and centre Y. */
    float center_y = 0.5f * (g->bb_min[1] + g->bb_max[1]);
    for (int i = 0; i < g->scene.count; i++) {
        N2Mesh *m = &g->scene.meshes[i];
        for (int k = 0; k < m->nverts; k++)
            m->verts[k * 5 + 1] -= center_y;
    }
    return g->tris;
}

/* [inferred] Two-range material identity: the darker prelight range is the
   blue core, the brighter one its rim. Reject absent/ambiguous source colours. */
static int gps_marker_core_range(const GpsMarkerGeom *g) {
    if(!g || g->scene.count!=2 || !g->scene.meshes)return -1;
    double light[2]={0};
    for(int i=0;i<2;i++) {
        const N2Mesh *m=g->scene.meshes+i;
        if(!m->vcol || !m->idx || m->nidx<=0 || m->nverts<=0)return -1;
        for(int j=0;j<m->nidx;j++) {
            int n=m->idx[j];if(n>=m->nverts)return -1;
            for(int a=0;a<3;a++)light[i]+=m->vcol[n*4+a];
        }
        light[i]/=m->nidx;
    }
    if(fabs(light[0]-light[1])<1e-6)return -1;
    return light[0]<light[1]?0:1;
}

/* Reads <dataroot>/GLOBAL/InGameCommon.bun. Returns the triangle count; 0 and
   a reason on stderr when the bundle or the solid is missing. *bundle (may be
   NULL) receives the bytes for texture decoding; the caller frees them. */
static int gps_marker_geom_load(const char *dataroot, GpsMarkerGeom *g,
                                unsigned char **bundle, long *bundle_len) {
    memset(g, 0, sizeof *g);
    if (bundle) *bundle = NULL;
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dataroot ? dataroot : ".", GPS_MARKER_BUNDLE);
    long len = 0;
    unsigned char *data = n2_read_file(path, &len);
    if (!data) { fprintf(stderr, "gps_marker: cannot read %s\n", path); return 0; }
    int tris = gps_marker_geom_from_bundle(data, len, g);
    if (!tris) fprintf(stderr, "gps_marker: %s has no %s solid\n", path, GPS_MARKER_SOLID);
    if (bundle && tris) { *bundle = data; if (bundle_len) *bundle_len = len; }
    else free(data);
    return tris;
}

/* The two GPS textures contain a short authored DXT mip chain.  Keep it
   separate from the generic TPK decoder, which only returns level zero. */
typedef struct {
    int w, h, levels, authored_levels;
    unsigned char *rgba[13];
} GpsMarkerMips;

static void gps_marker_mips_free(GpsMarkerMips *m) {
    if (!m) return;
    for (int i=0;i<13;i++) free(m->rgba[i]);
    memset(m,0,sizeof *m);
}

static int gps_marker_mips_decode(const unsigned char *raw,size_t size,int w,int h,
                                  int fmt,GpsMarkerMips *out) {
    GpsMarkerMips m={0};
    if(!raw || !out || w<1 || h<1 || w>4096 || h>4096 ||
       (w&(w-1)) || (h&(h-1)) || (fmt!=1 && fmt!=3)) return 0;
    m.w=w;m.h=h;
    size_t off=0;
    int lw=w,lh=h;
    while(off<size) {
        size_t n=(size_t)((lw+3)/4)*((lh+3)/4)*(fmt==1?8u:16u);
        if(n>size-off || m.levels>=13) goto fail;
        size_t pixels=(size_t)lw*lh;
        unsigned char *rgb=malloc(pixels*3),*alpha=malloc(pixels);
        unsigned char *rgba=malloc(pixels*4);
        if(!rgb || !alpha || !rgba) {free(rgb);free(alpha);free(rgba);goto fail;}
        if(fmt==1)n2_dxt1(raw+off,lw,lh,rgb,alpha);
        else n2_dxt3(raw+off,lw,lh,rgb,alpha);
        for(size_t p=0;p<pixels;p++) {
            memcpy(rgba+4*p,rgb+3*p,3);rgba[4*p+3]=alpha[p];
        }
        free(rgb);free(alpha);m.rgba[m.levels++]=rgba;off+=n;
        if(lw==1 && lh==1) {if(off!=size)goto fail;break;}
        if(off==size)break;
        if(lw>1)lw/=2;
        if(lh>1)lh/=2;
    }
    if(!m.levels)goto fail;
    m.authored_levels=m.levels;
    /* ES2 needs a complete pyramid. Continue from the final authored level;
       this only affects minification below the original's final level. */
    while(lw>1 || lh>1) {
        int nw=lw>1?lw/2:1,nh=lh>1?lh/2:1;
        unsigned char *rgba=malloc((size_t)nw*nh*4);
        if(!rgba || m.levels>=13) {free(rgba);goto fail;}
        const unsigned char *prev=m.rgba[m.levels-1];
        for(int y=0;y<nh;y++)for(int x=0;x<nw;x++)for(int c=0;c<4;c++) {
            int sx=lw>1?2:1,sy=lh>1?2:1,sum=0;
            for(int dy=0;dy<sy;dy++)for(int dx=0;dx<sx;dx++)
                sum+=prev[((size_t)(y*sy+dy)*lw+x*sx+dx)*4+c];
            rgba[((size_t)y*nw+x)*4+c]=(unsigned char)((sum+sx*sy/2)/(sx*sy));
        }
        m.rgba[m.levels++]=rgba;lw=nw;lh=nh;
    }
    *out=m;return 1;
fail:
    gps_marker_mips_free(&m);return 0;
}

static int gps_marker_mips_from_tpk(const unsigned char *d,long len,N2Tpk t,
                                    uint32_t hash,GpsMarkerMips *out) {
    if(!d || len<0 || !out || !hash || (t.nblk && !t.blk))return 0;
    for(int b=0;b<t.nblk;b++) {
        long beg=t.blk[b].hbeg,sz=t.blk[b].hsize,base=t.blk[b].dbase;
        if(beg<0 || sz<0 || beg>len || sz>len-beg || base<0 || base>len)continue;
        for(long i=beg;i<=beg+sz-0x40;i++) {
            if(!((d[i]>='A'&&d[i]<='Z')||(d[i]>='0'&&d[i]<='9')) ||
               n2_u32(d+i+0x18)!=hash)continue;
            uint32_t off=n2_u32(d+i+0x24),bytes=n2_u32(d+i+0x2c);
            int w=d[i+0x38]|d[i+0x39]<<8,h=d[i+0x3a]|d[i+0x3b]<<8;
            int fmt=d[i+0x3e]==N2_TEXFMT_DXT1?1:d[i+0x3e]==N2_TEXFMT_DXT3?3:0;
            if((uint64_t)off+bytes>(uint64_t)(len-base))return 0;
            return gps_marker_mips_decode(d+base+off,bytes,w,h,fmt,out);
        }
    }
    return 0;
}

/* Camera-space offsets and model parameters. Positive pitch raises the authored tip;
   negative pitch lowers it. Pitch is about the marker's local right axis. */
typedef struct GpsMarkerPose { float ahead_m,height_m,pitch_deg,scale; } GpsMarkerPose;
static GpsMarkerPose gps_marker_defaults(void) {
    return (GpsMarkerPose){GPS_MARKER_AHEAD_M,GPS_MARKER_HEIGHT_M,GPS_MARKER_PITCH_DEG,GPS_MARKER_SCALE};
}

/* Atomic strict parser: exactly four finite comma-separated values. Bounds are
   calibration safeguards [inferred], not retail limits. */
static int gps_marker_parse(const char *text,GpsMarkerPose *out) {
    if (!text || !out) return 0;
    float v[4]; const char *p=text;
    for (int i=0;i<4;i++) {
        char *end; errno=0; v[i]=strtof(p,&end);
        if (end==p || errno==ERANGE || !isfinite(v[i])) return 0;
        p=end; while (isspace((unsigned char)*p)) p++;
        if (i<3) { if (*p!=',') return 0; p++; }
        else if (*p) return 0;
    }
    if (v[0]<0 || v[0]>1000 || v[1]<-1000 || v[1]>1000 ||
        v[2]<-180 || v[2]>180 || v[3]<=0 || v[3]>100) return 0;
    *out=(GpsMarkerPose){v[0],v[1],v[2],v[3]};return 1;
}
static int gps_marker_visible(int guidance,int racing,int paused,int frontend) {
    return guidance && !racing && !paused && !frontend;
}

/* Capture frame 3000: both passes are two-sided; only the core writes depth. */
static int gps_marker_pass_depth_write(int halo) { return !halo; }

/* Bearing: atan2(dy,dx), radians in world XY. The captured marker origin
   remains fixed relative to the camera; do not add a synthetic position bob. */
static void gps_marker_pose_configured(const GpsMarkerPose *cfg,const float car[3],
        float bearing,unsigned t_ms,float pos[3],float *yaw) {
    GpsMarkerPose d=gps_marker_defaults(); if (!cfg) cfg=&d;
    (void)t_ms;
    pos[0]=car[0]+cfg->ahead_m*cosf(bearing);
    pos[1]=car[1]+cfg->ahead_m*sinf(bearing);
    pos[2]=car[2]+cfg->height_m;
    *yaw=bearing;
}
static void gps_marker_pose(const float car[3],float bearing,unsigned t_ms,float pos[3],float *yaw) {
    gps_marker_pose_configured(NULL,car,bearing,t_ms,pos,yaw);
}

/* Column-major proper rotation, followed by uniform positive scale. At pitch0:
   model X=right, Y=up, Z=back, and the authored -Z tip leads [inferred]. */
static void gps_marker_model_configured(const GpsMarkerPose *cfg,const float pos[3],float yaw,float m[16]) {
    GpsMarkerPose d=gps_marker_defaults(); if (!cfg) cfg=&d;
    float c=cosf(yaw),s=sinf(yaw),k=cfg->scale;
    float p=cfg->pitch_deg*0.017453292519943295f,cp=cosf(p),sp=sinf(p);
    float out[16]={s*k,-c*k,0,0,
        -c*sp*k,-s*sp*k,cp*k,0,
        -c*cp*k,-s*cp*k,-sp*k,0,
        pos[0],pos[1],pos[2],1};
    memcpy(m,out,sizeof out);
}
static void gps_marker_model(const float pos[3],float yaw,float m[16]) {
    gps_marker_model_configured(NULL,pos,yaw,m);
}

/* Recover the camera frame from the symmetric perspective view-projection.
   Rows 0 and 1 are scaled right/up; row 3 is camera forward. */
static int gps_marker_camera_transform(const GpsMarkerPose *cfg,const float vp[16],
        float bearing,float model[16]) {
    GpsMarkerPose d=gps_marker_defaults(); if(!cfg)cfg=&d;
    float axis[3][3],offset[3],pos[3];
    const int row[3]={0,1,3};
    for(int i=0;i<3;i++) {
        float len=0;for(int j=0;j<3;j++){axis[i][j]=vp[j*4+row[i]];len+=axis[i][j]*axis[i][j];}
        len=sqrtf(len);if(!isfinite(len)||len<1e-6f)return 0;
        for(int j=0;j<3;j++)axis[i][j]/=len;
        offset[i]=vp[12+row[i]]/len;
    }
    for(int j=0;j<3;j++)pos[j]=-offset[0]*axis[0][j]-offset[1]*axis[1][j]
        -offset[2]*axis[2][j]+cfg->height_m*axis[1][j]+cfg->ahead_m*axis[2][j];
    gps_marker_model_configured(cfg,pos,bearing,model);
    return 1;
}

/* Calibration diagnostic: projected geometry bounds in drawable pixels; no
   clipping or occlusion claim. Returns0 if any vertex is behind the camera. */
static int gps_marker_project_bounds(const GpsMarkerGeom *g,const float model[16],
        const float vp[16],int w,int h,float box[4]) {
    if (!g || !model || !vp || !box || w<=0 || h<=0) return 0;
    float lo[2]={1e30f,1e30f},hi[2]={-1e30f,-1e30f};int count=0;
    for (int i=0;i<g->scene.count;i++) {
        const N2Mesh *mesh=g->scene.meshes+i;
        for (int j=0;j<mesh->nidx;j++) {
            const float *p=mesh->verts+(size_t)mesh->idx[j]*5;
            float world[4],clip[4];
            for (int a=0;a<4;a++) world[a]=model[a]*p[0]+model[4+a]*p[1]+model[8+a]*p[2]+model[12+a];
            for (int a=0;a<4;a++) clip[a]=vp[a]*world[0]+vp[4+a]*world[1]+vp[8+a]*world[2]+vp[12+a]*world[3];
            if (!isfinite(clip[3]) || clip[3]<=1e-6f) return 0;
            float q[2]={(clip[0]/clip[3]+1)*.5f*w,(1-clip[1]/clip[3])*.5f*h};
            for(int a=0;a<2;a++){if(!isfinite(q[a]))return 0;if(q[a]<lo[a])lo[a]=q[a];if(q[a]>hi[a])hi[a]=q[a];}
            count++;
        }
    }
    if(!count)return 0;
    box[0]=lo[0];box[1]=lo[1];box[2]=hi[0];box[3]=hi[1];return 1;
}

#ifndef GPS_MARKER_NO_GPU
#include "render.h"

/* Capture pixel shader e41a79a8 modulates texture and vertex colour by two. */
static const unsigned char gps_marker_vs[] =
    "attribute vec3 aPos;attribute vec2 aUV;attribute vec4 aColor;\n"
    "uniform mat4 uMVP;varying vec2 vUV;varying vec4 vColor;\n"
    "void main(){vUV=aUV;vColor=aColor;gl_Position=uMVP*vec4(aPos,1.0);}\n";
static const unsigned char gps_marker_fs[] =
    "uniform sampler2D uTex;uniform vec3 uColor;varying vec2 vUV;varying vec4 vColor;\n"
    "void main(){vec4 t=texture2D(uTex,vUV);\n"
    "gl_FragColor=vec4(clamp(2.0*t.rgb*vColor.rgb*uColor,0.0,1.0),t.a*vColor.a);}\n";

typedef struct GpsMarker {
    GpsMarkerGeom geom;
    GpuMesh *gpu;
    RhiTexture tex[2];
    int core;
    RProg material;
    RhiPipeline halo,solid;
    int keep_depth;             /* the scene depth is still needed afterwards */
} GpsMarker;

static RhiTexture gps_marker_upload_mips(const GpsMarkerMips *m) {
    /* Use the ordinary upload once for sampler policy and live texture-detail
       tracking, then replace its generated levels with the authored chain. */
    size_t pixels=(size_t)m->w*m->h;
    N2Tex base={0};base.w=m->w;base.h=m->h;
    base.rgb=malloc(pixels*3);base.alpha=malloc(pixels);
    if(!base.rgb || !base.alpha) {free(base.rgb);free(base.alpha);return (RhiTexture){0};}
    for(size_t p=0;p<pixels;p++) {
        memcpy(base.rgb+p*3,m->rgba[0]+p*4,3);base.alpha[p]=m->rgba[0][p*4+3];
    }
    RhiTexture t=upload_tex(&base);
    free(base.rgb);free(base.alpha);
    if(!t.id)return t;
    for(int i=0;i<m->levels;i++)
        if(rhi_texture_upload(t,0,i,m->rgba[i],0)!=RHI_OK)goto fail;
    /* The complete tail remains usable when the backend cannot cap mips. */
    RhiResult cap=rhi_texture_set_max_mip_level(t,m->authored_levels-1);
    if(cap!=RHI_OK && cap!=RHI_ERR_UNSUPPORTED)goto fail;
    return t;
fail:
    rhi_texture_destroy(t);return (RhiTexture){0};
}

static void gps_marker_free(GpsMarker *m) {
    if(!m)return;
    free_scene_gpu(m->gpu,m->geom.scene.count);
    for(int i=0;i<2;i++)if(m->tex[i].id)rhi_texture_destroy(m->tex[i]);
    if(m->material.shader.id)rhi_shader_destroy(m->material.shader);
    gps_marker_geom_free(&m->geom);free(m);
}

static GpsMarker *gps_marker_load(const char *dataroot) {
    GpsMarker *m=calloc(1,sizeof *m);if(!m)return NULL;
    unsigned char *data=NULL;long len=0;
    if(!gps_marker_geom_load(dataroot,&m->geom,&data,&len)){free(m);return NULL;}
    m->core=gps_marker_core_range(&m->geom);
    if(m->core<0){fprintf(stderr,"gps_marker: unsupported material ranges\n");free(data);gps_marker_free(m);return NULL;}
    N2Tpk tpk=n2_tpk_open(data,len);
    for(int i=0;i<2;i++) {
        GpsMarkerMips mip={0};
        if(gps_marker_mips_from_tpk(data,len,tpk,m->geom.scene.meshes[i].texkey,&mip))
            m->tex[i]=gps_marker_upload_mips(&mip);
        gps_marker_mips_free(&mip);
    }
    free(tpk.blk);free(data);
    if(!m->tex[0].id || !m->tex[1].id){fprintf(stderr,"gps_marker: authored textures unavailable\n");gps_marker_free(m);return NULL;}
    m->gpu=upload_scene(&m->geom.scene);
    static const char *const attributes[]={"aPos","aUV","aNor","aColor"};
    static const RhiParamLayout *const blocks[]={&ug2_params_layout};
    m->material.shader=render_shader_create("GPS marker",GLSL_VS_HEADER,gps_marker_vs,sizeof gps_marker_vs-1,
        GLSL_FS_HEADER,gps_marker_fs,sizeof gps_marker_fs-1,attributes,4,blocks,1);
    m->material.p=rhi_shader_params(m->material.shader,0);
    if(!m->gpu || !m->material.shader.id || !m->material.p){gps_marker_free(m);return NULL;}
    /* Draw over a cleared depth buffer, with normal self-occlusion. */
    for(int halo=0;halo<2;halo++) {
        RhiPipelineDesc d;rhi_pipeline_desc_init(&d);
        d.shader=m->material.shader;
        d.vertex.attribs[0]=(RhiVertexAttrib){3,2,0,RHI_VERTEX_UNORM8X4};
        d.vertex.attribs[1]=(RhiVertexAttrib){0,0,0,RHI_VERTEX_FLOAT3};
        d.vertex.attribs[2]=(RhiVertexAttrib){1,0,12,RHI_VERTEX_FLOAT2};
        d.vertex.attribs[3]=(RhiVertexAttrib){2,1,0,RHI_VERTEX_FLOAT3};
        d.vertex.attrib_count=4;
        d.vertex.stride[0]=5*sizeof(float);d.vertex.stride[1]=3*sizeof(float);d.vertex.stride[2]=4;
        d.cull=RHI_CULL_NONE;d.depth_test=1;d.depth_write=gps_marker_pass_depth_write(halo);
        if(halo){d.blend=1;d.src_rgb=d.src_alpha=RHI_BLEND_SRC_ALPHA;d.dst_rgb=d.dst_alpha=RHI_BLEND_ONE;}
        if(halo)m->halo=rhi_pipeline_create(&d);else m->solid=rhi_pipeline_create(&d);
    }
    if(!m->solid.id || !m->halo.id){gps_marker_free(m);return NULL;}
    return m;
}

/* Private shader/params and complete RHI snapshot keep the world/HUD state
   untouched. Source geometry, prelight and texture bytes are never rewritten. */
static void gps_marker_draw(GpsMarker *m,const RProg *rp,const float mvp[16],
        const float car_pos[3],float heading,float bearing,unsigned t_ms,const GpsMarkerPose *cfg) {
    if(!m || !rp || !mvp || !car_pos)return;
    float model[16]; (void)heading; (void)t_ms;
    if(!gps_marker_camera_transform(cfg,mvp,bearing,model))return;
    RhiStateSnapshot saved;rhi_cmd_save_state(&saved);
    /* Preserve scene depth for light streaks when a depth slice is supported. */
    RhiResult depth=m->keep_depth?rhi_cmd_set_depth_range(0.0f,0.02f):RHI_ERR_UNSUPPORTED;
    if(depth==RHI_ERR_UNSUPPORTED)depth=rhi_cmd_clear_main_depth(1.0f);
    if(depth!=RHI_OK) {rhi_cmd_restore_state(&saved);return;}
    UG2Params *p=m->material.p;
    mat_mul(mvp,model,p->uMVP);ug2_copy(p->uModel,model,16);p->uTex=0;
    /* Opaque atlas first; the authored band then lights its front faces as
       well as the outline. Reversing this order erased the cyan inner band. */
    ug2_vec3(p->uColor,1.0f,1.0f,1.0f);
    rhi_cmd_bind_pipeline(m->solid);rhi_cmd_bind_texture(0,m->tex[m->core]);
    render_draw_gpumesh(m->gpu+m->core);
    ug2_vec3(p->uColor,1.0f,1.0f,1.0f);
    rhi_cmd_bind_pipeline(m->halo);rhi_cmd_bind_texture(0,m->tex[1-m->core]);
    render_draw_gpumesh(m->gpu+1-m->core);
    rhi_cmd_restore_state(&saved);
}

#endif /* GPS_MARKER_NO_GPU */

#endif /* OPENUG2_GPS_MARKER_H */

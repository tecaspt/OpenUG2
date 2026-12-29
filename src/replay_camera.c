#include "replay_camera.h"
#include "data_path.h"
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static uint32_t u32(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
static float real(const unsigned char *p) { uint32_t n=u32(p); float x; memcpy(&x,&n,4); return x; }
static int group(ReplayCameraData *data,const unsigned char *p,size_t n,int road) {
    if(n<8) return 0;
    uint32_t hash=u32(p), count=u32(p+4); size_t at=8;
    if(count>128) return 0;
    for(uint32_t t=0;t<count;t++) {
        if(n-at<32) return 0;
        unsigned keys=p[at+16]; float duration=real(p+at+12);
        if(!keys || keys>127 || keys>(n-at-32)/136 || !isfinite(duration) || duration<=0) return 0;
        ReplayCameraTrack shot={hash,duration,keys,road,NULL};
        shot.keys=calloc(keys,sizeof *shot.keys);
        if(!shot.keys) return 0;
        for(unsigned i=0;i<keys;i++) {
            const unsigned char *q=p+at+32+i*136; ReplayCameraKey *rk=shot.keys+i; NisFlyoverKey *k=&rk->curve;
            rk->enabled=q[0];rk->transition=q[1];
            k->eye_curve=q[2]; k->look_curve=q[3]; k->eye_space=q[4]; k->look_space=q[5];
            k->time=real(q+12);k->tangent[0]=real(q+16);k->tangent[1]=real(q+20);
            k->focus_distance[0]=real(q+104);k->focus_distance[1]=real(q+108);
            k->aperture[0]=q[112];k->aperture[1]=q[113];
            int valid=isfinite(k->time) && k->time>=0 && k->time<=1 && (!i || k->time>shot.keys[i-1].curve.time) &&
                      k->eye_space<=2 && k->look_space<=2 && isfinite(k->tangent[0]) && isfinite(k->tangent[1]);
            for(int a=0;a<2;a++) {
                k->lens[a]=real(q+72+a*4);valid=valid && isfinite(k->lens[a]) && k->lens[a]>0;
                for(int c=0;c<3;c++) {
                    k->eye[a][c]=real(q+24+a*12+c*4);k->look[a][c]=real(q+48+a*12+c*4);
                    valid=valid && isfinite(k->eye[a][c]) && isfinite(k->look[a][c]);
                }
            }
            if(!valid) { free(shot.keys);return 0; }
        }
        if(data->count>=SIZE_MAX/sizeof *data->tracks-1) {free(shot.keys);return 0;}
        ReplayCameraTrack *tracks=realloc(data->tracks,(data->count+1)*sizeof *tracks);
        if(!tracks) {free(shot.keys);return 0;}
        data->tracks=tracks;data->tracks[data->count++]=shot;
        at+=32+(size_t)keys*136;
    }
    return at==n;
}
static int chunks(ReplayCameraData *data,const unsigned char *p,size_t n,int depth,uint32_t parent) {
    if(depth>32) return 0;
    for(size_t at=0;at<n;) {
        if(n-at<8)return 0;
        uint32_t tag=u32(p+at), size=u32(p+at+4);at+=8;
        if(size>n-at)return 0;
        if(tag==0x0003b210 && (parent==0x8003b202u || parent==0x8003b200u)) {
            if(!group(data,p+at,size,parent==0x8003b200u)) return 0;
        } else if(tag&0x80000000u) {
            if(!chunks(data,p+at,size,depth+1,tag)) return 0;
        }
        at+=size;
    }
    return 1;
}
int replay_camera_read(ReplayCameraData *data,const unsigned char *bytes,size_t size) {
    ReplayCameraData tmp={0};
    if(!data || !bytes || !chunks(&tmp,bytes,size,0,0)) {replay_camera_free(&tmp);return 0;}
    if(tmp.count>SIZE_MAX/sizeof *data->tracks-data->count) {replay_camera_free(&tmp);return 0;}
    if(tmp.count) {
        ReplayCameraTrack *tracks=realloc(data->tracks,(data->count+tmp.count)*sizeof *tracks);
        if(!tracks){replay_camera_free(&tmp);return 0;}
        data->tracks=tracks;memcpy(data->tracks+data->count,tmp.tracks,tmp.count*sizeof *tmp.tracks);data->count+=tmp.count;
    }
    free(tmp.tracks);return 1;
}
void replay_camera_free(ReplayCameraData *data) {
    if(!data)return;
    for(size_t i=0;i<data->count;i++)free(data->tracks[i].keys);
    free(data->tracks);
    for(size_t i=0;i<data->road_count;i++){free(data->roads[i].point);free(data->roads[i].distance);free(data->roads[i].authored);}
    free(data->roads);memset(data,0,sizeof *data);
}

static int routes_leaf(ReplayCameraData *data,const unsigned char *p,size_t n) {
    if(!n)return 1;
    if(n<8)return 0;
    size_t at=8;
    while(at<n) {
        if(n-at<128)return 0;
        uint32_t pair=u32(p+at+44);
        unsigned count=pair&65535u;
        if(!count || count>4096 || (pair>>16)!=count || count>(n-at-128)/56)return 0;
        ReplayCameraRoad r={0};
        r.id=(uint16_t)(u32(p+at)>>16);r.count=count;
        r.direction=(u32(p+at+104)>>1)&1u;r.start=real(p+at+48);r.end=real(p+at+52);
        r.point=calloc(count,sizeof *r.point);r.distance=calloc(count,sizeof *r.distance);r.authored=calloc(count,sizeof *r.authored);
        if(!r.point || !r.distance || !r.authored || !isfinite(r.start) || !isfinite(r.end)){free(r.point);free(r.distance);free(r.authored);return 0;}
        for(unsigned i=0;i<count;i++) {
            const unsigned char *q=p+at+128+(size_t)i*56;
            r.point[i][0]=real(q+4);r.point[i][1]=real(q+8);
            r.point[i][2]=(float)(int16_t)(u32(q+20)>>16)/8.f; r.authored[i]=real(q+12);
            if(!isfinite(r.point[i][0]) || !isfinite(r.point[i][1]) || !isfinite(r.authored[i]) ||
               fabsf(r.point[i][0])>1e5f || fabsf(r.point[i][1])>1e5f) {
                free(r.point);free(r.distance);free(r.authored);return 0;
            }
            if(i) {
                float x=r.point[i][0]-r.point[i-1][0],y=r.point[i][1]-r.point[i-1][1],z=r.point[i][2]-r.point[i-1][2];
                r.length+=sqrtf(x*x+y*y+z*z);r.distance[i]=r.length;
            }
        }
        if(data->road_count>=SIZE_MAX/sizeof *data->roads-1){free(r.point);free(r.distance);free(r.authored);return 0;}
        ReplayCameraRoad *roads=realloc(data->roads,(data->road_count+1)*sizeof *roads);
        if(!roads){free(r.point);free(r.distance);free(r.authored);return 0;}
        data->roads=roads;data->roads[data->road_count++]=r;
        size_t used=128+(size_t)count*56;
        if(n-at==used+4){at=n;break;}
        if(n-at<used+12)return 0;
        at+=used+12;
    }
    return at==n;
}
static int route_chunks(ReplayCameraData *data,const unsigned char *p,size_t n,int depth,int *found) {
    if(depth>32)return 0;
    for(size_t at=0;at<n;) {
        if(n-at<8)return 0;
        uint32_t tag=u32(p+at),size=u32(p+at+4);at+=8;
        if(size>n-at)return 0;
        if(tag==0x34121u) { if((*found)++ || !routes_leaf(data,p+at,size))return 0; }
        else if((tag&0x80000000u) && !route_chunks(data,p+at,size,depth+1,found))return 0;
        at+=size;
    }
    return 1;
}
int replay_camera_routes_read(ReplayCameraData *data,const unsigned char *bytes,size_t size) {
    ReplayCameraData tmp={0};int found=0;
    if(!data || !bytes || !route_chunks(&tmp,bytes,size,0,&found) || found!=1) {replay_camera_free(&tmp);return 0;}
    if(tmp.road_count>SIZE_MAX/sizeof *data->roads-data->road_count){replay_camera_free(&tmp);return 0;}
    if(tmp.road_count) {
        ReplayCameraRoad *roads=realloc(data->roads,(data->road_count+tmp.road_count)*sizeof *roads);
        if(!roads){replay_camera_free(&tmp);return 0;}
        data->roads=roads;memcpy(data->roads+data->road_count,tmp.roads,tmp.road_count*sizeof *tmp.roads);data->road_count+=tmp.road_count;
    }
    free(tmp.roads);return 1;
}
static unsigned char *load_file(const char *path,size_t *size) {
    FILE *f=n2_data_fopen(path,"rb");if(!f)return NULL;
    if(fseek(f,0,SEEK_END)){fclose(f);return NULL;}
    long n=ftell(f);if(n<=0 || fseek(f,0,SEEK_SET)){fclose(f);return NULL;}
    unsigned char *p=malloc((size_t)n);
    if(!p || fread(p,1,(size_t)n,f)!=(size_t)n){free(p);fclose(f);return NULL;}
    fclose(f);*size=(size_t)n;return p;
}
static void unique_tracks(ReplayCameraData *data) {
    size_t kept=0;
    for(size_t i=0;i<data->count;i++) {
        ReplayCameraTrack *s=data->tracks+i;size_t j=0;
        for(;j<kept;j++) {
            const ReplayCameraTrack *p=data->tracks+j;
            if(p->road==s->road && p->group==s->group && p->duration==s->duration && p->count==s->count &&
               !memcmp(p->keys,s->keys,s->count*sizeof *s->keys))break;
        }
        if(j<kept)free(s->keys);
        else data->tracks[kept++]=*s;
    }
    data->count=kept;
}
int replay_camera_load(ReplayCameraData *data,const char *root) {
    ReplayCameraData tmp={0};char path[1024];size_t n;unsigned char *p;int files=0;
    if(!data || !root)return 0;
    int len=snprintf(path,sizeof path,"%s/GLOBAL/InGameCommon.bun",root);
    if(len<0 || (size_t)len>=sizeof path)return 0;
    p=load_file(path,&n);
    if(p){int ok=replay_camera_read(&tmp,p,n);free(p);if(!ok)goto fail;files++;}
    const char *regions="ABCDFGHR";
    for(const char *r=regions;*r;r++) {
        len=snprintf(path,sizeof path,"%s/TRACKS/L4R%c.BUN",root,*r);
        if(len<0 || (size_t)len>=sizeof path)goto fail;
        p=load_file(path,&n);
        if(p){int ok=replay_camera_read(&tmp,p,n);free(p);if(!ok)goto fail;files++;}
        len=snprintf(path,sizeof path,"%s/TRACKS/ROUTESL4R%c/RoutesFreeRoam.bin",root,*r);
        if(len<0 || (size_t)len>=sizeof path)goto fail;
        p=load_file(path,&n);
        if(p){int ok=replay_camera_routes_read(&tmp,p,n);free(p);if(!ok)goto fail;}
    }
    if(!files || !tmp.count)goto fail;
    unique_tracks(&tmp);
    replay_camera_free(data);*data=tmp;return 1;
fail:
    replay_camera_free(&tmp);return 0;
}

int replay_camera_find_route(const ReplayCameraData *data,const float pos[3],const float direction[3],ReplayCameraRoadHit *hit) {
    if(!data || !pos || !direction || !hit)return 0;
    float best=INFINITY;int found=0;
    for(size_t r=0;r<data->road_count;r++) {
        const ReplayCameraRoad *road=&data->roads[r];
        if(road->length<=0)continue;
        for(unsigned i=1;i<road->count;i++) {
            float v[3],w[3],len=0,dot=0,dir=0;
            for(int j=0;j<3;j++){v[j]=road->point[i][j]-road->point[i-1][j];w[j]=pos[j]-road->point[i-1][j];len+=v[j]*v[j];dot+=v[j]*w[j];dir+=v[j]*direction[j];}
            if(len<=1e-8f)continue;
            float t=fmaxf(0,fminf(1,dot/len)),dist=0;
            for(int j=0;j<3;j++){float x=w[j]-t*v[j];dist+=x*x;}
            if(dist<best) {
                best=dist;found=1;float along=road->distance[i-1]+sqrtf(len)*t;
                hit->road=road->id;hit->reverse=dir<0;hit->group=(uint32_t)road->id|((uint32_t)road->direction<<16);
                /* Some route files leave the runtime distance fields zero. In that case
                   derive a position from the loaded geometry. */
                float range=road->end-road->start;
                if(fabsf(range)>1e-5f) {
                    float value=road->authored[i-1]+t*(road->authored[i]-road->authored[i-1]);
                    hit->progress=(value-road->start)/range;
                    hit->progress-=floorf(hit->progress);
                } else hit->progress=along/road->length;
                hit->remaining=hit->reverse?along:road->length-along;hit->distance=sqrtf(dist);
            }
        }
    }
    return found;
}
static float interpolate(float a,float b,float ma,float mb,float t,int curve) {
    if(!curve)return a+(b-a)*t;
    float t2=t*t,t3=t2*t;
    return (2*t3-3*t2+1)*a+(t3-2*t2+t)*ma+(-2*t3+3*t2)*b+(t3-t2)*mb;
}
static void sample_vector(const NisFlyoverKey *k,float t,int look,float out[3]) {
    const float (*p)[3]=look?k->look:k->eye;int curve=look?k->look_curve:k->eye_curve;
    for(int i=0;i<3;i++){float d=p[1][i]-p[0][i];out[i]=interpolate(p[0][i],p[1][i],d*k->tangent[0],d*k->tangent[1],t,curve);}
}
static void to_world(float p[3],const ReplayCameraTransform *car,int mirror) {
    float v[3]={p[0],mirror?-p[1]:p[1],p[2]};
    for(int i=0;i<3;i++)p[i]=car->pos[i]+car->forward[i]*v[0]+car->left[i]*v[1]+car->up[i]*v[2];
}
static int continuous(const NisFlyoverKey *before,const NisFlyoverKey *after) {
    if(before->eye_space!=after->eye_space || before->look_space!=after->look_space || before->lens[1]!=after->lens[0])return 0;
    for(int i=0;i<3;i++)if(before->eye[1][i]!=after->eye[0][i] || before->look[1][i]!=after->look[0][i])return 0;
    return 1;
}
int replay_camera_sample(const ReplayCameraTrack *track,float position,const ReplayCameraTransform *car,
                         ReplayCameraSampleState *state,int mirror,NisFlyoverPose *out) {
    if(!track || !track->count || !track->keys || !car || !state || !out || !isfinite(position))return 0;
    float t=fmaxf(0,fminf(1,position));unsigned i=0;
    while(i+1<track->count && t>=track->keys[i+1].curve.time)i++;
    state->cut=0;
    if(!state->valid || state->track!=track || state->key!=i) {
        state->cut=!state->valid || state->track!=track || !track->keys[i].transition ||
            !continuous(&track->keys[state->key].curve,&track->keys[i].curve);
        state->track=track;state->key=i;state->anchor=*car;state->valid=1;
    }
    const ReplayCameraKey *key=&track->keys[i];const NisFlyoverKey *k=&key->curve;
    if(!key->enabled)return 0;
    float end=i+1<track->count?track->keys[i+1].curve.time:1.f;
    float u=end>k->time?(t-k->time)/(end-k->time):1.f;u=fmaxf(0,fminf(1,u));
    sample_vector(k,u,0,out->eye);sample_vector(k,u,1,out->look);
    if(k->eye_space!=1)to_world(out->eye,k->eye_space==2?&state->anchor:car,mirror);
    if(k->look_space!=1)to_world(out->look,k->look_space==2?&state->anchor:car,mirror);
    out->fov=2*atanf(15.96f/(k->lens[0]+(k->lens[1]-k->lens[0])*u));
    out->focus=nis_key_focus(k,u,out->fov);
    return 1;
}

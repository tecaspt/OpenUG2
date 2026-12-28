#include "replay_director.h"
#include <math.h>
#include <string.h>
#define NO_SHOT ((size_t)-1)
static float bounded(float x) {return fminf(1,fmaxf(0,x));}
static unsigned name_hash(const char *p) {unsigned h=~0u;while(*p)h=h*33u+(unsigned char)*p++;return h;}
static float random_unit(ReplayDirector *d) {
    d->random=d->random*1664525u+1013904223u;
    return (d->random>>8)*(1.f/16777216.f);
}
void replay_director_reset(ReplayDirector *d,double time) {
    memset(d,0,sizeof *d);d->shot=NO_SHOT;
    for(int i=0;i<3;i++)d->recent[i]=NO_SHOT;
    d->random=1;d->option=3;d->started=time;d->changed=0;d->cut=1;d->initial=1;
}
void replay_director_cycle(ReplayDirector *d) {
    int skip = !d->selector && !d->active && d->option==0;
    d->selector=(d->selector+1+skip)%6;d->shot=NO_SHOT;d->active=0;d->cut=1;
    memset(&d->sample,0,sizeof d->sample);
    if(d->selector)d->option=d->selector-1;
    else {d->changed=d->input_clock;d->initial=1;d->manual_return=1;}
}
static ReplayCameraTransform transform(const ReplayFrame *f) {
    const ReplayCar *c=&f->cars[(f->cars[0].flags&REPLAY_PRESENT)?0:1];
    ReplayCameraTransform t;memset(&t,0,sizeof t);memcpy(t.pos,c->pos,sizeof t.pos);
    float ch=cosf(c->heading),sh=sinf(c->heading),cp=cosf(c->pitch),sp=sinf(c->pitch);
    float cr=cosf(c->roll),sr=sinf(c->roll),up[3]={-sp*ch,-sp*sh,cp},left[3]={-sh,ch,0};
    t.forward[0]=cp*ch;t.forward[1]=cp*sh;t.forward[2]=sp;
    for(int k=0;k<3;k++){t.left[k]=cr*left[k]+sr*up[k];t.up[k]=cr*up[k]-sr*left[k];}
    return t;
}
static int key_at(const ReplayCameraTrack *s,float p) {
    if(!s->count || p<0 || p>=1)return -1;
    unsigned i=0;while(i+1<s->count && p>=s->keys[i+1].curve.time)i++;
    return s->keys[i].enabled>1?(int)i:-1;
}
static float generic_weight(uint32_t group,const ReplayFrame *f,float yaw_rate,int *mirror) {
    const ReplayCar *c=f->cars+1;float speed=fabsf(c->speed)*REPLAY_HZ;*mirror=0;
    if(group==name_hash("Speed"))return speed>10?bounded(.3f+.7f*speed/60):0;
    if(group==name_hash("Corner"))return speed>5?bounded(fabsf(yaw_rate)*20):0;
    if(group==name_hash("NOS"))return c->flags&REPLAY_NITROUS?.5f:0;
    if(group==name_hash("Jump")) {
        int contacts=0;for(int w=0;w<4;w++)contacts+=!!(c->fx.wheel[w].flags&1);
        return !contacts && speed>0?5:0;
    }
    if(group==name_hash("PowerSlide") && c->speed*REPLAY_HZ>4) {
        float vx=c->fx.velocity[0]*.01f,vy=c->fx.velocity[1]*.01f;
        if(hypotf(vx,vy)<4)return 0;
        float slip=atan2f(vy,vx)-c->heading;slip=atan2f(sinf(slip),cosf(slip));*mirror=slip>0;
        return fabsf(slip)>.0872664626f?bounded((fabsf(slip)-.0872664626f)*1.4323945f+.25f):0;
    }
    /* Wheel-spin and predicted-jump predicates require state not recorded here. */
    return 0;
}
static int recent(const ReplayDirector *d,size_t i) {return i==d->recent[0] || i==d->recent[1] || i==d->recent[2];}
static int road_hit(const ReplayCameraData *data,const ReplayFrame *f,ReplayCameraRoadHit *hit) {
    ReplayCameraTransform t=transform(f);float direction[3];
    for(int k=0;k<3;k++)direction[k]=t.forward[k]*(f->cars[1].speed<0?-1:1);
    return replay_camera_find_route(data,f->cars[1].pos,direction,hit);
}
static float progress(const ReplayDirector *d,const ReplayCameraTrack *s,const ReplayFrame *f,
                      const ReplayCameraRoadHit *hit,int have_road) {
    if(s->road)return have_road && s->group==hit->group?hit->progress:-1;
    return (float)((f->time-d->started)/s->duration);
}
static int candidate(const ReplayCameraTrack *s,float p,const ReplayFrame *f,int mirror,ReplayCameraVisible visible,void *user) {
    if(key_at(s,p)<0)return 0;
    ReplayCameraTransform t=transform(f);ReplayCameraSampleState sample={0};NisFlyoverPose pose;
    return replay_camera_sample(s,p,&t,&sample,mirror,&pose) && (!visible || visible(user,f,&pose));
}
static size_t choose(ReplayDirector *d,const ReplayCameraData *data,const ReplayFrame *f,float yaw_rate,
                     const ReplayCameraRoadHit *hit,int have_road,int *mirror,
                     ReplayCameraVisible visible,void *user) {
    size_t chosen=NO_SHOT;unsigned n=0;
    if(have_road)for(size_t i=0;i<data->count;i++) {
        const ReplayCameraTrack *s=data->tracks+i;
        if(!s->road || s->group!=hit->group)continue;
        int k=key_at(s,hit->progress);if(k<0)continue;
        float end=(unsigned)k+1<s->count?s->keys[k+1].curve.time:1;
        float fraction=hit->reverse?hit->progress:1-hit->progress;
        float length=fraction>0?hit->remaining/fraction:0;
        float ahead=hit->reverse?hit->progress-s->keys[k].curve.time:end-hit->progress;
        if(ahead*length<fabsf(f->cars[1].speed)*REPLAY_HZ*1.5f)continue;
        if(!candidate(s,hit->progress,f,0,visible,user))continue;
        if(random_unit(d)<1.f/++n)chosen=i;
    }
    if(chosen!=NO_SHOT){*mirror=0;return chosen;}
    /* Uniform reservoir within each eligible category, weighted draw between
       categories: category weight is divided equally between its tracks. */
    struct {uint32_t hash;unsigned count;size_t shot;float weight;int mirror;} groups[6]={{0}};
    unsigned ng=0;
    for(size_t i=0;i<data->count;i++) {
        const ReplayCameraTrack *s=data->tracks+i;int mirrored;
        float weight=s->road?0:generic_weight(s->group,f,yaw_rate,&mirrored);
        if(weight<=.1f || recent(d,i) || !candidate(s,0,f,mirrored,visible,user))continue;
        unsigned g=0;while(g<ng && groups[g].hash!=s->group)g++;
        if(g==ng){if(ng==6)continue;groups[ng++].hash=s->group;}
        groups[g].weight=weight;groups[g].mirror=mirrored;
        if(random_unit(d)<1.f/++groups[g].count)groups[g].shot=i;
    }
    float total=0;
    for(unsigned g=0;g<ng;g++) {
        total+=groups[g].weight;
        if(random_unit(d)*total<groups[g].weight){chosen=groups[g].shot;*mirror=groups[g].mirror;}
    }
    return chosen;
}
static void driver(ReplayDirector *d,int avoid_current) {
    float draw=random_unit(d)*5;
    int selected=4;
    for(int i=0;i<5;i++) {
        if(avoid_current && i==d->option)continue;
        selected=i;
        if((float)(i+1)>=draw)break;
    }
    d->option=selected;d->changed=d->input_clock;d->cut=1;
}
static void capture(ReplayDirector *d,const ReplayCameraTrack *s,float p,const ReplayFrame *f) {
    ReplayCameraTransform t=transform(f);NisFlyoverPose pose;
    replay_camera_sample(s,p,&t,&d->sample,d->mirror,&pose);
    if(d->sample.cut)d->cut=1;
}
void replay_director_tick(ReplayDirector *d,const ReplayCameraData *data,const ReplayFrame *f,
                          float yaw_rate,double input_seconds,ReplayCameraVisible visible,void *user) {
    d->input_clock+=fmax(0,input_seconds);
    if(d->selector)return;
    double age=d->input_clock-d->changed;
    ReplayCameraRoadHit hit={0};int have_road=road_hit(data,f,&hit),lost=0;
    if(d->shot!=NO_SHOT) {
        const ReplayCameraTrack *s=data->tracks+d->shot;
        float p=progress(d,s,f,&hit,have_road);
        if(key_at(s,p)>=0 && f->cars[1].speed>=0){capture(d,s,p,f);return;}
        d->shot=NO_SHOT;d->active=0;d->cut=1;lost=1;
    } else if((age>1.5 && age<4) || (!d->initial && age<1.5))return;
    int mirror=0;
    size_t shot=f->cars[1].speed>=0?choose(d,data,f,yaw_rate,&hit,have_road,&mirror,visible,user):NO_SHOT;
    if(shot!=NO_SHOT) {
        d->initial=0;d->shot=shot;d->mirror=mirror;d->started=f->time;d->changed=d->input_clock;
        if(!data->tracks[shot].road){d->recent[2]=d->recent[1];d->recent[1]=d->recent[0];d->recent[0]=shot;}
        memset(&d->sample,0,sizeof d->sample);d->active=1;d->cut=1;
        capture(d,data->tracks+shot,data->tracks[shot].road?hit.progress:0,f);
    } else if(lost || d->manual_return || (f->cars[1].speed*REPLAY_HZ>=10 && age>4 && random_unit(d)<.3f)) driver(d,d->manual_return);
    d->manual_return=0;
}
int replay_director_pose(ReplayDirector *d,const ReplayCameraData *data,const ReplayFrame *f,NisFlyoverPose *pose) {
    if(d->selector || d->shot==NO_SHOT || d->shot>=data->count)return 0;
    const ReplayCameraTrack *s=data->tracks+d->shot;ReplayCameraRoadHit hit={0};
    int have_road=s->road?road_hit(data,f,&hit):0;
    float p=progress(d,s,f,&hit,have_road);ReplayCameraTransform t=transform(f);
    if(p<0 || p>=1)return 0;
    int valid=replay_camera_sample(s,p,&t,&d->sample,d->mirror,pose);
    if(d->sample.cut)d->cut=1;
    return valid;
}

/* Fit one opponent's stock full-throttle response at field preparation time.
 * The simulation is bounded and uses a level road and the ordinary automatic
 * drivetrain. The caller owns the resulting value and may reuse it for that
 * model until the source data changes. */
#ifndef OPENUG2_RIVAL_ENGINE_H
#define OPENUG2_RIVAL_ENGINE_H
#include "ai.h"
#include "drive_stage1.h"
#include <math.h>
#include <string.h>

typedef struct { char model[64]; AiEngine engine, boosted; float fraction, capacity; } RivalFit;

/* A cached fit belongs to an exact model, independent of the current race
 * slot or paint. A full cache must not prevent a new model from racing. */
static inline const AiEngine *rival_engine_find(const RivalFit *cache,int count,const char *model) {
    if(!cache || !model || !model[0])return NULL;
    for(int i=0;i<count && cache[i].model[0];i++)
        if(!strcmp(cache[i].model,model))return &cache[i].engine;
    return NULL;
}

static inline void rival_engine_store(RivalFit *cache,int count,const char *model,const AiEngine *fit) {
    if(!cache || !model || !model[0] || !fit || fit->bins<=0 || strlen(model)>=sizeof cache->model)return;
    for(int i=0;i<count;i++)if(!cache[i].model[0] || !strcmp(cache[i].model,model)) {
        memcpy(cache[i].model,model,strlen(model)+1);
        cache[i].engine=*fit;
        cache[i].fraction=cache[i].capacity=0;
        cache[i].boosted=(AiEngine){0};
        return;
    }
}

/* Returns zero without changing *out when the supplied source cannot drive.
 * The caller should clear a previous model's curve before attempting a fit. */
static inline int rival_engine_build_to(AiEngine *out,const DrvCar *car,const ResCar *resistance,int level,int most) {
    if(!out || !car || !resistance)return 0;
    Stage1Drive drive;
    if(stage1_drive_init(&drive,car,resistance,0))return 0;
    AiEngine result={0};
    float position[3]={0},velocity[2]={0},heading=0,speed=0;
    float reached[AI_ENGINE_BINS+1]={0};
    PhysRideState ride={0};ride.contact_mask=15;
    int bins=0,since=0;
    for(int tick=0;tick<(int)(90*PHYS_TICKRATE) && bins<most &&
        since<(int)(6*PHYS_TICKRATE);tick++,since++) {
        /* A full normally fitted bottle burns at level one. The fit samples
         * sustained output without consuming the temporary bottle. */
        drive.drivetrain.nos_level=level;
        stage1_drive_step(&drive,position,velocity,&heading,&speed,1,0,0,&PHYS_SURF_ROAD,NULL,&ride);
        float mps=speed*PHYS_TICKRATE;
        if(!isfinite(mps) || !isfinite(heading) || !isfinite(position[0]) ||
           !isfinite(position[1]) || !isfinite(velocity[0]) || !isfinite(velocity[1]))return 0;
        result.top=fmaxf(result.top,mps);
        while(bins<most && mps>=(bins+1)*AI_ENGINE_STEP) {
            reached[++bins]=(tick+1)/PHYS_TICKRATE;
            since=0;
        }
    }
    if(bins<4 || !isfinite(result.top) || result.top<bins*AI_ENGINE_STEP)return 0;
    for(int i=0;i<bins;i++) {
        float elapsed=fmaxf(reached[i+1]-reached[i],1.0f/PHYS_TICKRATE);
        result.accel[i]=AI_ENGINE_STEP/elapsed;
        if(!isfinite(result.accel[i]) || result.accel[i]<=0)return 0;
    }
    result.bins=bins;
    *out=result;
    return 1;
}
static inline int rival_engine_build_level(AiEngine *out,const DrvCar *car,const ResCar *resistance,int level) {
    return rival_engine_build_to(out,car,resistance,level,AI_ENGINE_BINS);
}
/* A stock car's seconds from rest to about 100 km/h (11 steps); 0 for one that does not get there. */
static inline float rival_engine_sprint(const DrvCar *car,const ResCar *resistance) {
    AiEngine fit;float t=0;
    if(!rival_engine_build_to(&fit,car,resistance,0,11) || fit.bins<11)return 0;
    for(int k=0;k<11;k++)t+=AI_ENGINE_STEP/fit.accel[k];
    return t;
}
static inline int rival_engine_build(AiEngine *out,const DrvCar *car,const ResCar *resistance) {
    return rival_engine_build_level(out,car,resistance,0);
}
/* Project policy for CPU rivals. Career uses the event's stage, while
 * Quick Race uses the player's fitted bottle fraction. */
static inline float rival_nitrous_stage(int stage) {
    return stage<3?0.0f:stage>=5?1.0f:(stage-2)/3.0f;
}
static inline void rival_bottle_clear(AiCar *car) {
    if(car){car->boosted=(AiEngine){0};car->nos=(AiNitrous){0};}
}
static inline int rival_bottle_cached(const RivalFit *cache,int count,const char *model,float fraction,AiCar *car) {
    rival_bottle_clear(car);
    if(!car || !cache || !model || !model[0] || !isfinite(fraction) || fraction<=0 || fraction>1)return 0;
    for(int i=0;i<count && cache[i].model[0];i++)if(!strcmp(cache[i].model,model) &&
       cache[i].fraction==fraction && cache[i].boosted.bins>=4 &&
       isfinite(cache[i].capacity) && cache[i].capacity>0) {
        car->boosted=cache[i].boosted;
        car->nos.capacity=car->nos.left=cache[i].capacity;car->nos.strong=fraction>.5f;
        return 1;
    }
    return 0;
}
static inline int rival_bottle_fit(RivalFit *cache,int count,const char *model,float fraction,AiCar *car,
                                   const unsigned char *data,long len) {
    if(rival_bottle_cached(cache,count,model,fraction,car))return 1;
    if(!car || !model || !model[0] || !isfinite(fraction) || fraction<=0 || fraction>1 || !data || len<=0)return 0;
    DrvUpgrade upgrade={0};upgrade.nitrous=fraction;
    DrvCar drive;ResCar resistance;AiEngine fit;
    if(!stage1_car_read_upgraded(data,len,model,&upgrade,&drive) ||
       !stage2_car_read(data,len,model,&resistance) || !isfinite(drive.nos_capacity) || drive.nos_capacity<=0 ||
       !isfinite(drive.nos_torque) || drive.nos_torque<=0 || !rival_engine_build_level(&fit,&drive,&resistance,1))return 0;
    car->boosted=fit;car->nos.capacity=car->nos.left=drive.nos_capacity;car->nos.strong=fraction>.5f;
    if(cache)for(int i=0;i<count && cache[i].model[0];i++)if(!strcmp(cache[i].model,model)) {
        cache[i].boosted=fit;cache[i].fraction=fraction;cache[i].capacity=drive.nos_capacity;break;
    }
    return 1;
}
#endif

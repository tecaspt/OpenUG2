/* Fit one opponent's stock full-throttle response at field preparation time.
 * The simulation is bounded and uses a level road and the ordinary automatic
 * drivetrain. The caller owns the resulting value and may reuse it for that
 * model and countdown until the source data changes. PROVENANCE[RACE-04]. */
#ifndef OPENUG2_RIVAL_ENGINE_H
#define OPENUG2_RIVAL_ENGINE_H
#include "ai.h"
#include "drive_stage1.h"
#include "car_rating.h"
#include "nfsu2.h"
#include <math.h>
#include <string.h>

typedef struct { char model[64]; AiEngine engine, boosted; float fraction, capacity; int hold_ticks; } RivalFit;

/* Keep the most recent countdown for each model, independent of slot or
 * paint. Replacing the base fit also invalidates the bottle curve. */
static inline const AiEngine *rival_engine_find(const RivalFit *cache,int count,const char *model,int hold_ticks) {
    if(!cache || !model || !model[0])return NULL;
    for(int i=0;i<count && cache[i].model[0];i++)
        if(!strcmp(cache[i].model,model) && cache[i].hold_ticks==hold_ticks)return &cache[i].engine;
    return NULL;
}

static inline void rival_engine_store(RivalFit *cache,int count,const char *model,int hold_ticks,const AiEngine *fit) {
    if(!cache || !model || !model[0] || !fit || fit->bins<=0 || strlen(model)>=sizeof cache->model)return;
    for(int i=0;i<count;i++)if(!cache[i].model[0] || !strcmp(cache[i].model,model)) {
        memcpy(cache[i].model,model,strlen(model)+1);
        cache[i].engine=*fit;
        cache[i].hold_ticks=hold_ticks;
        cache[i].fraction=cache[i].capacity=0;
        cache[i].boosted=(AiEngine){0};
        return;
    }
}

static inline CtGround rival_fit_ground(void *user,const float point[3],int wheel) {
    (void)user; (void)point; (void)wheel;
    return (CtGround){.normal={0,0,1},.found=1,.surface=CT_SURFACE_ID_DEFAULT};
}
/* On failure leave *out untouched. A named car uses its full chassis here,
 * while the roster's stock sprint keeps its existing drivetrain-only fit. */
static inline int rival_engine_core(AiEngine *out,const DrvCar *car,const ResCar *resistance,int level,int most,
                                    const unsigned char *data,long len,const char *model,int hold_ticks) {
    if(!out || !car || !resistance || most<4 || most>AI_ENGINE_BINS)return 0;
    Stage1Drive drive;
    if(stage1_drive_init(&drive,car,resistance,0))return 0;
    if(model) {
        BrkCar brakes; LatCar lateral; CtCar contacts; BodyCar body;
        if(!stage3_car_read(data,len,model,&brakes) || !stage4_car_read(data,len,model,&lateral) ||
           !stage5_car_read(data,len,model,&contacts) || !stage5_body_car_read(data,len,model,&body) ||
           stage3_drive_brakes(&drive,&brakes,0,0) ||
           stage4_drive_lateral(&drive,&lateral,1/lat_inertia(car->mass,lateral.dimensions),0) ||
           stage5_drive_contacts(&drive,&contacts,rival_fit_ground,NULL) ||
           stage5_drive_body(&drive,&body,1,0,0))return 0;
        long row=n2_global_car_record(data,len,model);
        int forced=row>=0 && row<=len-0x890 && n2_u32(data+row+0x844)!=0;
        stage1_drive_class(&drive,drv_perf_class_resolve(forced,crat_shift_score(car,resistance->drag)));
    }
    AiEngine result={0};
    float position[3]={0},velocity[2]={0},heading=0,speed=0;
    float reached[AI_ENGINE_BINS+1]={0};
    PhysRideState ride={0};ride.contact_mask=15;
    int bins=0,since=0;
    if(model) {
        /* During the countdown the service brake holds the car in neutral.
         * Begin timing the speed crossings only when the brake comes off. */
        drive.start_hold=1; drive.session=drive_session_local(0,1);
        for(int tick=0;tick<hold_ticks;tick++) {
            stage1_drive_step(&drive,position,velocity,&heading,&speed,1,0,0,&PHYS_SURF_ROAD,NULL,&ride);
            if(!isfinite(speed) || !isfinite(heading) || !isfinite(position[0]) || !isfinite(position[1]) ||
               !isfinite(velocity[0]) || !isfinite(velocity[1]))return 0;
        }
        drive.start_hold=0; drive.session=drive_session_local(1,0);
    }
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
static inline int rival_engine_build_to(AiEngine *out,const DrvCar *car,const ResCar *resistance,int level,int most) {
    return rival_engine_core(out,car,resistance,level,most,NULL,0,NULL,0);
}
static inline int rival_engine_model_fit(AiEngine *out,const DrvCar *car,const ResCar *resistance,int level,
                                         const unsigned char *data,long len,const char *model,int hold_ticks) {
    if(!out || !data || len<=0 || !model || !model[0] || hold_ticks<0 || hold_ticks>35998)return 0;
    return rival_engine_core(out,car,resistance,level,AI_ENGINE_BINS,data,len,model,hold_ticks) ||
           rival_engine_build_to(out,car,resistance,level,AI_ENGINE_BINS);
}
static inline int rival_engine_fit(AiEngine *out,const unsigned char *data,long len,const char *model,int hold_ticks) {
    DrvCar car; ResCar resistance;
    if(!out || !data || len<=0 || !model || !model[0] || hold_ticks<0 || hold_ticks>35998 ||
       !stage1_car_read(data,len,model,&car) || !stage2_car_read(data,len,model,&resistance))return 0;
    return rival_engine_model_fit(out,&car,&resistance,0,data,len,model,hold_ticks);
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
static inline int rival_bottle_cached(const RivalFit *cache,int count,const char *model,int hold_ticks,float fraction,AiCar *car) {
    rival_bottle_clear(car);
    if(!car || !cache || !model || !model[0] || !isfinite(fraction) || fraction<=0 || fraction>1)return 0;
    for(int i=0;i<count && cache[i].model[0];i++)if(!strcmp(cache[i].model,model) &&
       cache[i].hold_ticks==hold_ticks && cache[i].fraction==fraction && cache[i].boosted.bins>=4 &&
       isfinite(cache[i].capacity) && cache[i].capacity>0) {
        car->boosted=cache[i].boosted;
        car->nos.capacity=car->nos.left=cache[i].capacity;car->nos.strong=fraction>.5f;
        return 1;
    }
    return 0;
}
static inline int rival_bottle_fit(RivalFit *cache,int count,const char *model,int hold_ticks,float fraction,AiCar *car,
                                   const unsigned char *data,long len) {
    if(rival_bottle_cached(cache,count,model,hold_ticks,fraction,car))return 1;
    if(!car || !model || !model[0] || !isfinite(fraction) || fraction<=0 || fraction>1 || !data || len<=0)return 0;
    DrvUpgrade upgrade={0};upgrade.nitrous=fraction;
    DrvCar drive;ResCar resistance;AiEngine fit;
    if(!stage1_car_read_upgraded(data,len,model,&upgrade,&drive) ||
       !stage2_car_read(data,len,model,&resistance) || !isfinite(drive.nos_capacity) || drive.nos_capacity<=0 ||
       !isfinite(drive.nos_torque) || drive.nos_torque<=0 || !rival_engine_model_fit(&fit,&drive,&resistance,1,data,len,model,hold_ticks))return 0;
    car->boosted=fit;car->nos.capacity=car->nos.left=drive.nos_capacity;car->nos.strong=fraction>.5f;
    if(cache)for(int i=0;i<count && cache[i].model[0];i++)if(!strcmp(cache[i].model,model) && cache[i].hold_ticks==hold_ticks) {
        cache[i].boosted=fit;cache[i].fraction=fraction;cache[i].capacity=drive.nos_capacity;break;
    }
    return 1;
}
#endif

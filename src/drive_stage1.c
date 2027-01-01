#include <math.h>
#include <string.h>
#include "contact_memory.h"
#include "data_path.h"
#include "drive_stage1.h"
#include "car_rating.h"
#include "tune_range.h"

static int valid_car(const DrvCar *c) {
    if(!c || !isfinite(c->mass) || c->mass<=0 ||
       !isfinite(c->engine_inertia) || c->engine_inertia<=0 ||
       !isfinite(c->idle_rpm) || c->idle_rpm<=0 ||
       !isfinite(c->shift_rpm) || c->shift_rpm<=c->idle_rpm ||
       !isfinite(c->max_rpm) || c->max_rpm<c->shift_rpm ||
       !isfinite(c->rear_share) || c->rear_share<0 || c->rear_share>1 ||
       !isfinite(c->clutch_k) || c->clutch_k<0 ||
       !isfinite(c->clutch_rate) || c->clutch_rate<=0 ||
       !isfinite(c->launch_fraction) ||
       !isfinite(c->final_front) || c->final_front<=0 ||
       !isfinite(c->final_rear) || c->final_rear<=0 ||
       c->gear_count<1 || c->gear_count>6 ||
       !isfinite(c->ratio[0]) || c->ratio[0]>=0 || c->ratio[1]!=0)return 0;
    for(int k=0;k<4;k++)if(!isfinite(c->wheel_radius[k]) || c->wheel_radius[k]<=0)return 0;
    for(int k=2;k<c->gear_count+2;k++)if(!isfinite(c->ratio[k]) || c->ratio[k]<=0)return 0;
    for(int k=0;k<2;k++)if(!isfinite(c->theta_max[k]) || c->theta_max[k]<0 ||
       !isfinite(c->mu_peak[k]) || c->mu_peak[k]<0 || !isfinite(c->mu_slide[k]) || c->mu_slide[k]<0)return 0;
    for(int k=0;k<9;k++)if(!isfinite(c->torque_primary[k]) || c->torque_primary[k]<0 ||
       !isfinite(c->torque_secondary[k]) || c->torque_secondary[k]<0)return 0;
    for(int k=0;k<3;k++)if(!isfinite(c->engine_brake[k]) || c->engine_brake[k]<0)return 0;
    if(!isfinite(c->nos_capacity) || c->nos_capacity<0 || !isfinite(c->nos_torque) || c->nos_torque<0)return 0;
    return 1;
}

static float unit(float u){return u>0.0f?(u>1.0f?1.0f:u):0.0f;}
static float lerpf(float v,float t,float x){return (t-v)*x+v;}

/* Scalar tuning uses the installed descriptor and captured composed baseline. */
static int tune_scalar(const unsigned char *row,const DrvUpgrade *up,int id,
                       const TuneBaseline *base,float current,float *out) {
    if(!up || !up->tune || !up->tune_desc || up->ntune_desc<=0)return 0;
    const DrvTuneDesc *best=NULL;
    for(int i=0;i<up->ntune_desc;i++) {
        const DrvTuneDesc *d=&up->tune_desc[i];
        if(d->id==id && (!best || d->grade>best->grade))best=d;
    }
    if(!best)return 0;
    CdTuneDesc d={best->part,best->grade,best->id,best->rule,best->a,best->b};
    TuneRange range;
    if(!tune_range_car(row,0x890,base,&d,0,0,&range) || range.low>range.high)return 0;
    float n=((float)up->tune[id]-100.0f)*.01f;
    if(n>1)n=1;
    float x=current+n*(range.high-range.low);
    *out=fminf(range.high,fmaxf(range.low,x));
    return 1;
}
/* IDs 16 and 17 share a trade-off: each saved value is applied in ID
 * order against the captured baseline, and moves the other by the ratio of
 * their descriptor interval widths (0x5b48f5, 0x5b3100). */
static void tune_nitrous(const unsigned char *row,const DrvUpgrade *up,DrvCar *car) {
    if(!up || !up->tune || !up->tune_desc || up->ntune_desc<=0)return;
    const DrvTuneDesc *best[2]={NULL,NULL};
    for(int i=0;i<up->ntune_desc;i++) {
        const DrvTuneDesc *d=&up->tune_desc[i];
        if(d->id<16 || d->id>17)continue;
        int j=d->id-16;
        if(!best[j] || d->grade>best[j]->grade)best[j]=d;
    }
    if(!best[0] || !best[1])return;
    TuneBaseline base={0};TuneRange range[2];
    base.scalar[16]=car->nos_capacity;base.scalar[17]=car->nos_torque;
    for(int j=0;j<2;j++) {
        const DrvTuneDesc *p=best[j];
        CdTuneDesc d={p->part,p->grade,p->id,p->rule,p->a,p->b};
        if(!tune_range_car(row,0x890,&base,&d,0,0,&range[j]) ||
           !(range[j].high>range[j].low))return;
    }
    float v[2]={car->nos_capacity,car->nos_torque};
    for(int j=0;j<2;j++) {
        float n=fminf(1.0f,fmaxf(-1.0f,((float)up->tune[16+j]-100.0f)*.01f));
        float width=range[j].high-range[j].low;
        float x=fminf(range[j].high,fmaxf(range[j].low,base.scalar[16+j]+n*width));
        v[j]=x;
        v[1-j]=base.scalar[17-j]-(x-base.scalar[16+j])*
            (range[1-j].high-range[1-j].low)/width;
    }
    car->nos_capacity=v[0];car->nos_torque=v[1];
}
/* 0x5b2ed0: carry an unmet clamp through adjacent forward gears. */
static float tune_gear_set(float r[6],const float lo[6],const float hi[6],int i,float x) {
    float old=r[i], bounded=fmaxf(lo[i],fminf(hi[i],x));
    if(x==old)return 0;
    float residual=x-bounded;
    int next=x>old?i-1:i+1;
    if(next>=0 && next<6) {
        float target=next<i?fmaxf(r[next],x+.05f):fminf(r[next],x-.05f);
        if(target!=r[next])residual+=tune_gear_set(r,lo,hi,next,target);
    }
    r[i]=x-residual;
    return residual;
}

/* The six descriptors are needed even when fewer gears are installed: the
 * retail recursion can visit unused slots before clearing them. */
static void tune_gears(const DrvUpgrade *up,DrvCar *car) {
    if(!up || !up->tune || !up->tune_desc || up->ntune_desc<=0)return;
    if(car->gear_count<1 || car->gear_count>6)return;
    const DrvTuneDesc *desc[6]={0};
    for(int j=0;j<up->ntune_desc;j++) {
        const DrvTuneDesc *d=up->tune_desc+j;
        if(d->id>=10 && d->id<=15) {
            int i=d->id-10;
            if(!desc[i] || d->grade>desc[i]->grade)desc[i]=d;
        }
    }
    for(int i=0;i<6;i++)if(!desc[i])return;
    float share=car->rear_share, radius=share<.2f?car->wheel_radius[1]:
        share>.8f?car->wheel_radius[2]:(1-share)*car->wheel_radius[1]+share*car->wheel_radius[2];
    if(!isfinite(radius) || !isfinite(share) || !isfinite(car->shift_rpm) ||
       !isfinite(car->final_front) || car->final_front<=0 || radius<=0)return;
    float speed=(car->shift_rpm*0.10471966862678528f)/car->final_front;
    float low=(speed*radius)/111.75682f, high=(speed*radius)/1.1175681f;
    float base[6],ratios[6],lo[6],hi[6];
    for(int i=0;i<6;i++) {
        base[i]=i<car->gear_count?car->ratio[i+2]:0;
        ratios[i]=car->ratio[i+2];
        CdTuneDesc d={desc[i]->part,desc[i]->grade,desc[i]->id,desc[i]->rule,desc[i]->a,desc[i]->b};
        if(!tune_range_apply(&d,low,high,base[i],&lo[i],&hi[i]) || (i<car->gear_count && lo[i]>hi[i]))return;
    }
    for(int pass=0;pass<2;pass++)for(int i=0;i<car->gear_count;i++) {
        float n=((float)up->tune[i+10]-100.f)*.01f;
        if(n>1)n=1;
        float x=base[i]+n*(hi[i]-lo[i]);
        if(pass)x=fmaxf(lo[i],fminf(hi[i],x));
        tune_gear_set(ratios,lo,hi,i,x);
        for(int j=car->gear_count;j<6;j++)ratios[j]=0;
    }
    memcpy(car->ratio+2,ratios,sizeof ratios);
}

static void tune_tires(const unsigned char *row,const DrvUpgrade *up,DrvCar *car) {
    if(!up || !up->tune || !up->tune_desc || up->ntune_desc<=0)return;
    for(int axle=0;axle<2;axle++) {
        int id=19+axle;const DrvTuneDesc *best=NULL;
        for(int i=0;i<up->ntune_desc;i++) {
            const DrvTuneDesc *d=&up->tune_desc[i];
            if(d->id==id && (!best || d->grade>best->grade))best=d;
        }
        if(!best)continue;
        CdTuneDesc d={best->part,best->grade,best->id,best->rule,best->a,best->b};
        TuneBaseline base={0};TuneRange mean,a,b;
        base.scalar[id]=(car->mu_peak[axle]+car->mu_slide[axle])*.5f;
        if(!tune_range_car(row,0x890,&base,&d,0,1,&mean) ||
           !tune_range_car(row,0x890,&base,&d,0,0,&a) ||
           !tune_range_car(row,0x890,&base,&d,1,0,&b) ||
           mean.low>mean.high || mean.car_high<=mean.car_low)continue;
        float n=((float)up->tune[id]-100.0f)*.01f;if(n>1)n=1;
        float x=fminf(mean.high,fmaxf(mean.low,base.scalar[id]+n*(mean.high-mean.low)));
        float fraction=(fminf(mean.car_high,fmaxf(mean.car_low,x))-mean.car_low)/(mean.car_high-mean.car_low);
        car->mu_peak[axle]=a.car_low+(a.car_high-a.car_low)*fraction;
        car->mu_slide[axle]=b.car_low+(b.car_high-b.car_low)*fraction;
    }
}
void drv_tune_lowering(const unsigned char *row,const DrvUpgrade *up,float mount[4][3]) {
    TuneBaseline base={0};float source[4];
    for(int i=0;i<4;i++)memcpy(&source[i],row+0x128+0x30*i,4);
    /* Snapshot only IDs with an installed descriptor (0x5b47c2–0x5b4867). */
    if(up && up->tune && up->tune_desc)for(int j=0;j<up->ntune_desc;j++) {
        int id=up->tune_desc[j].id;
        if(id==3)base.scalar[3]=source[0]-mount[0][2];
        if(id==7)base.scalar[7]=source[2]-mount[2][2];
    }
    for(int axle=0;axle<2;axle++) {
        int id=axle?7:3;float value;
        if(tune_scalar(row,up,id,&base,base.scalar[id],&value))
            for(int i=2*axle;i<2*axle+2;i++)mount[i][2]=source[i]-value;
    }
}

/* TASK-BS: a stopped car must stay stopped. The forward channel is a body
 * velocity in m/s, so a body inside DRV_REST_SPEED travels under half a
 * millimetre per tick and the HUD already reads 0.00 km/h. There is
 * deliberately no driveline clause here: the wheel-side shaft speed carries the
 * engaged gear ratio, so any margin expressed against the idle engine speed is
 * gear-dependent and rejects the very ticks in which the car is sitting in gear
 * at its own idle, which is exactly when the brake has to hold. */
int drive_stage1_rest(float forward,const DrvCar *car) {
    if(!car)return 0;
    return fabsf(forward)<=DRV_REST_SPEED;
}
int drv_upgrade_has_tuning(const DrvUpgrade *up) {
    return up && up->tune && up->tune_desc && up->ntune_desc>0;
}
int drv_upgrade_level(float u){return (int)(unit(u)*3.0f+0.5f);}
float drv_upgrade_mass(float mass,float r450,float u){
    u=unit(u);
    if(u>0.0f && isfinite(r450) && r450>0.0f && r450<=2.0f)return mass*((r450-1.0f)*u+1.0f);
    return mass;
}

int stage1_car_read(const unsigned char *data,long length,const char *name,DrvCar *out) {
    return stage1_car_read_upgraded(data,length,name,NULL,out);
}

/* Career performance parts (docs/parity/PERF-PAINT.md), applied in retail order: weight, transmission, nitrous,
 * engine, turbo, ECU, tires. All blocks are in the same 0x890 record [data]: gearbox L1..L3 replace the stock
 * 0x2C0..0x2FF block with 0x460/0x4A0/0x4E0; the engine master add-curve 0x530 and engine brake 0x554 are added
 * scaled by the engine fraction; the ECU adds its rpm block (0x560/0x5A0/0x5E0 by level: idle, shift, max), torque
 * 0x5F0 and engine brake 0x614 scaled by its fraction; the turbo lerps the secondary torque to 0x620; nitrous sets
 * the bottle from 0x690 and the NOS torque from 0x69C; tyre grip lerps to the maximum 0x650/0x670. */
int stage1_car_read_upgraded(const unsigned char *data,long length,const char *name,const DrvUpgrade *up,DrvCar *out) {
    if(!data || !name || !out)return 0;
    long row=n2_global_car_record(data,length,name);
    if(row<0 || row>length-0x890)return 0;
    DrvCar c={0};
#define READ(field,offset) memcpy(&(field),data+row+(offset),sizeof(field))
    READ(c.mass,0x220);
    if(up && up->weight>0.0f){float r450;READ(r450,0x450);c.mass=drv_upgrade_mass(c.mass,r450,up->weight);}
    for(int i=0;i<4;i++){
        int w=0x120+0x30*i;
        if(n2_u32(data+row+w+0x18)!=(unsigned)i)return 0;
        READ(c.wheel_radius[i],w+0x10);
    }
    float tire=up?up->tires:0.0f;
    if(!(tire>=0.0f))tire=0.0f;
    if(tire>1.0f)tire=1.0f;
    for(int a=0;a<2;a++){
        int w=0x1e0+0x20*a,m=0x650+0x20*a;
        float pk,sl;
        READ(c.theta_max[a],w);READ(c.mu_peak[a],w+0xc);READ(c.mu_slide[a],w+0x10);
        READ(pk,m+0xc);READ(sl,m+0x10);
        if(tire>0.0f && isfinite(pk) && isfinite(sl) && pk>=c.mu_peak[a] && sl>=c.mu_slide[a] && pk<5.0f && sl<5.0f){
            c.mu_peak[a]+=tire*(pk-c.mu_peak[a]);c.mu_slide[a]+=tire*(sl-c.mu_slide[a]);
        }
    }
    int gl=up?up->gear_level:0, gb=(gl>=1&&gl<=3)?0x460+0x40*(gl-1):0x2c0;
    READ(c.launch_fraction,gb);READ(c.final_front,gb+0x8);READ(c.final_rear,gb+0xc);
    READ(c.rear_share,gb+0x10);READ(c.clutch_k,gb+0x14);
    c.gear_count=(int)n2_u32(data+row+gb+0x18);READ(c.clutch_rate,gb+0x1c);
    READ(c.ratio,gb+0x20);READ(c.idle_rpm,0x300);READ(c.shift_rpm,0x304);
    READ(c.max_rpm,0x308);READ(c.engine_inertia,0x30c);
    READ(c.torque_primary,0x310);READ(c.torque_secondary,0x334);READ(c.engine_brake,0x358);
    if(up && up->nitrous>0.0f){
        float cap,top,nt;READ(cap,0x3b0);READ(top,0x690);READ(nt,0x69c);
        if(isfinite(cap) && isfinite(top) && isfinite(nt) && cap>=0.0f && top>=cap && top<=60.0f && nt>=0.0f && nt<5.0f){
            c.nos_capacity=lerpf(cap,top,unit(up->nitrous));c.nos_torque=nt;
        }
    }
    if(up && up->engine>0.0f){
        float e=unit(up->engine);
        for(int i=0;i<DRV_TORQUE_SAMPLES;i++){
            float add;READ(add,0x530+4*i);
            if(isfinite(add) && add>=0.0f && add<5.0f)c.torque_primary[i]+=e*add;
        }
        for(int k=0;k<DRV_BRAKE_SAMPLES;k++){
            float add;READ(add,0x554+4*k);
            if(isfinite(add) && add>=0.0f && add<5.0f)c.engine_brake[k]+=e*add;
        }
    }
    if(up && up->turbo>0.0f){
        float t=unit(up->turbo);
        for(int i=0;i<DRV_TORQUE_SAMPLES;i++){
            float top;READ(top,0x620+4*i);
            if(isfinite(top) && top>=c.torque_secondary[i] && top<5.0f)c.torque_secondary[i]=lerpf(c.torque_secondary[i],top,t);
        }
    }
    if(up && up->ecu_level>=1 && up->ecu_level<=3){
        float ri,rs,rm;int hb=0x560+0x40*(up->ecu_level-1);
        READ(ri,hb);READ(rs,hb+4);READ(rm,hb+8);
        if(isfinite(ri) && isfinite(rs) && isfinite(rm) && ri>=0.0f && rs>=0.0f && rm>=0.0f && ri<=3000.0f && rs<=3000.0f && rm<=3000.0f){
            c.idle_rpm+=ri;c.shift_rpm+=rs;c.max_rpm+=rm;
        }
    }
    if(up && up->ecu>0.0f){
        float e=unit(up->ecu);
        for(int i=0;i<DRV_TORQUE_SAMPLES;i++){
            float add;READ(add,0x5f0+4*i);
            if(isfinite(add) && add>=0.0f && add<5.0f)c.torque_primary[i]+=e*add;
        }
        for(int k=0;k<DRV_BRAKE_SAMPLES;k++){
            float add;READ(add,0x614+4*k);
            if(isfinite(add) && add>=0.0f && add<5.0f)c.engine_brake[k]+=e*add;
        }
    }
    /* Tuning getters temporarily remove unique parts before capturing the baseline. */
    tune_nitrous(data+row,up,&c);
    /* Saved curve tuning operates on composed primary and secondary before
     * unique additions; the port stores primary without secondary. */
    if (up && up->tune && up->tune_desc && up->ntune_desc>0) {
        TuneBaseline baseline={0}; float primary[9], secondary[9];
        const DrvTuneDesc *selected[2]={NULL,NULL};
        for (int i=0;i<up->ntune_desc;i++) {
            const DrvTuneDesc *d=&up->tune_desc[i];
            if (d->id>=23 && d->id<=24 &&
                (!selected[d->id-23] || d->grade>selected[d->id-23]->grade))
                selected[d->id-23]=d;
        }
        for (int i=0;i<9;i++) {
            secondary[i]=c.torque_secondary[i];
            primary[i]=c.torque_primary[i]+secondary[i];
            baseline.curve[0][i]=primary[i]-secondary[i];
            baseline.curve[1][i]=secondary[i];
        }
        float target=tune_curve_sum(primary);
        for (int j=0;j<2;j++) if (selected[j]) {
            const DrvTuneDesc *s=selected[j];
            CdTuneDesc d={s->part,s->grade,s->id,s->rule,s->a,s->b};
            for (unsigned i=0;i<9;i++) {
                TuneRange range;
                if (tune_curve_range(data+row,0x890,&baseline,&d,i,c.idle_rpm,c.max_rpm,&range) && range.low<=range.high) {
                    float n=fmaxf(-1.f,fminf(1.f,((float)up->tune[23+9*j+i]-100.f)*.01f));
                    float requested=(float)((long double)range.baseline+(long double)n*((long double)range.high-range.low));
                    tune_curve_set(primary,secondary,23+j,i,requested,range.low,range.high);
                }
            }
        }
        if (selected[0] || selected[1]) {
            tune_curve_correct(primary,target);
            for (int i=0;i<9;i++) {
                c.torque_secondary[i]=secondary[i];
                c.torque_primary[i]=primary[i]-secondary[i];
            }
        }
    }
    /* The paired setter runs without unique additions (0x5b414f–0x5b416c): retail strips the
     * unique-tire additions (0x599d90, row+0x3d0..0x3dc) before every tuning get/set (0x5a7dd3,
     * 0x5b3fcc) and restores them afterwards (0x5997e0). Apply tire tuning exactly once, here. */
    tune_tires(data+row,up,&c);
    /* Unique flags in the retail upgrade builder at 0x5997e0. */
    unsigned unique = up ? up->unique : 0;
    if (unique & CRAT_UNIQUE_WEIGHT) {
        float reduction;
        READ(reduction, 0x3c0);
        c.mass *= 1.0f - reduction;
    }
    if (unique & CRAT_UNIQUE_TRANSMISSION) READ(c.rear_share, 0x3c4);
    if (unique & CRAT_UNIQUE_NITROUS) {
        float torque;
        READ(torque, 0x3c8);
        c.nos_torque += torque;
    }
    if (unique & CRAT_UNIQUE_TIRES) {
        float grip[4];
        READ(grip, 0x3d0);
        for (int a = 0; a < 2; a++) {
            c.mu_peak[a] += grip[a];
            c.mu_slide[a] += grip[a + 2];
        }
    }
    const unsigned torque_flags[] = {CRAT_UNIQUE_ENGINE, CRAT_UNIQUE_ECU, CRAT_UNIQUE_TURBO};
    for (unsigned part = 0; part < sizeof torque_flags / sizeof *torque_flags; part++) {
        if (!(unique & torque_flags[part])) continue;
        for (int i = 0; i < DRV_TORQUE_SAMPLES; i++) {
            float add;
            READ(add, 0x3e0 + 0x24 * part + 4 * i);
            if (part == 2) c.torque_secondary[i] += add;
            else c.torque_primary[i] += add;
        }
    }
    {
        TuneBaseline base={0}; float value;
        base.scalar[9]=c.final_front;
        if(tune_scalar(data+row,up,9,&base,c.final_front,&value))
            c.final_front=c.final_rear=value;
    }
    tune_gears(up,&c);
    /* Suspension, brakes and weight-inertia act on the Stage 3/4/5 readers. */
#undef READ
    if(!valid_car(&c) || drv_car_finalize(&c))return 0;
    *out=c;return 1;
}

int stage2_car_read(const unsigned char *data,long length,const char *name,ResCar *out) {
    return stage2_car_read_upgraded(data,length,name,NULL,out);
}
/* Speed governor (0x3A0): owning a limiter-removal part (components 45/46/51) zeroes it, i.e. no limit. */
int stage2_car_read_upgraded(const unsigned char *data,long length,const char *name,const DrvUpgrade *up,ResCar *out) {
    if(!data || !name || !out)return 0;
    long row=n2_global_car_record(data,length,name);
    if(row<0 || row>length-0x890)return 0;
    ResCar c;
    memcpy(&c.drag,data+row+0x370,4);memcpy(&c.front,data+row+0x374,4);
    memcpy(&c.rear,data+row+0x378,4);memcpy(&c.limit_mph,data+row+0x3a0,4);
    if(up) {
        /* TODO(0x5ac5d7-0x5ac657): verify installed-package selection before
         * treating this composed aero baseline as the retail value. */
        float a,b;
        memcpy(&a,data+row+0x6a0,4);memcpy(&b,data+row+0x6b0,4);
        c.front=(float)((double)c.front+unit(up->aero_front)*((double)a+b));
        memcpy(&a,data+row+0x6a4,4);memcpy(&b,data+row+0x6b4,4);
        c.rear=(float)((double)c.rear+unit(up->aero_rear)*((double)a+b));
        TuneBaseline base={0};
        for(int i=0;i<up->ntune_desc && up->tune_desc && up->tune;i++) {
            if(up->tune_desc[i].id==21)base.scalar[21]=c.front;
            if(up->tune_desc[i].id==22)base.scalar[22]=c.rear;
        }
        float value;
        if(tune_scalar(data+row,up,21,&base,c.front,&value))c.front=value;
        if(tune_scalar(data+row,up,22,&base,c.rear,&value))c.rear=value;
    }
    if(up && up->governor_off)c.limit_mph=0;
    if(!isfinite(c.drag)||c.drag<0||!isfinite(c.front)||c.front<0||
       !isfinite(c.rear)||c.rear<0||!isfinite(c.limit_mph)||c.limit_mph<0)return 0;
    *out=c;return 1;
}

int stage3_car_read(const unsigned char *data,long length,const char *name,BrkCar *out) {
    return stage3_car_read_upgraded(data,length,name,NULL,out);
}
/* Brakes (category 6): service, handbrake and bias each lerp from stock to the 0x6C0/0x6C4/0x6C8 top values. */
int stage3_car_read_upgraded(const unsigned char *data,long length,const char *name,const DrvUpgrade *up,BrkCar *out) {
    if(!data || !name || !out)return 0;
    long row=n2_global_car_record(data,length,name);
    if(row<0 || row>length-0x890)return 0;
    BrkCar car;
    memcpy(&car.service,data+row+0x384,4);memcpy(&car.handbrake,data+row+0x388,4);
    memcpy(&car.rear_share,data+row+0x38c,4);
    if(up && up->brakes>0.0f){
        float top[3],u=unit(up->brakes);memcpy(top,data+row+0x6c0,sizeof top);
        if(isfinite(top[0]) && isfinite(top[1]) && isfinite(top[2]) && top[0]>=0 && top[1]>=0 && top[2]>=0 && top[2]<=1){
            car.service=lerpf(car.service,top[0],u);car.handbrake=lerpf(car.handbrake,top[1],u);
            car.rear_share=lerpf(car.rear_share,top[2],u);
        }
    }
    if (up && (up->unique & CRAT_UNIQUE_BRAKES)) {
        float add;
        memcpy(&add, data + row + 0x3cc, sizeof add);
        car.service += add;
    }
    /* ID 18 uses the same descriptor interval and scalar setter as the
     * other simple fields (0x5b2980, 0x5b4127). */
    {
        TuneBaseline base={0}; float value;
        base.scalar[18]=car.rear_share;
        if(tune_scalar(data+row,up,18,&base,car.rear_share,&value))
            car.rear_share=value;
    }
    if(!isfinite(car.service)||car.service<0||!isfinite(car.handbrake)||car.handbrake<0||
       !isfinite(car.rear_share)||car.rear_share<0||car.rear_share>1)return 0;
    *out=car;return 1;
}
static int valid_lateral(const LatCar *c) {
    if(!c||!isfinite(c->gain)||c->gain<=0)return 0;
    for(int i=0;i<4;i++)for(int k=0;k<3;k++)if(!isfinite(c->mount[i][k]))return 0;
    if(c->mount[0][0]<=c->mount[3][0]||c->mount[0][1]<=c->mount[1][1])return 0;
    for(int k=0;k<2;k++)if(!isfinite(c->angle[k])||c->angle[k]<=0||
        !isfinite(c->reference[k])||c->reference[k]<=0||!isfinite(c->factor[k])||c->factor[k]<0)return 0;
    for(int k=0;k<3;k++)if(!isfinite(c->dimensions[k])||c->dimensions[k]<=0)return 0;
    return 1;
}
int stage4_car_read(const unsigned char *data,long length,const char *name,LatCar *out) {
    return stage4_car_read_upgraded(data,length,name,NULL,out);
}
/* Suspension (category 5): steering gain lerps to 0x6CC by the camber/coilover fraction; the wheel-z raise
 * (0x714 front, 0x718 rear) by the spring fraction keeps the mounts consistent with the Stage 5 reader. */
int stage4_car_read_upgraded(const unsigned char *data,long length,const char *name,const DrvUpgrade *up,LatCar *out) {
    if(!data||!name||!out)return 0;
    long row=n2_global_car_record(data,length,name);if(row<0||row>length-0x890)return 0;
    LatCar c={0};
    for(int i=0;i<4;i++)memcpy(c.mount[i],data+row+0x120+0x30*i,12);
    for(int a=0;a<2;a++){
        memcpy(&c.angle[a],data+row+0x1e0+0x20*a,4);
        memcpy(&c.reference[a],data+row+0x1e4+0x20*a,4);
        memcpy(&c.factor[a],data+row+0x1e8+0x20*a,4);
    }
    memcpy(c.dimensions,data+row+0x224,12);memcpy(&c.gain,data+row+0x380,4);
    if(up){
        float top,raise[2];memcpy(&top,data+row+0x6cc,4);memcpy(raise,data+row+0x714,8);
        if(up->steer>0.0f && isfinite(top) && top>0.0f)c.gain=lerpf(c.gain,top,unit(up->steer));
        if(up->suspension>0.0f)for(int i=0;i<4;i++)if(isfinite(raise[i/2]))c.mount[i][2]+=raise[i/2]*unit(up->suspension);
    }
    {
        TuneBaseline base={0}; float value;
        base.scalar[8]=c.gain;
        if(tune_scalar(data+row,up,8,&base,c.gain,&value))c.gain=value;
    }
    drv_tune_lowering(data+row,up,c.mount);
    if(!valid_lateral(&c))return 0;
    *out=c;return 1;
}
int stage4_drive_lateral(Stage1Drive *s,const LatCar *car,float inverse,float damping) {
    if(!s||!s->ready||!valid_lateral(car)||!isfinite(inverse)||inverse<=0||!isfinite(damping)||damping<0)return -1;
    s->lateral_car=*car;s->lateral_ready=1;s->inverse_yaw_inertia=inverse;s->yaw_damping=damping;
    s->steering=(LatCommand){.previous_limit=45};s->yaw_rate=s->yaw_momentum=0;
    memset(s->wheel_angle,0,sizeof s->wheel_angle);memset(s->input_history,0,sizeof s->input_history);
    s->previous_mapped=0;s->input_cursor=s->rate_cursor=0;
    for(int k=0;k<9;k++)s->rate_history[k]=1;
    return 0;
}
int stage3_drive_brakes(Stage1Drive *s,const BrkCar *car,unsigned locks,int relief_disabled) {
    if(!s || !s->ready || drv_brakes_supply(&s->drivetrain,car,locks,relief_disabled,1))return -1;
    s->initial_lock_mask=locks;
    return 0;
}
void stage1_drive_controls(Stage1Drive *s,int manual,int up,int down) {
    if(!s || !s->ready)return;
    const Drivetrain *d=&s->drivetrain;
    int held=(up?1:0)|(down?2:0),pressed=held&~s->shift_previous;
    s->shift_previous=held;manual=!!manual;
    if(manual!=s->transmission_manual) {
        s->transmission_manual=manual;
        s->manual_gear=d->gear==DRV_GEAR_N?2:d->gear;      /* the car's gear (0x4072b0); first from a standing start (0x40732f) */
    }
    if(!manual || s->start_hold || s->manual_gear==DRV_GEAR_R)return;       /* 0x408016, 0x4080fd */
    if((pressed&1) && s->manual_gear<d->car.gear_count+1)s->manual_gear++;  /* 0x408010 */
    if((pressed&2) && s->manual_gear>=2)s->manual_gear--;                   /* 0x4080f7: from first to neutral */
}
int stage1_drive_command(const Stage1Drive *s,int reverse) {
    if(reverse)return DRV_GEAR_R;                                           /* 0x407cbe */
    if(!s->transmission_manual)return DRV_CMD_AUTO;
    return s->manual_gear==DRV_GEAR_R?2:s->manual_gear;                     /* forward again: first (0x407e4e, 0x407310) */
}
void stage1_drive_frame_begin(Stage1Drive *s,const DrvInput *input,float dt) {
    if(s->transmission_manual)s->manual_gear=s->start_hold?2:input->gear_cmd;
    drv_frame_begin(&s->drivetrain,input,dt,-1);
}
int stage1_drive_init(Stage1Drive *s,const DrvCar *car,const ResCar *resistance,float reduction) {
    if(!s || !valid_car(car) || !resistance || !isfinite(reduction)||reduction<0||reduction>1)return -1;
    const float fields[]={resistance->drag,resistance->front,resistance->rear,resistance->limit_mph};
    for(unsigned k=0;k<sizeof fields/sizeof *fields;k++)if(!isfinite(fields[k])||fields[k]<0)return -1;
    Stage1Drive fresh={0};DrvTune tune;drv_tune_default(&tune);
    tune.is_player=1;tune.stability_off=1;
    if(drv_init(&fresh.drivetrain,car,&tune))return -1;
    fresh.resistance_car=*resistance;
    fresh.resistance_input=(ResInput){.scale=1,.reduction=reduction,.enable=1,.surface=1,.stabilize=1};
    for(int k=0;k<4;k++)fresh.body_surface[k]=fresh.rolling_surface[k]=1;
    fresh.body.mass=car->mass;res_post(&fresh.body,0);
    fresh.nos_capacity=fresh.nos_remaining=car->nos_capacity;
    fresh.contact_age=-1;fresh.ready=1;*s=fresh;return 0;
}
void stage1_drive_carry(Stage1Drive *s,const float delta[3],float yaw) {
    if(!s || !s->dynamic_initialized)return;
    float c=cosf(yaw),n=sinf(yaw);
    float *axis[3]={s->motion.axes.forward,s->motion.axes.lateral,s->motion.axes.up};
    for(int i=0;i<3;i++) {
        float x=axis[i][0],y=axis[i][1];
        axis[i][0]=c*x-n*y;axis[i][1]=n*x+c*y;
    }
    for(int k=0;k<3;k++)s->motion.position[k]+=delta[k];
}
void stage1_drive_reset(Stage1Drive *s,const float velocity[2],float heading) {
    if(!s || !s->ready)return;
    /* Keep supplied tuning/environment while resetting dynamic state. */
    Stage1Drive previous=*s;
    stage1_drive_init(s,&previous.drivetrain.car,&previous.resistance_car,previous.resistance_input.reduction);
    s->drivetrain.tune.stability_off=previous.drivetrain.tune.stability_off;
    stage1_drive_class(s,previous.drivetrain.perf_class);
    if(previous.drivetrain.brakes.enabled)
        stage3_drive_brakes(s,&previous.drivetrain.brakes.car,previous.initial_lock_mask,previous.drivetrain.brakes.relief_disabled);
    if(previous.lateral_ready)stage4_drive_lateral(s,&previous.lateral_car,previous.inverse_yaw_inertia,previous.yaw_damping);
    if(previous.contact_ready) {
        stage5_drive_contacts(s,&previous.contacts.car,previous.contact_query,previous.contact_user);
        s->contact_event=previous.contact_event;s->contact_v0=previous.contact_v0;s->contact_s0=previous.contact_s0;
    }
    if(previous.dynamic_body) {
        stage5_drive_body(s,&previous.body_car,previous.inertia_selector,previous.body_race,previous.impulses_suppressed);
        s->session=previous.session;s->body_gravity=previous.body_gravity;s->body_observe=previous.body_observe;s->body_observe_user=previous.body_observe_user;
    }
    s->transmission_manual=previous.transmission_manual;s->manual_gear=2;
    s->shift_previous=previous.shift_previous;
    /* Preserve renderer event serial across resets, but restart shift history. */
    s->flame.count=previous.flame.count;s->flame.last_value=previous.flame.last_value;
    /* The bottle survives a respawn: no refill, no state change. */
    s->nos_remaining=previous.nos_remaining;s->nos_on=previous.nos_on;s->drivetrain.nos_level=previous.drivetrain.nos_level;
    s->resistance_input=previous.resistance_input;
    memcpy(s->body_surface,previous.body_surface,sizeof s->body_surface);
    memcpy(s->rolling_surface,previous.rolling_surface,sizeof s->rolling_surface);
    s->damage_mask=previous.damage_mask;s->state_code=previous.state_code;
    s->alternate_movement=previous.alternate_movement;s->disable_stabilize=previous.disable_stabilize;
    s->drift_data=previous.drift_data;s->drift_base=previous.drift_base;s->drift_layout=previous.drift_layout;s->drift_difficulty=previous.drift_difficulty;
    memcpy(s->drift_upgrade,previous.drift_upgrade,sizeof s->drift_upgrade);
    float v=(velocity[0]*cosf(heading)+velocity[1]*sinf(heading))*PHYS_TICKRATE;
    for(int k=0;k<4;k++) {
        s->drivetrain.wheel[k].omega=v/s->drivetrain.car.wheel_radius[k];
        /* Saved-state entry explicitly supplies direction from host velocity. */
        brk_direction_post(&s->drivetrain.wheel[k].omega,&s->drivetrain.wheel[k].dir);
    }
    for(int k=0;k<2;k++)s->body.momentum[k]=s->body.mass*velocity[k]*PHYS_TICKRATE;
    res_post(&s->body,0);
    s->exported_forward=v;
    if(s->contact_ready){s->contacts.exported_forward=v;s->contacts.exported_speed=fabsf(v);}
}
int stage1_drive_reconfigure(Stage1Drive *s,const DrvCar *car,const ResCar *resistance,
    const BrkCar *brakes,const LatCar *lateral,const CtCar *contacts,const BodyCar *body,
    const float velocity[2],float heading) {
    if(!s||!s->ready||!car||!resistance||!brakes||!lateral||!contacts||!body||!velocity)return -1;
    Stage1Drive fresh;
    if(stage1_drive_init(&fresh,car,resistance,s->resistance_input.reduction) ||
       stage3_drive_brakes(&fresh,brakes,s->initial_lock_mask,s->drivetrain.brakes.relief_disabled) ||
       stage4_drive_lateral(&fresh,lateral,1/lat_inertia(car->mass,lateral->dimensions),s->yaw_damping) ||
       (s->contact_ready && stage5_drive_contacts(&fresh,contacts,s->contact_query,s->contact_user)) ||
       (s->dynamic_body && stage5_drive_body(&fresh,body,s->inertia_selector,s->body_race,s->impulses_suppressed)))return -1;
    fresh.drivetrain.tune.stability_off=s->drivetrain.tune.stability_off;
    stage1_drive_class(&fresh,s->drivetrain.perf_class);
    fresh.session=s->session;fresh.body_gravity=s->body_gravity;
    fresh.body_observe=s->body_observe;fresh.body_observe_user=s->body_observe_user;
    fresh.contact_event=s->contact_event;fresh.contact_v0=s->contact_v0;fresh.contact_s0=s->contact_s0;
    /* A smaller bottle keeps what fits; without a kit nothing burns. */
    fresh.nos_remaining=fmaxf(0,fminf(s->nos_remaining,fresh.nos_capacity));
    if(fresh.nos_remaining>0){fresh.nos_on=s->nos_on;fresh.drivetrain.nos_level=s->drivetrain.nos_level;}
    fresh.resistance_input=s->resistance_input;
    memcpy(fresh.body_surface,s->body_surface,sizeof fresh.body_surface);
    memcpy(fresh.rolling_surface,s->rolling_surface,sizeof fresh.rolling_surface);
    fresh.damage_mask=s->damage_mask;fresh.state_code=s->state_code;
    fresh.alternate_movement=s->alternate_movement;fresh.disable_stabilize=s->disable_stabilize;
    fresh.transmission_manual=s->transmission_manual;fresh.manual_gear=2;
    fresh.shift_previous=s->shift_previous;
    if(s->drift_data) {
        fresh.resistance_input.alternate=s->drift_base.alternate;
        DrvUpgrade mode={.weight=s->drift_upgrade[0],.mode_transmission=s->drift_upgrade[1],
            .mode_suspension=s->drift_upgrade[2],.brakes=s->drift_upgrade[3],.tires=s->drift_upgrade[4],.mode_aero=s->drift_upgrade[5]};
        stage1_drive_drift(&fresh,s->drift_data,&mode);fresh.drift_difficulty=s->drift_difficulty;
    }
    stage1_drive_reset(&fresh,velocity,heading);
    *s=fresh;return 0;
}
int stage1_drag_config(const Stage1Drive *s,N2PhysicsAttr *source,PhysDragConfig *config) {
    if(!s||!s->ready||!source||!config)return 0;
    const DrvCar *car=&s->drivetrain.car;
    N2PhysicsAttr next={0};
    next.mass_tonnes=car->mass;next.idle_rpm=car->idle_rpm;
    next.redline_rpm=car->shift_rpm;next.limiter_rpm=car->max_rpm;next.rear_drive=car->rear_share;
    memcpy(next.torque,car->torque,sizeof next.torque);
    N2GearboxAttr *box=&next.gearbox[0];
    box->final_drive=car->final_front;box->reverse=car->ratio[0];box->gear_count=car->gear_count;
    for(int i=0;i<car->gear_count && i<6;i++)box->forward[i]=car->ratio[i+2];
    PhysDragConfig candidate={&next,car->wheel_radius[0]*(1-car->rear_share)+
        car->wheel_radius[2]*car->rear_share,s->resistance_car.drag,0,0};
    if(!phys_drag_config_valid(&candidate))return 0;
    *source=next;candidate.source=source;*config=candidate;return 1;
}
float stage1_drag_nos_torque(const void *state,float rpm,int gear) {
    const Stage1Drive *s=state;
    if(!s || !s->ready || !s->nos_on || !(s->nos_remaining>0) || s->drivetrain.nos_level<=0)return 0;
    const Drivetrain *d=&s->drivetrain;
    double full=drv_engine_torque_nos_at(&d->car,&d->tune,gear+1,0,rpm,1,d->nos_level);
    double stock=drv_engine_torque_nos_at(&d->car,&d->tune,gear+1,0,rpm,1,0);
    return isfinite(full-stock) && full>stock?(float)(full-stock):0;
}
void stage1_nos_fill(Stage1Drive *s){
    if(!s)return;
    s->nos_remaining=s->nos_capacity;s->nos_on=0;s->drivetrain.nos_level=0;
}
float stage1_nos_fraction(const Stage1Drive *s){
    if(!s || !(s->nos_capacity>0.0f))return 0;
    float f=s->nos_remaining/s->nos_capacity;
    return f>0.0f?f:0.0f;
}
int stage1_nos_update(Stage1Drive *s,int pressed,float dt){
    if(!s || !s->ready)return 0;
    if(!(s->nos_capacity>0.0f)){s->nos_on=0;s->drivetrain.nos_level=0;return 0;}
    if(!pressed)s->nos_on=0;
    else if(!s->nos_on && s->nos_remaining>0.0f)s->nos_on=1;
    if(s->nos_on){
        s->nos_remaining-=dt>0.0f?dt:0.0f;
        if(s->nos_remaining<=0.0f){s->nos_remaining=0;s->nos_on=0;}
    }
    float f=stage1_nos_fraction(s);
    /* Retail level thresholds at 0x7a1790. */
    int level=!s->nos_on?0:f>1.7f?3:f>1.4f?2:f>0.0f?1:0;
    s->drivetrain.nos_level=level;return level;
}
float stage1_drive_rpm(const Stage1Drive *s){return s->drivetrain.omega_e*DRV_KR;}
int stage1_drive_gear(const Stage1Drive *s){return s->drivetrain.gear-1;}

/* Planar adapter: the independent suspension supplies the body-up constraint.
 * Keep vertical aero load/moments as diagnostics; no invented load feedback. */
static void prepare(Stage1Drive *s,DrvEnv *env,const ResBasis *basis,int host_hold) {
    Drivetrain *d=&s->drivetrain;
    res_prepare_aero(&s->body,&s->resistance_car,&s->resistance_input,basis,&s->aero);
    s->body.force[2]=0;
    if(s->lateral_ready) {
        DrvBodyPlanar coupling={.mass=d->car.mass,.inv_iz=s->inverse_yaw_inertia,
            .ex=(float)res_dot(s->body.force,basis->forward),
            .ey=(float)res_dot(s->body.force,basis->lateral)};
        for(int i=0;i<4;i++) {
            memcpy(coupling.pos[i],s->lateral_car.mount[i],sizeof coupling.pos[i]);
            float a=s->wheel_angle[i];coupling.head[i][0]=cosf(a);coupling.head[i][1]=sinf(a);
            coupling.lat[i][0]=-sinf(a);coupling.lat[i][1]=cosf(a);
            /* drv_prepare_tyre applies wT once, after this unweighted curve. */
            env->wheel[i].lateral_grip_force=lat_grip(env->wheel[i].load,s->lateral_car.angle[i/2],
                s->lateral_car.reference[i/2],s->lateral_car.factor[i/2],
                env->wheel[i].slip_angle,env->wheel[i].vx,1);
        }
        drv_couple(d,env,drv_body_accel_planar,&coupling);
    } else {
        DrvBodyStraight coupling={.mass=d->car.mass,.ex=(float)res_dot(s->body.force,basis->forward)};
        drv_couple(d,env,drv_body_accel_straight,&coupling);
    }
    memset(s->prepared_wheel,0,sizeof s->prepared_wheel);memset(s->prepared_moment,0,sizeof s->prepared_moment);
    for(int i=0;i<4;i++)if(env->wheel[i].contact&&!host_hold) {
        float f[2]={d->force_long[i],0},m=0;
        if(s->lateral_ready) {
            f[0]=0;lat_accumulate(f,&m,s->lateral_car.mount[i],s->wheel_angle[i],d->force_long[i],d->force_lat[i]);
        }
        for(int k=0;k<2;k++) {
            s->prepared_wheel[i][k]=f[0]*basis->forward[k]+f[1]*basis->lateral[k];
            s->body.force[k]+=s->prepared_wheel[i][k];
        }
        s->prepared_moment[i]=m;s->body.moment[2]+=m;
    }
    s->prepared=1;
}
static void sample_contacts(Stage1Drive *s,DrvEnv *env,const ResBasis *basis) {
    float forward=(float)res_dot(s->body.velocity,basis->forward);
    env->body_speed=hypotf(s->body.velocity[0],s->body.velocity[1]);
    env->signed_forward=forward;env->planar_tyres=s->lateral_ready;
    float v[2]={forward,(float)res_dot(s->body.velocity,basis->lateral)};
    for(int i=0;i<4;i++) {
        if(s->lateral_ready){
            float u[2];lat_contact(v,s->yaw_rate,s->lateral_car.mount[i],s->wheel_angle[i],u,&env->wheel[i].vx,&env->wheel[i].vy);
            env->wheel[i].slip_angle=lat_slip(env->wheel[i].vx,env->wheel[i].vy);
        }else env->wheel[i].vx=forward;
    }
}
static ContactCurves contact_curves;
int stage1_drift_load(const char *root,DriftDriveData *out) {
    char path[1024];const char *source=getenv("OPENUG2_DRIFT_EXE");
    if(!root||!out)return 0;
    int length=source&&*source?snprintf(path,sizeof path,"%s",source):snprintf(path,sizeof path,"%s/speed2.exe",root);
    if(length<0||length>=(int)sizeof path)return 0;
    FILE *f=n2_data_fopen(path,"rb");if(!f)return 0;
    unsigned char *data=NULL;long n=0;int ok=0;
    if(!fseek(f,0,SEEK_END)&&(n=ftell(f))>0&&n<64*1024*1024&&!fseek(f,0,SEEK_SET)&&(data=malloc((size_t)n)))
        ok=fread(data,1,(size_t)n,f)==(size_t)n&&drift_drive_parse(data,(size_t)n,out);
    free(data);fclose(f);return ok;
}
static double drift_lerp(const float *p,int i,float u) {
    float level=(float)((double)u*3); /* category store, 0x5a681b */
    double fraction=(double)level*(double)(1.0f/3); /* 0x786348, read at 0x5a753d */
    return p[i]+((double)p[i+11]-p[i])*fraction;
}
void stage1_drive_drift(Stage1Drive *s,const DriftDriveData *data,const DrvUpgrade *up) {
    if(!s||!s->ready||(!data&&!s->drift_data))return;
    if(data&&!data->loaded)return;
    float u[6]={0};
    if(up){u[0]=unit(up->weight);u[1]=unit(up->mode_transmission);u[2]=unit(up->mode_suspension);
        u[3]=unit(up->brakes);u[4]=unit(up->tires);u[5]=unit(up->mode_aero);}
    if(data==s->drift_data&&!memcmp(u,s->drift_upgrade,sizeof u))return;
    if(s->drift_data) {
        s->drivetrain.car=s->drift_base.car;s->resistance_car=s->drift_base.resistance;
        s->contacts.car=s->drift_base.contacts;s->body_car=s->drift_base.body;
        s->drivetrain.brakes.car.rear_share=s->drift_base.brake_bias;
        s->resistance_input.alternate=s->drift_base.alternate;
    } else {
        s->drift_base=(DriftDriveBase){s->drivetrain.car,s->resistance_car,s->contacts.car,s->body_car,s->drivetrain.brakes.car.rear_share,s->resistance_input.alternate};
    }
    s->drift_data=data;memcpy(s->drift_upgrade,u,sizeof u);
    if(data) {
        DrvCar *c=&s->drivetrain.car;CtCar *ct=&s->contacts.car;
        s->resistance_input.alternate=1; /* 0x59e7cf: also on creation's first preparation */
        /* Drive layout before the mode changes its share (0x5a7755-0x5a779a). */
        s->drift_layout=drv_drive_class(c->rear_share);
        const float *p=data->profile[s->drift_layout];
        s->resistance_car.front*=drift_lerp(p,2,u[5]);s->resistance_car.rear*=drift_lerp(p,3,u[5]);
        ct->yaw_scale*=drift_lerp(p,4,u[0]);c->mass*=drift_lerp(p,5,u[0]);ct->mass=c->mass;
        ct->centre[2]=fmaxf(0,ct->centre[2]-drift_lerp(p,6,u[2])); /* 0x5a7678 */
        for(int i=0;i<2;i++){c->mu_peak[i]*=drift_lerp(p,7+i,u[4]);c->mu_slide[i]*=drift_lerp(p,9+i,u[4]);}
        s->drivetrain.brakes.car.rear_share=unit(s->drivetrain.brakes.car.rear_share+drift_lerp(p,0,u[3]));
        c->rear_share+=drift_lerp(p,1,u[1]);
        c->nos_capacity=0;s->nos_remaining=0;s->nos_on=0;s->drivetrain.nos_level=0;
        float selected[3];ct_inertia(ct,s->body_car.inertia,selected);s->body_car.yaw_scale=ct->yaw_scale;
        drv_car_finalize(c);
    }
    s->nos_capacity=s->drivetrain.car.nos_capacity;s->body.mass=s->drivetrain.car.mass;
    if(s->lateral_ready)s->inverse_yaw_inertia=1/lat_inertia(s->body.mass,s->lateral_car.dimensions);
    s->prepared=0;
}
/* 0x5ac260: applied along body up only while steering and slide have the same
 * sign and at least two wheels touch. Values and knots belong to the executable. */
float stage1_drift_yaw(const Stage1Drive *s,float sigma,float steer) {
    const DriftDriveData *d=s->drift_data;
    if(!d||sigma*steer<=0||s->resistance_input.contacts<2)return 0;
    float share=s->drivetrain.car.rear_share;
    int layout=drv_drive_class(share);
    int difficulty=s->drift_difficulty<0?0:s->drift_difficulty>2?2:s->drift_difficulty;
    /* 0x5ac34d selects curve 1 for type 2 opponents. Local drivers are type 1. */
    return drift_yaw_curve(d,!s->drivetrain.tune.is_player,fabsf(sigma))*d->yaw[layout][difficulty]*steer;
}
int stage1_contact_curves(const char *root) {
    char path[1024];
    if(!root || snprintf(path,sizeof path,"%s/speed2.exe",root)>=(int)sizeof path)return 0;
    FILE *f=n2_data_fopen(path,"rb");if(!f)return 0;
    unsigned char *data=NULL;long n=0;int ok=0;
    if(!fseek(f,0,SEEK_END) && (n=ftell(f))>0 && n<64*1024*1024 && !fseek(f,0,SEEK_SET) && (data=malloc((size_t)n)))
        ok=fread(data,1,(size_t)n,f)==(size_t)n && cm_parse(data,(size_t)n,&contact_curves);
    free(data);fclose(f);return ok;
}
void stage1_contact_touch(Stage1Drive *s,float top_speed) {
    if(!s || !s->ready)return;
    s->contact_age=0;s->contact_top=top_speed;
}
float stage1_contact_event(Stage1Drive *s,float dt) {
    if(s->contact_age>=0 && s->contact_age<CM_GRIP_S)s->contact_age+=dt;
    return cm_grip_event(&contact_curves,s->contact_age);
}
void stage1_steering_frame(Stage1Drive *s,float raw,const ResBasis *basis) {
    /* Host U4-1/2 choice: fixed 60 Hz box averages, zero input/one rate seeds.
     * These are explicit producers, not asserted original timed histories. */
    float history=0,rate=0,mapped=lat_curve("I",raw);
    for(int i=0;i<33;i++)history+=s->input_history[i]/33;
    float sample=lat_curve("E",fabsf((mapped-s->previous_mapped)*PHYS_TICKRATE));
    s->rate_history[s->rate_cursor]=sample;s->rate_cursor=(s->rate_cursor+1)%9;
    for(int i=0;i<9;i++)rate+=s->rate_history[i]/9;
    LatFilter in={.raw=raw,.vctl=s->exported_forward,.history=history,.rate_history=rate,
        .old_degrees=lat_decode(s->steering.command),.previous_limit=s->steering.previous_limit,
        .sigma=s->contact_ready?lat_body_slip(s->contacts.exported_forward,s->contacts.exported_heading,s->contacts.exported_velocity):lat_body_slip((float)res_dot(s->body.velocity,basis->forward),basis->forward,s->body.velocity),
        .latch=s->steering.latch,.speed=hypotf(s->body.velocity[0],s->body.velocity[1]),
        .throttle=s->drivetrain.throttle,.brake=s->drivetrain.brake,.handbrake=s->contact_ready?s->drivetrain.handbrake:0,
        .gain=s->lateral_car.gain,.dt=1/PHYS_TICKRATE,
        .contact_cut=s->drift_data?0:1-cm_steer_share(&contact_curves,s->contact_age,s->exported_forward,s->contact_top),
        .drift=s->drift_data};
    s->steering=lat_filter(&in);s->previous_mapped=mapped;
    s->input_history[s->input_cursor]=mapped;s->input_cursor=(s->input_cursor+1)%33;
    lat_geometry(s->steering.command,s->lateral_car.mount[0][0]-s->lateral_car.mount[3][0],
        s->lateral_car.mount[0][1]-s->lateral_car.mount[1][1],s->wheel_angle);
}
float stage1_drive_step(Stage1Drive *s,float pos[3],float vel[2],float *heading,
    float *speed,float pedal,float steer,int handbrake,const PhysSurface *sf,
    const PhysVehicle *vh,const PhysRideState *ride) {
    if(!s || !s->ready)return 0;
    if(s->contact_ready)return stage5_drive_step(s,pos,vel,heading,speed,pedal,steer,handbrake,ride);
    if(!sf)sf=&PHYS_SURF_ROAD;
    Drivetrain *d=&s->drivetrain;ResBody *b=&s->body;
    s->wheel_travel=0;memset(s->wheel_angular_travel,0,sizeof s->wheel_angular_travel);
    ResBasis basis=res_basis_level(*heading);
    for(int k=0;k<2;k++) { b->velocity[k]=vel[k]*PHYS_TICKRATE;b->momentum[k]=b->mass*b->velocity[k]; }
    float forward=(float)res_dot(b->velocity,basis.forward);
    /* Host keyboard policy, retained from the Stage-1 playable adapter.
     * TASK-BS: this `forward` is likewise a body velocity in m/s, so the same
     * rest hold applies; see stage5_drive_step for the full reasoning. The
     * braking term stays the adapter's own, as does its handbrake override. */
    int rest=pedal<0&&drive_stage1_rest(forward,&d->car)&&!handbrake;
    if(rest)s->rest_hold+=1/PHYS_TICKRATE;
    else s->rest_hold=0;
    /* The direction latch itself is unchanged by TASK-BS: a brake pedal below the
     * deadband asks for reverse and a forward pedal cancels that ask at once. What the
     * rest hold gates is the gear *command* only (see reverse_now), because in this
     * adapter the latch is also what keeps a forward pedal out of the throttle, and
     * delaying the latch would delay the launch. */
    if(pedal<0&&forward<=.3f)s->reverse=1;
    if(pedal>0&&forward>=-.3f)s->reverse=0;
    /* Owner device report (build 25): rest must stop braking once it has earned reverse,
     * or a held pedal holds the still car forever and reverse never gets throttle. */
    int rest_braking=rest&&s->rest_hold<DRV_REST_REVERSE_S;
    int braking=(pedal<0&&!s->reverse)||(pedal>0&&s->reverse)||rest_braking;
    int reverse_now=s->reverse&&!(rest&&s->rest_hold<DRV_REST_REVERSE_S);
    DrvInput input={.throttle=braking||handbrake?0:fabsf(pedal),
        .brake=braking?fabsf(pedal):0,.handbrake=handbrake?1:0,
        .gear_cmd=stage1_drive_command(s,reverse_now)};
    if(s->start_hold){s->reverse=0;input=stage1_start_hold_input(&s->drivetrain,pedal);}
    unsigned mask=ride?ride->contact_mask:0;
    ResInput *r=&s->resistance_input;
    res_frame_inputs(r,s->state_code,s->alternate_movement,s->disable_stabilize,mask,s->body_surface);
    /* One shared scale/bonus; this ordinary adapter has no exceptional engine multiplier. */
    d->tune.torque_scale=r->scale;d->tune.torque_bonus=r->bonus;
    DrvEnv env;drv_env_default(&env);env.rear_grip_multiplier=1;
    for(int k=0;k<4;k++){
        env.wheel[k].contact=(mask>>k)&1u;
        env.wheel[k].load=env.wheel[k].contact?d->car.mass*9.8f/4:0;
        env.wheel[k].mu_peak_surface=env.wheel[k].mu_slide_surface=sf->accel;
        env.wheel[k].locked=d->brakes.enabled?d->brakes.locked[k]:0;
        env.wheel[k].roll_drag=s->rolling_surface[k];
        env.wheel[k].drag_flag=(s->damage_mask>>k)&1u;
        env.wheel[k].vx=forward;
    }
    sample_contacts(s,&env,&basis);
    /* Finish creation with zero pedals before this frame changes coefficients.
     * Existing prepared forces survive subsequent frame input changes (S3-7). */
    if(!s->prepared)prepare(s,&env,&basis,handbrake);
    d->env=env;
    if(d->brakes.enabled)for(int i=0;i<4;i++)d->env.wheel[i].locked=d->brakes.locked[i];
    stage1_drive_frame_begin(s,&input,1/PHYS_TICKRATE);r->throttle=d->throttle;
    if(s->lateral_ready)stage1_steering_frame(s,steer,&basis);
    float h;int n=drv_substep_count(1/PHYS_TICKRATE,&h);
    for(int k=0;k<n;k++){
        /* Remove previous tyre force when support is lost or Space hold engages.
         * Its prior prepared aero remains; there is no extra resistance pass. */
        for(int i=0;i<4;i++)if(!env.wheel[i].contact||handbrake) {
            for(int axis=0;axis<2;axis++) {
                b->force[axis]-=s->prepared_wheel[i][axis];
                s->prepared_wheel[i][axis]=0;
            }
            b->moment[2]-=s->prepared_moment[i];s->prepared_moment[i]=0;
        }
        ResDerivative derivative;res_derivative(b,&s->resistance_car,r,&basis,fabsf(s->yaw_rate),&derivative);
        /* Body derivative is collected before wheel/shaft integration. The
         * independent blocks share no state mutated by either Euler update. */
        for(int i=0;i<4;i++){float angle=h*d->wheel[i].omega;s->wheel_angular_travel[i]+=angle;s->wheel_travel+=angle*.25f;}
        if(s->lateral_ready) {
            float rate=s->yaw_rate;
            s->yaw_momentum=(float)(s->yaw_momentum+(double)h*(b->moment[2]-s->yaw_damping*s->yaw_momentum));
            s->yaw_rate=s->yaw_momentum*s->inverse_yaw_inertia;
            if(handbrake){rate=0;s->yaw_rate=s->yaw_momentum=0;}
            *heading=(float)(*heading+(double)h*rate);
        }
        res_integrate(b,&derivative,h);
        res_post(b,0);
        drv_integrate(d,h);
        basis=res_basis_level(*heading);
        forward=(float)res_dot(b->velocity,basis.forward);
        for(int i=0;i<4;i++){
            env.wheel[i].vx=forward;
            /* Space remains an explicit host hold, outside S3-8's deferred
             * nonzero handbrake producer. It does not assign service locks. */
            if(handbrake)d->wheel[i].omega=0;
        }
        sample_contacts(s,&env,&basis);
        prepare(s,&env,&basis,handbrake);
    }
    vel[0]=b->velocity[0]/PHYS_TICKRATE;vel[1]=b->velocity[1]/PHYS_TICKRATE;
    s->exported_forward=forward;
    if(s->lateral_ready) {
        if(mask)return phys_stage4_chassis_step(pos,vel,heading,speed,handbrake,sf,vh);
        pos[0]+=vel[0];pos[1]+=vel[1];*speed=forward/PHYS_TICKRATE;
        return fabsf(vel[0]*basis.forward[1]-vel[1]*basis.forward[0]);
    }
    if(mask)return phys_stage1_chassis_step(pos,vel,heading,speed,steer,handbrake,sf,vh);
    pos[0]+=vel[0];pos[1]+=vel[1];*speed=forward/PHYS_TICKRATE;
    return fabsf(vel[0]*basis.forward[1]-vel[1]*basis.forward[0]);
}

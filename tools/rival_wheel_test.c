/* Sound-only wheel observer. Installed profiles are optional. */
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include "rival_reduced.h"

static unsigned char *global_data(const char *root,long *len) {
    char path[1024];
    int k=snprintf(path,sizeof path,"%s/GLOBAL/GLOBALB.BUN",root);
    if(k<0 || (size_t)k>=sizeof path) return NULL;
    unsigned char *d=n2_read_file(path,len); if(d) return d;
    k=snprintf(path,sizeof path,"%s/GLOBAL/GlobalB.lzc",root);
    if(k<0 || (size_t)k>=sizeof path) return NULL;
    long n=0; unsigned char *packed=n2_read_file(path,&n);
    if(packed && n>=16 && n<=INT_MAX && !memcmp(packed,"JDLZ",4)) {
        uint32_t size=n2_u32(packed+8);
        if(size && size<(1u<<28)) { d=malloc(size); assert(d); *len=n2_jdlz(packed,(int)n,d,(int)size); if(*len<=0){free(d);d=NULL;} }
    }
    free(packed); return d;
}
static RivalWheelMotion motion(void) {
    RivalWheelMotion m={.contact_mask=15};
    for(int i=0;i<4;i++) {
        m.support[i]=PHYS_RIDE_G;
        m.ground[i]=CT_SURFACE_ID_DEFAULT;
    }
    return m;
}
static void holds(void) {
    unsigned a=0, b=0;
    for(unsigned tick=0;tick<300;tick++) {
        assert(rival_wheel_hold(&a,tick,60,0,15));
        assert(rival_wheel_hold(&b,tick,60,tick==200,15));
    }
    assert(!rival_wheel_hold(&a,300,60,0,15));
    assert(!rival_wheel_hold(&a,301,60,0,0));
    assert(rival_wheel_hold(&b,300,60,0,15));
    assert(rival_wheel_hold(&b,499,60,0,15));
    assert(rival_wheel_hold(&b,500,60,0,14));
    assert(rival_wheel_hold(&b,501,60,0,15));
    assert(rival_wheel_hold(&b,560,60,0,0));
    assert(!rival_wheel_hold(&b,620,60,0,15));
    assert(rival_wheel_hold(&a,700,60,1,15));
    assert(rival_wheel_hold(&a,999,60,0,15));
    assert(!rival_wheel_hold(&a,1000,60,0,15));
    assert(rival_wheel_hold(&a,0,60,0,15) && a==300);
    assert(!rival_wheel_hold(&a,300,60,0,15));
}
static void reject(void) {
    RivalWheelSpec p={0}; RivalWheelState s={0}, before; RivalWheelMotion m=motion();
    RivalSkidInput out={0}, old;
    memcpy(&before,&s,sizeof s); memcpy(&old,&out,sizeof out);
    assert(!rival_wheel_spec(NULL,NULL,0,NULL));
    assert(!rival_wheel_spec(&p,NULL,0,"CIVIC") && !p.ready);
    assert(!rival_wheel_step(&s,&p,&m,.016f,&out));
    assert(!memcmp(&s,&before,sizeof s) && !memcmp(&out,&old,sizeof out));
    unsigned char bad[64]={0}; assert(!rival_wheel_spec(&p,bad,sizeof bad,"CIVIC") && !p.ready);
}
static void profile(const unsigned char *data,long n,const char *name,int rear) {
    RivalWheelSpec p; assert(rival_wheel_spec(&p,data,n,name) && p.ready);
    if(rear) assert(p.drive.rear_share>.5f); else assert(p.drive.rear_share<.5f);
    RivalWheelMotion m={.staged=1}; RivalWheelState staged={0},idle={0}; RivalSkidInput a={0},b={0};
    for(int i=0;i<90;i++) assert(rival_wheel_step(&staged,&p,&m,1.f/60,&a));
    for(int i=0;i<4;i++)assert(a.wheel[i].spin==0 && a.wheel[i].side==0 && a.wheel[i].use==0);
    m=motion();
    for(int i=0;i<90;i++) assert(rival_wheel_step(&idle,&p,&m,1.f/60,&b));
    assert(staged.ready && idle.ready && staged.drive.omega_e>idle.drive.omega_e);
    assert(staged.drive.gear==DRV_GEAR_N);
    m.gas=1;
    /* With no motion at the patch the drive reports static grip. Feed the
     * observer a moving launch, since it cannot accelerate the host itself. */
    float peak=0;
    for(int i=0;i<120;i++) {
        m.forward=(i+1)*.05f;
        assert(rival_wheel_step(&staged,&p,&m,1.f/60,&a));
        peak=fmaxf(peak,a.wheel[rear ? 2 : 0].spin);
    }
    assert(staged.drive.gear>DRV_GEAR_N && isfinite(staged.drive.omega_e));
    assert(peak>0);
    RivalWheelState other={0}; RivalSkidInput c={0}; m=motion();
    assert(rival_wheel_step(&other,&p,&m,1.f/60,&c));
    assert(other.ready && other.drive.omega_e!=staged.drive.omega_e);
    other=(RivalWheelState){0}; assert(!other.ready);
    RivalWheelState saved; RivalSkidInput old;
    memcpy(&saved,&staged,sizeof saved); memcpy(&old,&a,sizeof old);
    assert(!rival_wheel_step(&staged,&p,&m,NAN,&a));
    assert(!memcmp(&saved,&staged,sizeof saved) && !memcmp(&old,&a,sizeof old));
    assert(!rival_wheel_step(&staged,&p,&m,0,&a));
    m.support[2]=NAN; assert(!rival_wheel_step(&staged,&p,&m,.01f,&a));
    m=motion(); m.contact_mask=(1u<<0)|(1u<<2); m.support[0]=4; m.support[1]=7; m.support[2]=13; m.support[3]=19;
    m.forward=8; m.lateral=2; m.yaw=.1f;
    for(int i=0;i<4;i++) a.wheel[i]=(RivalWheelSlip){99,99,99};
    assert(rival_wheel_step(&staged,&p,&m,1.f/60,&a));
    const DrvEnv *e=&staged.drive.env; float quarter=.25f*staged.drive.car.mass;
    assert(e->wheel[0].contact && !e->wheel[1].contact && !e->wheel[2].contact && e->wheel[3].contact);
    assert(fabsf(e->wheel[0].load-4*quarter)<1e-3f && fabsf(e->wheel[3].load-13*quarter)<1e-3f);
    assert(e->wheel[1].load==0 && e->wheel[2].load==0);
    assert(a.wheel[1].spin==0 && a.wheel[1].side==0 && a.wheel[1].use==0);
    assert(a.wheel[3].spin==0 && a.wheel[3].side==0 && a.wheel[3].use==0);
}
/* Use the same stock cases as the Drift class check. The installed GLOBAL
 * table remains the source of every profile and its reference speed. */
static void reduced_running(const RivalWheelSpec *spec) {
    RivalWheelMotion m=motion();
    RivalWheelState full={0};
    RivalReduced reduced={0};
    RivalSkidInput out={0};
    const float dt=1.f/60;
    m.forward=22;
    assert(rival_wheel_step(&full,spec,&m,dt,&out));
    for(int tick=0;tick<720;tick++) {
        m.gas=tick<240 ? 1 : 0;
        m.brake=tick>=360 && tick<480 ? 1 : 0;
        m.contact_mask=tick==175 ? 11 : 15;
        m.yaw=tick<120 ? .2f : tick<240 ? -.2f : 0;
        m.steer=(uint16_t)(int)(atanf(spec->wheelbase*m.yaw/m.forward)*(65536.f/6.28318530718f));
        assert(rival_reduced_step(&reduced,spec,&full,&m,m.forward,0,dt,&out));
        full.ready=0;
        assert(reduced.ready && reduced.gear>=2 && reduced.gear<=spec->drive.gear_count+1);
        assert(isfinite(reduced.rpm) && reduced.rpm>=spec->drive.idle_rpm && reduced.rpm<=spec->drive.max_rpm);
        for(int i=0;i<4;i++) {
            assert(isfinite(reduced.omega[i]) && isfinite(reduced.reaction[i]));
            assert(isfinite(out.wheel[i].spin) && isfinite(out.wheel[i].side) && !out.wheel[i].use);
        }
        if(tick==175) {
            assert(!out.wheel[2].spin && !out.wheel[2].side);
            assert(!reduced.reaction[3] && !reduced.load[3]);
        }
    }
    m.support[2]=NAN;
    assert(!rival_reduced_resume(&full,&reduced,spec,&m) && !full.ready);
    m.support[2]=PHYS_RIDE_G;
    assert(rival_reduced_resume(&full,&reduced,spec,&m) && full.ready);
    assert(full.drive.gear==reduced.gear && full.drive.target_gear==reduced.gear);
    assert(full.drive.mode==DRV_CLUTCH_LOCKED && full.drive.engage==1);
    for(int i=0;i<4;i++)assert(full.drive.wheel[i].omega==reduced.omega[i]);
    assert(rival_wheel_step(&full,spec,&m,dt,&out));
    assert(isfinite(full.drive.omega_e) && full.drive.gear==reduced.gear);
    for(int i=0;i<4;i++)assert(isfinite(out.wheel[i].spin) && isfinite(out.wheel[i].side));
}
static void stock_catalog(const unsigned char *data,long n) {
    CratData *rating=NULL;
    float untouched=123;
    assert(crat_parse(&rating,data,(size_t)n));
    assert(!crat_normalize_opponent_score(NULL,(size_t)n,0,&untouched));
    assert(!crat_normalize_opponent_score(data,7,0,&untouched));
    assert(!crat_normalize_opponent_score(data,(size_t)n,NAN,&untouched));
    assert(!crat_normalize_opponent_score(data,(size_t)n,0,NULL));
    assert(untouched==123);
    FILE *f=fopen("docs/cleanroom-driving-physics/test-vectors/s1_perf_class.csv","r");
    char line[512],name[128],source[64]; int flag,expected;
    assert(f && fgets(line,sizeof line,f));
    unsigned found=0;
    while(fgets(line,sizeof line,f)) {
        if(sscanf(line,"%127[^,],%63[^,],%d,%*f,%d",name,source,&flag,&expected)!=4 ||
           strcmp(source,"retail_stock") || flag)continue;
        RivalWheelSpec spec;
        DrvCar drive; ResCar air;
        assert(stage1_car_read(data,n,name,&drive) && stage2_car_read(data,n,name,&air));
        float speed=crat_top_speed(&drive,air.drag,air.limit_mph);
        assert(isfinite(speed) && speed>0);
        assert(rival_wheel_spec(&spec,data,n,name) && spec.ready);
        assert(spec.perf_class==expected);
        assert(spec.reference_mps==speed && rival_reference_speed(data,n,name)==speed);
        float score;
        assert(crat_stock_opponent_score(rating,name,&score));
        float expected_factor=.25f+.25f*fminf(1,fmaxf(0,score));
        assert(fabsf(spec.reduced.factor-expected_factor)<1e-6f);
        assert(spec.reduced.front==air.front && spec.reduced.rear==air.rear);
        reduced_running(&spec);
        found++;
    }
    assert(!ferror(f)); fclose(f);
    assert(found==31);
    crat_free(rating);
    printf("stock wheel profiles: %u passed\n",found);
}
int main(void) {
    holds(); reject(); const char *root=getenv("OPENUG2_DATA");
    if(!root || !*root) { puts("rival wheel installed profiles: SKIP (OPENUG2_DATA unset)"); return 0; }
    long n=0; unsigned char *d=global_data(root,&n); assert(d && n>0);
    RivalWheelSpec p; assert(!rival_wheel_spec(&p,d,n,"NO_SUCH_CAR") && !p.ready);
    stock_catalog(d,n);
    profile(d,n,"CIVIC",0); profile(d,n,"350Z",1);
    free(d); puts("rival wheel tests passed"); return 0;
}

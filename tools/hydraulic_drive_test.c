/* Run the real substep loop on a flat fixture with supplied requests. */
#define STAGE5_TEST_NO_MAIN
#include "drive_stage5_test.c"
#include "hydraulic_triggers.h"
#include "hydraulic_drive.h"

static void setup(Trace *t) {
    contact_init(t,0);
    t->drive.resistance_car=(ResCar){0};
    BodyCar body={.yaw_scale=t->drive.contacts.car.yaw_scale};
    float adjusted[3];
    ct_inertia(&t->drive.contacts.car,body.inertia,adjusted);
    assert(!stage5_drive_body(&t->drive,&body,1,0,1));
}
static void drive_tick(Trace *t) {
    tick5(t,0,0,0,NULL);
    assert(isfinite(t->drive.motion.position[2]));
}

typedef struct {
    unsigned substeps;
    float height, mount;
} Rise;
static void check_mount(void *user,const Stage1Drive *s,float h,int prepared) {
    Rise *r=user;
    assert(fabsf(h-1.0f/240)<1e-8f);
    if (prepared) r->substeps++;
    assert(fabsf(s->contacts.mount[0][2]-r->mount)<1e-6f);
    assert(fabsf(s->hydraulics.extension[0]-(r->height+r->substeps*h*.5f))<1e-6f);
}

static void strokes(void) {
    Trace t;setup(&t);
    Stage1Drive *s=&t.drive;
    HydraulicMotion *m=&s->hydraulics;
    float *up=s->hydraulic_input.extension.extension;
    up[0]=up[1]=1;
    Rise r={0};
    s->body_observe=check_mount;s->body_observe_user=&r;
    for (int i=0;i<2;i++) {
        r=(Rise){.height=m->extension[0],.mount=s->contacts.car.mount[0][2]-
            s->contacts.car.centre[2]-m->extension[0]};
        drive_tick(&t);
        assert(r.substeps==4 && m->status[0]==2 && m->status[1]==2);
        assert(!m->force && !m->extension[2] && !m->extension[3]);
    }
    s->body_observe=NULL;s->body_observe_user=NULL;
    HydraulicMotion saved=*m;
    s->hydraulic_events=1;
    drive_tick(&t);
    assert(!memcmp(m,&saved,sizeof saved));
    s->hydraulic_events=0;
    for (int i=0;i<25;i++) drive_tick(&t);
    assert(m->extension[0]==.2f && m->status[0]==1);
    assert(m->extension[1]==.2f && m->status[1]==1);
    assert(!hydraulic_keeps_awake(m,s->hydraulic_input.bounce.bounce));
    float high=s->motion.position[2];
    up[0]=up[1]=0;
    drive_tick(&t);
    assert(m->status[0]==3 && m->status[1]==3);
    for (int i=0;i<26;i++) drive_tick(&t);
    assert(!m->extension[0] && !m->extension[1] && !m->status[0] && !m->status[1]);
    printf("hydraulic front axle: COM at top %.6f m, after retract %.6f m\n",high,s->motion.position[2]);
}

static void bounce(void) {
    Trace t;setup(&t);
    Stage1Drive *s=&t.drive;
    HydraulicMotion *m=&s->hydraulics;
    float *bounce=s->hydraulic_input.bounce.bounce;
    for (int i=0;i<180;i++) drive_tick(&t);
    assert(s->body_rest==BODY_ASLEEP && !m->force);
    bounce[0]=bounce[1]=1;
    HydTriggers audio={0};
    int open=0,first=-1;
    for (int i=0;i<100;i++) {
        drive_tick(&t);
        assert(s->body_rest==BODY_AWAKE);
        HydEvents e=hydraulic_triggers_tick(&audio,m->status,m->force,0,0);
        if (e.direction==1) {
            assert(e.corner==2);
            open++;
        }
        if (m->force) {
            assert(m->extension[2]==.2f && m->extension[3]==.2f);
            assert(e.bounce && !(m->force&~3u));
            first=i;
            break;
        }
    }
    printf("hydraulic front bounce: first flag at tick %d, mask %u\n",first,m->force);
    assert(first>=23 && open==1);
    Stage1Drive before=*s;
    s->session.phase=DRIVE_SESSION_SUSPENDED;
    drive_tick(&t);
    s->session=before.session;
    assert(!memcmp(s,&before,sizeof *s));
    s->hydraulic_events=1;
    drive_tick(&t);
    assert(!m->force);
    stage1_drive_reset(s,t.v,t.h);
    assert(!s->hydraulic_events && !m->force && !m->extension[2] && !bounce[0]);
}

static void controls(Trace *t,HydraulicBindings *keys,int level,int blocked,int touched,int changed) {
    float pedal=(float)keys->throttle-keys->brake,steer=(float)keys->left-keys->right;
    int hb=0;
    assert(hydraulic_drive_begin(&t->drive,keys,level,blocked,&pedal,&steer,&hb)==changed);
    if(keys->pressure && keys->throttle)assert(!pedal);
    tick5(t,pedal,steer,hb,NULL);
    if(level)hydraulic_drive_end(&t->drive,touched);
}

static void installed(void) {
    Trace t;setup(&t);
    Stage1Drive *s=&t.drive;
    HydraulicBindings keys={.combined=128,.steering=128};
    controls(&t,&keys,2,0,0,1);
    keys.pressure=1;
    for (int i=0;i<15;i++)controls(&t,&keys,2,0,0,0);
    assert(s->hydraulic_input.button.mode==1);
    keys.throttle=1;
    controls(&t,&keys,2,0,1,0);
    HydraulicMotion top=s->hydraulics;
    assert(top.status[0]==2 && top.extension[0]>0 && s->hydraulic_events);
    for (int i=0;i<18;i++) {
        controls(&t,&keys,2,0,0,0);
        assert(s->hydraulics.extension[0]==top.extension[0]);
    }
    assert(!s->hydraulic_events);
    keys.throttle=0;
    for (int i=0;i<30;i++)controls(&t,&keys,2,0,0,0);
    assert(s->hydraulics.status[0]==1 && s->hydraulics.status[1]==1);
    assert(!s->hydraulics.status[2] && !s->hydraulics.status[3]);
    keys.pressure=0;
    controls(&t,&keys,2,1,0,0);
    assert(!s->hydraulic_input.enabled && s->hydraulics.status[0]==3);
    controls(&t,&keys,0,0,0,1);
    assert(!s->hydraulic_driver.level && !s->hydraulics.status[0] && !s->hydraulics.extension[0]);
    controls(&t,&keys,1,0,1,1);
    assert(s->hydraulic_driver.held && s->hydraulic_driver.now>4000);
    stage1_drive_reset(s,t.v,t.h);
    assert(!s->hydraulic_driver.now && !s->hydraulic_driver.level && !s->hydraulic_events);
}

static void prescribed_pose(void) {
    Trace t;contact_init(&t,0);
    t.drive.hydraulic_input.extension.extension[0]=1;
    tick5(&t,0,0,0,NULL);
    assert(!t.drive.hydraulics.extension[0] && !t.drive.hydraulics.status[0]);
}

int main(void) {
    strokes();
    bounce();
    installed();
    prescribed_pose();
    return 0;
}

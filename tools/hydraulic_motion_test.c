#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <string.h>
#include "hydraulic_motion.h"

static const float zero[4]={0};

static void pair_masks(void) {
    const unsigned expected[16]={0,0,0,12,0,0,32,12,0,32,0,12,3,3,3,12};
    for (unsigned bits=0;bits<16;bits++) {
        float bounce[4]={0};
        for (int i=0;i<4;i++) if (bits&(1u<<i)) bounce[i]=i%2 ? -1 : 1;
        assert(hydraulic_pair_mask(bounce)==expected[bits]);
    }
}

static void height(void) {
    CtWheel w[4]={{0}};
    HydraulicMotion m={{.1f,.125f,.2f,0},{0},0};
    const float target[4]={.6f,.5f,1,0};
    ResBody b={0};BodyMotion p={0};
    for (int e=-128;e<=127;e++) {
        HydraulicMotion n=m;
        hydraulic_motion_step(&n,target,zero,(int8_t)e,.125f,w,&b,&p);
        if (e>0) {
            assert(!memcmp(&n,&m,sizeof m));
            continue;
        }
        assert(n.status[0]==2 && n.status[1]==3 && n.status[2]==1 && n.status[3]==0);
        assert(fabsf(n.extension[0]-.12f)<1e-6f && n.extension[1]==.0625f);
        assert(n.extension[2]==.2f && n.extension[3]==0 && !n.force);
        assert(hydraulic_keeps_awake(&n,zero));
        hydraulic_motion_step(&n,zero,zero,0,1,w,&b,&p);
        assert(n.extension[0]==0 && n.status[0]==3 && n.status[1]==3 && n.status[2]==3);
        hydraulic_motion_step(&n,zero,zero,0,.001f,w,&b,&p);
        assert(!hydraulic_keeps_awake(&n,zero));
        assert(hydraulic_keeps_awake(&n,target));
    }
}

static void pair_preparation(void) {
    CtWheel w[4]={{0}};
    for (int i=0;i<4;i++) w[i].normal[2]=1;
    HydraulicMotion m={0};
    const float front[4]={1,1,0,0},side[4]={0,1,1,0};
    ResBody b={.mass=2};BodyMotion p={0};
    m.extension[3]=.1f;
    hydraulic_motion_step(&m,zero,front,0,.2f,w,&b,&p);
    assert(m.extension[2]==.1f && m.extension[3]==.2f && !m.force);
    hydraulic_motion_step(&m,zero,front,0,.2f,w,&b,&p);
    assert(m.extension[2]==.2f && m.status[2]==2 && m.status[3]==1);
    assert(m.force==3 && fabsf(b.momentum[2]-3.6f)<1e-5f && !b.velocity[2]);
    m=(HydraulicMotion){0};
    w[1].travel=nextafterf(-.01f,-1);
    hydraulic_motion_step(&m,zero,side,0,.2f,w,&b,&p);
    assert(!m.force);
    w[1].travel=-.01f;w[0].travel=-1;
    hydraulic_motion_step(&m,zero,side,0,.2f,w,&b,&p);
    assert(m.force==6 && !memcmp(m.extension,zero,sizeof zero));
    float held=b.momentum[2];
    hydraulic_motion_step(&m,zero,side,1,.2f,w,&b,&p);
    assert(m.force==6 && b.momentum[2]==held);
    b.velocity[2]=3;
    hydraulic_motion_step(&m,zero,side,0,.2f,w,&b,&p);
    assert(m.force==6 && b.momentum[2]==held);
}

static void impulses(void) {
    CtWheel w[4]={{0}};
    w[0].normal[2]=w[3].normal[2]=1;
    w[0].arm[0]=1;w[3].arm[0]=-1;
    const float side[4]={1,0,0,1};
    HydraulicMotion m={.force=2};
    BodyMotion p={.omega={0,1,0}};
    ResBody b={.mass=2,.force={7,8,9},.moment={6,5,4}};
    ResBody before=b;
    hydraulic_motion_step(&m,zero,side,0,1.0f/240,w,&b,&p);
    /* Front speed -1, rear +1. Only the rear contributes. */
    assert(m.force==10 && fabsf(b.momentum[2]-1.2f)<1e-5f);
    assert(p.angular_momentum[1]==b.momentum[2] && p.omega[1]==1);
    b.momentum[2]=0;
    assert(!memcmp(&b,&before,sizeof b));
    /* One active wheel. A short arm distinguishes angular impulse made
     * from the capped linear impulse from one made from the request. */
    const float one[4]={1,0,0,-1};
    b.mass=2000;p=(BodyMotion){0};m.force=0;
    w[0].arm[0]=.005f;
    hydraulic_motion_step(&m,zero,one,0,.1f,w,&b,&p);
    assert(m.force==1 && fabsf(b.momentum[2]-1000)<.001f);
    assert(fabsf(p.angular_momentum[1]+5)<1e-5f);
    w[0].arm[0]=3;w[0].arm[1]=4;
    hydraulic_motion_step(&m,zero,one,0,.1f,w,&b,&p);
    assert(fabsf(p.angular_momentum[0]-8)<1e-5f && fabsf(p.angular_momentum[1]+11)<1e-5f);
    /* Banked wheel. The impulse follows the normal in world space. */
    b=(ResBody){.mass=1,.velocity={1,0,0}};
    w[0].normal[0]=.6f;w[0].normal[2]=.8f;
    hydraulic_motion_step(&m,zero,one,0,.1f,w,&b,&p);
    assert(fabsf(b.momentum[0]-.432f)<1e-5f && fabsf(b.momentum[2]-.576f)<1e-5f);
}

int main(void) {
    pair_masks();
    height();
    pair_preparation();
    impulses();
    return 0;
}

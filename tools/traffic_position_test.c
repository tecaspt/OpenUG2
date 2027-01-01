#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "traffic_position.h"

static void position(void) {
    TrafficPosition front=traffic_position(10,0,1,0), right=traffic_position(0,-10,1,0);
    TrafficPosition back=traffic_position(-10,0,1,0), left=traffic_position(0,10,1,0);
    assert(front.metres==10 && front.pan==0);
    assert(right.pan==16384 && back.pan==32768 && left.pan==49151);
    assert(traffic_position(10,0,100,0).pan==front.pan);
    assert(traffic_position(0,10,0,7).pan==front.pan);
    assert(traffic_position(10,0,0,0).pan==0);
    assert(traffic_position(0,0,1,0).metres==0);
    assert(traffic_position(NAN,0,1,0).metres==-1);
    assert(traffic_position(0,0,INFINITY,0).metres==-1);
    assert(traffic_position(3.9f,0,1,0).metres==3);
    assert(traffic_position(1e9f,0,1,0).metres==32768);
    TrafficPosition diagonal=traffic_position(10,10,1,0);
    TrafficPosition rotated=traffic_position(-10,10,0,1);
    assert(diagonal.pan==rotated.pan);
    /* Close to a stereo-bin edge during a pass. */
    TrafficPosition pass=traffic_position(19.855225f,-5.093949f,-.87900567f,.47625998f);
    assert(pass.pan==30207);
    for (int i=0;i<=65536;i+=13) {
        double x=i/65536.;
        assert(traffic_asin_turn(-x)==-traffic_asin_turn(x));
        assert(traffic_asin_turn(x)>=0 && traffic_asin_turn(x)<=16384);
    }
}

static void doppler(void) {
    TrafficDoppler s={0}, before; float x;
    x=traffic_doppler_tick(&s,10,.1f); assert(x==1 && s.count==1);
    x=traffic_doppler_tick(&s,11,.1f); float away=343.f/353.f;
    assert(fabsf(x-(1+away)/2)<1e-6f);
    x=traffic_doppler_tick(&s,10,.1f); float toward=343.f/333.f;
    assert(fabsf(x-(1+away+toward)/3)<1e-6f);
    x=traffic_doppler_tick(&s,9,.1f);
    assert(fabsf(x-(1+away+2*toward)/4)<1e-6f && s.count==4);
    x=traffic_doppler_tick(&s,10,.1f);
    assert(fabsf(x-(2*away+2*toward)/4)<1e-6f && s.count==4);
    memcpy(&before,&s,sizeof s);
    assert(traffic_doppler_tick(&s,20,0)==x && !memcmp(&s,&before,sizeof s));
    assert(traffic_doppler_tick(&s,20,NAN)==x && !memcmp(&s,&before,sizeof s));
    assert(traffic_doppler_tick(&s,20,-1)==x && !memcmp(&s,&before,sizeof s));
    s=(TrafficDoppler){0};
    assert(traffic_doppler_tick(&s,-1,.1f)==1);
    assert(traffic_doppler_tick(&s,343,.1f)==1);
    assert(traffic_doppler_tick(&s,0,1)==1); /* singular relative speed */
    assert(traffic_doppler_tick(&s,0,.1f)==1);
    /* Repeated motion followed by four identical whole-metre distances
     * must return to exactly unity, including the last pitch bit. */
    s=(TrafficDoppler){0};
    for (int i=0;i<100;i++) {
        int d=(i*17)%61;
        traffic_doppler_tick(&s,d,.019f);
        traffic_doppler_tick(&s,d+1,.023f);
        for (int j=0;j<4;j++) x=traffic_doppler_tick(&s,d+1,.02f);
        assert(x==1 && s.sum==4);
    }
}

static void falloff(void) {
    OpsMix m={.loaded=1,.curve={2,2,4,2},.near_m={1,1,2,1},.far_m={80,80,30,80}};
    const struct {int metres;uint16_t pan;int db;} cases[]={
        {64,39301,-3401},{62,34171,-4531},{30,34978,-2420},
        {14,64005,-60},{33,30488,-2095},{4,9853,-4},{16,29989,-490}
    };
    for (unsigned i=0;i<sizeof cases/sizeof cases[0];i++) {
        TrafficPosition p={cases[i].metres,cases[i].pan};
        assert(traffic_spatial_db(&m,p)==cases[i].db);
    }
    assert(traffic_spatial_db(&m,(TrafficPosition){81,0})==-10000);
    assert(traffic_spatial_db(&m,(TrafficPosition){-1,0})==-10000);
    assert(traffic_spatial_db(NULL,(TrafficPosition){1,0})==-10000);
    for (int sector=0;sector<4;sector++) {
        int last=1;
        for (int d=1;d<=85;d++) {
            int value=traffic_spatial_db(&m,(TrafficPosition){d,(uint16_t)(sector*16384)});
            assert(value<=last); last=value;
        }
    }
}

int main(void) { position(); doppler(); falloff(); puts("traffic position tests passed"); return 0; }

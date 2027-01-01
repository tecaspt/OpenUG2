/* Retail live turbo boost (0x5a0f30) fixtures; GOLF stock T0=800 T2=7000 M=0.1 dt=1/60 mc=1. */
#include <stdio.h>
#include <math.h>
#include "turbo_boost.h"
#include "hud_asset.h"

static int fails;
#define NEAR(what,got,want) do{ double g_=(got),w_=(want); if(!(fabs(g_-w_)<1e-5)){ \
    printf("FAIL %s: got %.7f want %.7f\n",what,g_,w_); fails++; } }while(0)
#define NEAR3(what,got,want) do{ double g_=(got),w_=(want); if(!(fabs(g_-w_)<1e-3)){ \
    printf("FAIL %s: got %.7f want %.7f\n",what,g_,w_); fails++; } }while(0)
#define EQ(what,got,want) do{ if((got)!=(want)){ printf("FAIL %s: got %d want %d\n",what,(int)(got),(int)(want)); fails++; } }while(0)

static const float DT = 1.0f/60.0f;
static void tick(TurboBoost *t,float rpm,float u,int lim){ turbo_tick(t,DT,rpm,u,lim,800.0f,7000.0f); }
static TurboBoost mk(void){ TurboBoost t; turbo_init(&t,0.1f); return t; }

int main(void){
    TurboBoost t=mk();
    /* F1 */
    tick(&t,2350,0,0); NEAR("F1",t.boost,-0.0657895); EQ("F1 state",t.state,0);
    t=mk(); tick(&t,3900,0,0); NEAR("F1 3900",t.boost,-0.1315789);
    t=mk(); tick(&t,7000,0,0); NEAR("F1 7000",t.boost,-0.1315789);
    /* F2 */
    t=mk(); tick(&t,2350,0,0); tick(&t,2350,0.5f,0); EQ("F2 state",t.state,1); NEAR("F2 boost",t.boost,-0.0657895);
    /* F3 */
    t=mk(); t.state=1; tick(&t,7000,1,0); NEAR("F3",t.boost,0.0333333);
    t=mk(); t.state=1; tick(&t,3900,0.6f,0); NEAR("F3b",t.boost,0.0100000);
    t=mk(); t.state=1; int n=0; while(t.boost<0.1f/0.19f && n<100){ tick(&t,7000,1,0); n++; }
    EQ("F3c ticks",n,16); NEAR("F3c",t.boost,0.5263158);
    t=mk(); t.state=1; t.boost=0.3f; tick(&t,7000,0,1); EQ("F3d state",t.state,1); NEAR("F3d",t.boost,0.3);
    /* F4 */
    t=mk(); t.state=1; t.boost=0.1f/0.19f; tick(&t,5000,0,0);
    EQ("F4 state",t.state,2); NEAR("F4 timer",t.timer,1.0/60); NEAR("F4 lift",t.lift,0.5263158); NEAR("F4 boost",t.boost,0.5263158);
    /* F5 */
    static const double seq[16]={-0.263158,-0.252431,-0.022270,0.063194,0.045558,-0.039748,-0.145150,-0.219868,
        -0.230283,-0.178328,-0.103374,-0.059603,-0.077991,-0.139454,-0.186809,-0.175153};
    for(int k=0;k<16;k++){ char w[24]; snprintf(w,sizeof w,"F5 tick %d",k+1); tick(&t,5000,0,0); NEAR(w,t.boost,seq[k]); }
    EQ("F5 exit state",t.state,0);
    tick(&t,5000,0,0); NEAR("F5 tick17",t.boost,-0.1315789);
    /* HUD angles */
    NEAR3("hud n0",ha_retail_boost_angle(0,0),104);
    NEAR3("hud n-",ha_retail_boost_angle(-0.131579,0),88.474);
    NEAR3("hud n+",ha_retail_boost_angle(0.526316,0),166.105);
    NEAR3("hud d0",ha_retail_boost_angle(0,1),127);
    NEAR3("hud d-",ha_retail_boost_angle(-0.131579,1),131.079);
    NEAR3("hud d+",ha_retail_boost_angle(0.526316,1),110.684);

    /* No secondary torque, then the stock Lancer's installed 850–7500 rpm
       range. The round dial's asset axis is rotated by 180 degrees. */
    turbo_init(&t,0);
    tick(&t,5000,1,0); tick(&t,5000,1,0);
    EQ("no turbo state",t.state,0); NEAR("no turbo pressure",t.boost,0);
    turbo_init(&t,.085f);
    NEAR("Lancer zero",t.boost,0);
    NEAR3("Lancer round zero",ha_retail_boost_angle(t.boost,0),104);
    NEAR3("Lancer drag zero",ha_retail_boost_angle(t.boost,1),127);
    turbo_tick(&t,DT,7500,0,0,850,7500);
    NEAR("Lancer vacuum",t.boost,-0.1118421);
    NEAR3("Lancer round vacuum",ha_retail_boost_angle(t.boost,0),90.80263);
    NEAR3("Lancer drag vacuum",ha_retail_boost_angle(t.boost,1),130.4671);
    for(int k=0;k<=60;k++)turbo_tick(&t,DT,7500,1,0,850,7500);
    NEAR("Lancer max pressure",t.boost,0.4473684);
    NEAR3("Lancer round full",ha_retail_boost_angle(t.boost,0),156.7895);
    NEAR3("Lancer drag full",ha_retail_boost_angle(t.boost,1),113.1316);
    puts(fails?"turbo_boost_test FAILED":"turbo_boost_test ok");
    return fails!=0;
}

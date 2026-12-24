/* Steering limit and rear grip after touching another vehicle (src/contact_memory.h).
 * Usage: contact_memory_test [speed2.exe] - also compares the built-in shapes with a readable executable. */
#define STAGE5_TEST_NO_MAIN
#include "drive_stage5_test.c"
#include "contact_memory.h"
#include "car_rating.h"
#include <stdlib.h>

static void w32(unsigned char *p,uint32_t v){for(int k=0;k<4;k++)p[k]=v>>(8*k);}
static void wf(unsigned char *p,float f){uint32_t v;memcpy(&v,&f,4);w32(p,v);}
/* One-section image; the curve values are this test's own. */
static const float made[CM_CURVES][CM_KNOTS][2]={{{0,.1f},{.25f,.3f},{.5f,.6f},{.8f,1}},{{0,0},{.5f,.75f},{1.5f,1},{3,0}}};
static unsigned char *image(size_t *n){
 *n=0x5000;unsigned char *d=calloc(1,*n);assert(d);
 d[0]='M';d[1]='Z';w32(d+60,0x80);memcpy(d+0x80,"PE\0\0",4);d[0x86]=1;d[0x94]=0xe0;w32(d+0x80+24+28,0x400000);
 unsigned char *s=d+0x80+24+0xe0;w32(s+12,0x3e8000);w32(s+16,0x1b000);w32(s+20,0x1000);
 *n=0x1000+0x1b000;d=realloc(d,*n);assert(d);memset(d+0x5000,0,*n-0x5000);
 static const uint32_t at[2]={0x7e9f58,0x802570};
 for(int k=0;k<CM_CURVES;k++)for(int i=0;i<CM_KNOTS;i++)for(int j=0;j<2;j++)wf(d+0x1000+(at[k]-0x7e8000)+i*8+j*4,made[k][i][j]);
 return d;
}
static int near_(float a,float b){return fabsf(a-b)<1e-5f;}

static void curves(void){
 size_t n;unsigned char *d=image(&n);ContactCurves c={0};
 assert(cm_parse(d,n,&c)&&c.loaded&&!memcmp(c.curve,made,sizeof made));
 assert(!cm_parse(d,0x2000,&c)&&c.loaded);                     /* truncated: untouched */
 unsigned char *q=d+0x1000+0x1f58;
 wf(q+8,-1);assert(!cm_parse(d,n,&c));wf(q+8,.25f);
 wf(q+4,NAN);assert(!cm_parse(d,n,&c));wf(q+4,.1f);assert(cm_parse(d,n,&c));
 free(d);
 /* No touch, or the first second over: nothing changes. */
 assert(cm_steer_share(&c,-1,50,60)==1&&cm_steer_share(&c,0,50,60)==1&&cm_steer_share(&c,1,50,60)==1);
 assert(cm_grip_event(&c,-1)==0&&cm_grip_event(&c,0)==0&&cm_grip_event(&c,4)==0);
 /* Full cut from 70 % of top speed, none at rest, half way between. */
 assert(near_(cm_steer_share(&c,.25f,42,60),.3f)&&near_(cm_steer_share(&c,.25f,60,60),.3f));
 assert(near_(cm_steer_share(&c,.25f,0,60),1)&&near_(cm_steer_share(&c,.25f,21,60),.65f));
 assert(cm_steer_share(&c,.25f,42,0)==1);
 assert(near_(cm_grip_event(&c,1),.875f)&&near_(cm_grip_event(&c,2.25f),.5f)&&cm_grip_event(&c,3.5f)==0);
 /* The built-in shapes: steering only recovers; grip rises, holds and goes. */
 float last=0;
 for(float t=.01f;t<1.2f;t+=.01f){float v=cm_steer_share(NULL,t,60,60);assert(v>=last&&v>0&&v<=1);last=v;}
 assert(last==1);
 for(float t=.01f;t<4.5f;t+=.01f){
  float v=cm_grip_event(NULL,t),w=cm_grip_event(NULL,t+.01f);
  assert(v>=0&&v<=1&&(t<.5f?w>=v:w<=v+1e-6f)&&(t<2.01f||v==0));
 }
}
static void steering(void){
 /* Pad and keyboard lose limit; a wheel does not (0x41dfc0 sends it to 0x4061c0). */
 LatFilter in={.raw=1,.vctl=40,.history=.2f,.rate_history=1,.old_degrees=0,.speed=40,.gain=1,.dt=1};
 LatCommand whole=lat_filter(&in);in.contact_cut=.5f;LatCommand cut=lat_filter(&in);
 assert(near_(cut.limit,whole.limit*.5f)&&near_(cut.degrees,whole.degrees*.5f));
 in.analog=1;LatCommand wheel=lat_filter(&in);in.contact_cut=0;assert(lat_filter(&in).limit==wheel.limit);
 /* A command held past half keeps the earlier, larger limit: 0x405dc0 takes the maximum. */
 in=(LatFilter){.raw=1,.vctl=40,.history=.9f,.rate_history=1,.previous_limit=30,.speed=40,.gain=1,.dt=1,.contact_cut=.8f};
 assert(lat_filter(&in).limit==30);
}
static void driving(void){
 Trace a,b;PhysRideState ride={0};contact_init(&a,30);b=a;
 assert(a.drive.contact_age<0);
 tick5(&a,0,0,0,&ride);tick5(&b,0,0,0,&ride);
 stage1_contact_touch(&b.drive,40);
 float widest=0;
 for(int k=0;k<330;k++){
  float age=b.drive.contact_age;
  tick5(&a,0,.3f,0,&ride);tick5(&b,0,.3f,0,&ride);
  if(k==0)assert(age==0&&b.drive.contact_age>0&&fabsf(lat_decode(b.drive.steering.command))<=fabsf(lat_decode(a.drive.steering.command)));
  widest=fmaxf(widest,a.drive.steering.limit-b.drive.steering.limit);
  if(k==60)stage1_contact_touch(&b.drive,40),assert(b.drive.contact_age==0);   /* every touch restarts it */
 }
 assert(widest>.5f&&b.drive.contact_age>=CM_GRIP_S&&a.drive.contact_age<0);
 stage1_contact_touch(&b.drive,40);stage1_drive_reset(&b.drive,b.v,b.h);assert(b.drive.contact_age<0);
 /* Only the player's second bonus term waits for a touch. */
 CtGrip calm=ct_grip(1,0,.6f,30,0,1,0,.4f,0,1,0,0,0),hit=ct_grip(1,0,.6f,30,0,1,0,.4f,1,1,0,0,0);
 assert(calm.rear==calm.front&&hit.rear>calm.rear*1.1f&&hit.front==calm.front);
}
static void top_speed(void){
 DrvCar c=car(1.4f);float slick=crat_top_speed(&c,.0004f,0),draggy=crat_top_speed(&c,.004f,0);
 assert(slick>=draggy&&draggy>0&&near_(crat_top_speed(&c,.0004f,10),4.470272f));
}
static void compare(const char *path){
 FILE *f=fopen(path,"rb");assert(f);assert(!fseek(f,0,SEEK_END));long n=ftell(f);rewind(f);
 unsigned char *d=malloc((size_t)n);assert(d&&fread(d,1,(size_t)n,f)==(size_t)n);fclose(f);
 ContactCurves c={0};int ok=cm_parse(d,(size_t)n,&c);free(d);
 if(!ok){puts("contact memory: this executable keeps its curves protected; built-in shapes used");return;}
 float worst[2]={0};
 for(float t=.001f;t<4;t+=.001f){
  worst[0]=fmaxf(worst[0],fabsf(cm_steer_share(&c,t,60,60)-cm_steer_share(NULL,t,60,60)));
  worst[1]=fmaxf(worst[1],fabsf(cm_grip_event(&c,t)-cm_grip_event(NULL,t)));
 }
 printf("contact memory: built-in shapes differ from this executable by at most %.3f (steering), %.3f (grip)\n",worst[0],worst[1]);
 assert(worst[0]<.15f&&worst[1]<.2f);
}
int main(int argc,char **argv){curves();steering();driving();top_speed();if(argc>1)compare(argv[1]);puts("contact memory: curves, steering limit, rear grip event and top speed passed");return 0;}

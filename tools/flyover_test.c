#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "nis_flyover.h"
static void u32(unsigned char *p,uint32_t v) { for(int i=0;i<4;i++)p[i]=(unsigned char)(v>>(i*8)); }
static void f32(unsigned char *p,float v) { uint32_t n; memcpy(&n,&v,4);u32(p,n); }
int main(void) {
    unsigned char camera[8+8+8+32+2*136]={0},scene[8+8+0x40]={0};
    NisFlyoverTrack track; NisFlyoverPose end={{0,0,0},{0,1,0},0.9f,{0,0}},pose;
    u32(camera,0x8003b201);u32(camera+4,sizeof camera-8);
    u32(camera+8,0x3b210);u32(camera+12,sizeof camera-16);
    u32(camera+16,0x346d604c);u32(camera+20,1);
    unsigned char *h=camera+24;h[16]=2;memcpy(h+18,"Track 0",8);
    for(int i=0;i<2;i++) {
        unsigned char *k=h+32+i*136; k[4]=k[5]=1;
        f32(k+12,(float)i*0.5f); f32(k+16,1); f32(k+20,1);
        f32(k+80,1.0f+2*i); f32(k+84,2.0f+2*i);
        f32(k+104,1.375f); f32(k+108,5.375f);
        k[112]=k[113]=i ? 37 : 12;
        for(int a=0;a<2;a++) {f32(k+24+a*12,(float)(30*i+10*a));f32(k+48+a*12,(float)(30*i+10*a));f32(k+52+a*12,1); f32(k+72+a*4,50);}
    }
    u32(scene,0x80037020);u32(scene+4,sizeof scene-8);
    u32(scene+8,0x37030);u32(scene+12,sizeof scene-16);
    u32(scene+16,0x346d604c);u32(scene+16+0x28,120);u32(scene+16+0x30,300);
    assert(nis_flyover_load(&track,camera,sizeof camera,scene,sizeof scene));
    assert(track.count==2 && nis_flyover_ticks(&track)==600);
    assert(track.keys[0].focus_distance[0]==1.375f && track.keys[0].focus_distance[1]==5.375f);
    assert(track.keys[0].aperture[0]==12 && track.keys[1].aperture[0]==37);
    nis_flyover_sample_track(&track,75,&end,&pose);
    assert(fabsf(pose.focus.center-2.0176768f)<0.0001f);
    assert(fabsf(pose.focus.extent-0.3777091f)<0.0001f);
    nis_flyover_sample_track(&track,300,&end,&pose);
    assert(pose.focus.center==0 && pose.focus.extent==0);
    track.keys[0].focus_distance[0]=NAN;
    nis_flyover_sample_track(&track,75,&end,&pose);
    assert(pose.focus.center==0 && pose.focus.extent==0);
    track.keys[0].focus_distance[0]=1.375f;
    nis_flyover_sample_track(&track,150,&end,&pose);
    assert(fabsf(pose.eye[0]-5)<0.001f && fabsf(pose.look[1]-1)<0.001f);
    assert(fabsf(pose.fov-2*atanf(15.96f/50))<0.0001f);
    nis_flyover_sample_track(&track,299,&end,&pose); assert(pose.eye[0]>9 && pose.eye[0]<11);
    nis_flyover_sample_track(&track,300,&end,&pose); assert(fabsf(pose.eye[0]-30)<0.001f);
    nis_flyover_sample_track(&track,999,&end,&pose); assert(fabsf(pose.eye[0]-40)<0.001f);
    assert(fabsf(nis_flyover_sample_near(&track,75)-1.15625f)<0.0001f);
    assert(fabsf(nis_flyover_sample_near(&track,300)-3.0f)<0.0001f);
    assert(fabsf(nis_flyover_sample_near(&track,999)-4.0f)<0.0001f);
    track.keys[1].near_clip[1]=1e-8f;
    assert(nis_flyover_sample_near(&track,600)==1e-8f);
    track.keys[1].near_clip[1]=2.0f;
    assert(nis_flyover_sample_near(&track,NAN)==0.1f);
    track.keys[0].near_clip[0]=NAN;
    assert(nis_flyover_sample_near(&track,0)==0.1f);
    track.keys[0].near_clip[0]=0;
    assert(nis_flyover_sample_near(&track,0)==0.1f);
    track.keys[0].near_clip[0]=500;
    assert(nis_flyover_sample_near(&track,0)==0.1f);
    assert(fabsf(nis_flyover_sample_near(&track,300)-3.0f)<0.0001f);
    assert(nis_flyover_sample_near(NULL,0)==0.1f);
    nis_flyover_sample_track(&track,150,&end,&pose);
    assert(fabsf(pose.eye[0]-5)<0.001f);
    h[16]=127; assert(!nis_flyover_load(&track,camera,sizeof camera,scene,sizeof scene));
    h[16]=2;h[32+4]=3;assert(!nis_flyover_load(&track,camera,sizeof camera,scene,sizeof scene));
    assert(!nis_flyover_load(&track,camera,sizeof camera-1,scene,sizeof scene));
    nis_flyover_sample_track(&track,0,&end,&pose);assert(isfinite(pose.eye[0]));
    assert(pose.focus.center==0 && pose.focus.extent==0);
    /* shop scenes: named group, space 3 keys placed by the anchor (rotated by yaw, then offset) */
    h[16]=2;
    for(int i=0;i<2;i++){unsigned char *k=h+32+i*136;k[4]=k[5]=3;}
    assert(!nis_flyover_load(&track,camera,sizeof camera,scene,sizeof scene));     /* flyover stays world space */
    assert(nis_scene_camera_load(&track,"CareerNis1",camera,sizeof camera,scene,sizeof scene) && track.local);
    assert(!nis_scene_camera_load(&track,"ShopEnter1",camera,sizeof camera,scene,sizeof scene));  /* other hash */
    u32(camera+16,0xe39ff628);u32(scene+16,0xe39ff628);                            /* "ShopEnter1" */
    assert(nis_scene_camera_load(&track,"ShopEnter1",camera,sizeof camera,scene,sizeof scene) && track.local);
    NisAnchor an={{100,200,5},1.5707963f};
    nis_scene_camera_sample(&track,0,&an,&pose);           /* local eye (0,0,0) -> anchor */
    assert(fabsf(pose.eye[0]-100)<0.001f && fabsf(pose.eye[1]-200)<0.001f && fabsf(pose.eye[2]-5)<0.001f);
    nis_scene_camera_sample(&track,0,&an,&pose);           /* local look (0,1,0) -> 90 deg CCW = (-1,0,0) */
    assert(fabsf(pose.look[0]-99)<0.001f && fabsf(pose.look[1]-200)<0.001f);
    /* drawn scene time: a fixed-step run keeps whole ticks; on a real display every frame advances by its own
       duration, where whole ticks would repeat some poses and skip others */
    assert(nis_scene_time(0,0,1)==0 && nis_scene_time(41,0,1)==41);
    assert(nis_scene_time(0,0,0.4f)==0);
    {
        static const double ms[]={16.1,17.2,16.7,15.9,17.6,8.4,8.3,16.6,33.4,16.5};
        double left=0; float last=0; int tick=0,repeated=0;
        for(int i=0;i<200;i++) {
            double ticks=ms[i%10]*0.06; left+=ticks; int steps=(int)left; left-=steps;
            float t=nis_scene_time(tick,steps,(float)left); tick+=steps; repeated+=steps==0;
            if(i>1) assert(fabs(t-last-ticks)<0.001);
            last=t;
        }
        assert(repeated>0);
    }
    puts("flyover_test: PASS (valid, interpolation, projection, bounds, space, shop scenes and fallback)");return 0;
}

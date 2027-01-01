#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "wheel_spinner.h"

static void near(float actual, double expected, double tolerance) {
    assert(fabs((double)actual-expected) <= tolerance);
}

static void motion_test(void) {
    WheelSpinnerMotion m={0};
    float expected_omega[4]={0}, expected_phase[4]={0};
    const float dt=1.f/60.f;
    for(int tick=0;tick<240;tick++) {
        float input[4];
        for(int k=0;k<4;k++) {
            float direction=(k&1)?-1.f:1.f;
            input[k]=direction*(k+1)*80.f*(tick<80?1.f:tick<120?0.f:-1.f);
        }
        wheel_spinner_step(&m,input,dt);
        for(int k=0;k<4;k++) {
            double next=(double)expected_omega[k]+((double)input[k]-expected_omega[k])*(double).0035f/(double).0225f*dt;
            float phase=(float)((double)expected_phase[k]+next*dt);
            near(m.before[k],expected_phase[k],1e-6);
            expected_omega[k]=(float)next; expected_phase[k]=phase;
            near(m.omega[k],expected_omega[k],1e-5);
            near(m.phase[k],expected_phase[k],1e-4);
        }
        if(tick==79) assert(m.phase[0]>6.283185f && m.phase[1]<-6.283185f);
        if(tick==239) assert(m.omega[0]<0 && m.omega[1]>0);
    }
    WheelSpinnerMotion saved=m;
    const float input[4]={NAN,80,-80,40};
    wheel_spinner_step(&m,input,0); assert(!memcmp(&m,&saved,sizeof m));
    wheel_spinner_step(&m,input,-1); assert(!memcmp(&m,&saved,sizeof m));
    wheel_spinner_step(&m,input,NAN); assert(!memcmp(&m,&saved,sizeof m));
    wheel_spinner_step(&m,input,INFINITY); assert(!memcmp(&m,&saved,sizeof m));
    wheel_spinner_step(&m,input,dt);
    assert(m.omega[0]==saved.omega[0] && m.phase[0]==saved.phase[0] && m.before[0]==saved.phase[0]);
    for(int k=1;k<4;k++) assert(m.phase[k]!=saved.phase[k] && m.before[k]==saved.phase[k]);

    m.before[0]=-8; m.phase[0]=12;
    near(wheel_spinner_sample(&m,0,-1),-8,0);
    near(wheel_spinner_sample(&m,0,.25f),-3,0);
    near(wheel_spinner_sample(&m,0,.5f),2,0);
    near(wheel_spinner_sample(&m,0,1),12,0);
    near(wheel_spinner_sample(&m,0,2),12,0);
    assert(wheel_spinner_angle(-.01f)>6.2f && wheel_spinner_angle(.01f)<.1f);
    near(wheel_spinner_angle(NAN),0,0);
    near(wheel_spinner_angle(6.28318530718f+.3f),wheel_spinner_angle(.3f),.0002);
}

static void room_test(void) {
    float degrees=359.5f;
    float angle=wheel_spinner_room(&degrees,0);
    assert(degrees==360.f && angle>6.27f);
    near(wheel_spinner_room(&degrees,0),0,0);
    assert(degrees==.5f);
    angle=wheel_spinner_room(&degrees,1);
    assert(degrees==.5f);
    near(angle,((int)(.5f*65536.f)/360)*.0000958738019107841f,1e-7);
}

static void matrix_test(void) {
    const float steer=.31f, carrier=.72f, face=-.18f, radius=1.4f;
    for(int side=0;side<2;side++) {
        float wheel[16]={0}, out[16], inplace[16];
        float sign=side?-1.f:1.f, c=cosf(carrier), s=sinf(carrier);
        wheel[0]=sign*radius*c*cosf(steer); wheel[1]=sign*radius*c*sinf(steer); wheel[2]=-sign*radius*s;
        wheel[8]=radius*s*cosf(steer); wheel[9]=radius*s*sinf(steer); wheel[10]=radius*c;
        wheel[3]=.1f; wheel[4]=.2f; wheel[5]=.3f; wheel[6]=.4f; wheel[7]=.5f;
        wheel[11]=.6f; wheel[12]=2; wheel[13]=3; wheel[14]=4; wheel[15]=1;
        memcpy(inplace,wheel,sizeof wheel);
        wheel_spinner_matrix(out,wheel,side,c,s,face);
        wheel_spinner_matrix(inplace,inplace,side,c,s,face);
        c=cosf(face); s=sinf(face);
        near(out[0],sign*radius*c*cosf(steer),1e-5); near(out[1],sign*radius*c*sinf(steer),1e-5);
        near(out[2],-sign*radius*s,1e-5); near(out[8],radius*s*cosf(steer),1e-5);
        near(out[9],radius*s*sinf(steer),1e-5); near(out[10],radius*c,1e-5);
        for(int i=0;i<16;i++) {
            near(inplace[i],out[i],1e-6);
            if(!((i>=0 && i<=2) || (i>=8 && i<=10))) assert(out[i]==wheel[i]);
        }
    }
}

int main(void) {
    motion_test(); room_test(); matrix_test();
    puts("wheel_spinner_test: PASS");
    return 0;
}

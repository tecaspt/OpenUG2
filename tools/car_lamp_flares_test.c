#include "car_lamp_flares.h"
#include <assert.h>
#include <math.h>
static int near(float a,float b){return fabsf(a-b)<1e-4f;}
int main(void){
    const float eye[3]={0,-10,0}, right[3]={1,0,0}, down[3]={0,0,-1};
    const float pos[3]={0,0,0}, axis[3]={0,-1,0};
    float fd=256.0f/tanf(16.0f*(float)M_PI/180.0f);
    CarLampQuad q;
    /* brake gain saturates intensity: alpha = 2*120/255 capped at 1 */
    assert(car_lamp_layer_quad(&car_lamp_layer[2],16.85f,pos,axis,eye,right,down,10,.5f,640,fd,&q));
    assert(near(q.alpha,fminf(2*120.f/255.f,1)) && near(q.rgb[0],128.f/255.f));
    /* plain rear gain .85 head-on: intensity .85 */
    assert(car_lamp_layer_quad(&car_lamp_layer[2],.85f,pos,axis,eye,right,down,10,.5f,640,fd,&q));
    assert(near(q.alpha,fminf(2*120.f*.85f/255.f,1)) && near(q.rgb[0],truncf(128*.85f)/255.f));
    /* lamp facing away: not drawn */
    const float away[3]={0,1,0};
    assert(!car_lamp_layer_quad(&car_lamp_layer[2],1,pos,away,eye,right,down,10,.5f,640,fd,&q));
    /* beyond 200 m: not drawn */
    const float far_eye[3]={0,-201,0};
    assert(!car_lamp_layer_quad(&car_lamp_layer[0],2,pos,axis,far_eye,right,down,201,.5f,640,fd,&q));
    assert(car_lamp_mode2_quad(&car_lamp_layer[2], .85f, pos, axis, eye, right, down, 10, fd, -1, 1, &q));
    assert(near(q.alpha, 1) && near(q.edge_v[2]/q.edge_u[0], -10));
    assert(near(q.origin[2] + .5f*q.edge_v[2], -2));
    assert(car_lamp_mode2_quad(&car_lamp_layer[2], .85f, pos, axis, eye, right, down, 10, fd, -4, 1, &q));
    assert(near(q.edge_v[2]/q.edge_u[0], -5));
    assert(!car_lamp_mode2_quad(&car_lamp_layer[2], 1, pos, axis, far_eye, right, down, 201, fd, 0, 1, &q));
    const float cube_eye[3]={0,-sqrtf(3950),0};
    assert(car_lamp_layer_quad_mode(&car_lamp_layer[2], 1, pos, axis, cube_eye,
           right, down, 10, .5f, 640, fd, 1, &q));
    assert(near(q.alpha, 120.f/255.f));
    assert(near(q.edge_u[2], 0) && near(q.edge_v[0], 0));
    const float cube_far[3]={0,-64,0};
    assert(!car_lamp_layer_quad_mode(&car_lamp_layer[2], 1, pos, axis, cube_far,
           right, down, 10, .5f, 640, fd, 1, &q));
    return 0;
}

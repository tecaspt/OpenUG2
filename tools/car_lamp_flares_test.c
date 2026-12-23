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
    /* Retail pass selection, 0x5cab15-0x5cacaa: main, mirror and cube
       cannot submit mode 2, even with reflection quality enabled. */
    const int views[]={1,2,3,4,16,17,18,19,20,21};
    for (unsigned i=0; i<sizeof views/sizeof views[0]; i++)
        assert(car_lamp_mode2_pass(views[i],3,1,1,1)==(views[i]==4));
    assert(car_lamp_mode2_pass(4,1,1,1,1)); /* level 1 still includes flares */
    assert(!car_lamp_mode2_pass(4,0,1,1,1));
    assert(!car_lamp_mode2_pass(4,3,0,1,1));
    assert(!car_lamp_mode2_pass(4,3,1,0,1));
    assert(!car_lamp_mode2_pass(4,3,1,1,0));
    /* Numeric geometry fixture: half-size 1, no eye offset. The reflected
       centre is z=-1; both ends move when S changes. No lamp-end anchor. */
    CarLampLayer fixture={0,1,1,{255,255,255},120,1,0,0,1};
    const float raised[3]={0,0,1};
    assert(car_lamp_mode2_quad(&fixture,1,raised,axis,eye,right,down,10,10,0,1,&q));
    assert(near(q.edge_u[0],2) && near(q.edge_v[2],-10));
    assert(near(q.origin[2],4) && near(q.origin[2]+q.edge_v[2],-6));
    assert(near(q.alpha,1));
    /* Source minus reflected height reaches 4 at lamp-ground=2:
       the comparison is inclusive and selects full S (0x4915a0-0x4915e2). */
    const float heights[]={1.999f,2,2.001f,4};
    for (unsigned i=0; i<sizeof heights/sizeof heights[0]; i++) {
        float lamp[3]={0,0,heights[i]};
        assert(car_lamp_mode2_quad(&fixture,1,lamp,axis,eye,right,down,10,10,0,1,&q));
        assert(near(q.edge_v[2],i==0?-10:-20));
        assert(near(q.origin[2]+.5f*q.edge_v[2],-heights[i]));
    }
    assert(car_lamp_mode2_quad(&fixture,1,raised,axis,eye,right,down,10,10,0,0,&q));
    assert(near(q.edge_v[2],-1.2f));
    /* Tilted rear/front directions must reflect too; eye offset is measured
       from the reflected lamp, not reflected after using the original eye. */
    const float tilted[3]={0,-.8f,-.6f}, offset_eye[3]={0,-3,3};
    fixture.eye_offset=2;
    assert(car_lamp_mode2_quad(&fixture,1,raised,tilted,offset_eye,right,down,10,10,0,1,&q));
    assert(near(q.origin[1],-1.2f) && near(q.origin[2]+.5f*q.edge_v[2],.6f));
    assert(near(q.rgb[0],244.f/255.f)); /* facing .96 */
    const float fading_eye[3]={0,-199,0};
    assert(car_lamp_mode2_quad(&fixture,1,raised,axis,fading_eye,right,down,199,10,0,1,&q));
    assert(near(q.alpha,1)); /* mode 2 forces alpha even in distance-fade range */
    assert(!car_lamp_mode2_quad(&fixture,1,raised,axis,far_eye,right,down,201,10,0,1,&q));
    assert(!car_lamp_mode2_quad(&fixture,1,raised,axis,eye,right,down,10,10,9999,1,&q));
    /* Six-plane visibility includes the whole reflected-height box plus S. */
    const float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    assert(car_lamp_mode2_visible(raised,0,0,identity));
    const float outside[3]={3,0,1}, crossing[3]={2,0,1};
    assert(!car_lamp_mode2_visible(outside,0,0,identity));
    assert(car_lamp_mode2_visible(crossing,0,0,identity));
    assert(!car_lamp_mode2_visible(raised,9999,0,identity));
    const float cube_eye[3]={0,-sqrtf(3950),0};
    assert(car_lamp_layer_quad_mode(&car_lamp_layer[2], 1, pos, axis, cube_eye,
           right, down, 10, .5f, 640, fd, 1, &q));
    assert(near(q.alpha, 120.f/255.f));
    assert(near(q.edge_u[2], 0) && near(q.edge_v[0], 0));
    const float cube_far[3]={0,-64,0};
    assert(!car_lamp_layer_quad_mode(&car_lamp_layer[2], 1, pos, axis, cube_far,
           right, down, 10, .5f, 640, fd, 1, &q));
    /* The bulb colour replaces the front layers' RGB, unscaled by intensity. */
    car_lamp_bulb(&q, car_lamp_stock_bulb);
    assert(near(q.rgb[0],100.f/255.f) && near(q.rgb[1],95.f/255.f) && near(q.rgb[2],75.f/255.f));
    return 0;
}

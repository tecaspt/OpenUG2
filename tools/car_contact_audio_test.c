/* Player contact observations must not change the collision solver. */
#include "ai.h"
#include "world.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static AiCar car(float x,float y,float vx,float vy,int traffic) {
    AiCar a={0};
    a.pos[0]=x;a.pos[1]=y;a.vel[0]=vx/PHYS_TICKRATE;a.vel[1]=vy/PHYS_TICKRATE;
    a.spd=a.vel[0];a.half_length=2.2f;a.half_width=1;a.height=1.6f;
    a.mass=1.4f;a.traffic=traffic;
    return a;
}
static int near(float a,float b) { return fabsf(a-b)<0.0001f; }

static void thin_object(void) {
    float road[]={-20,-20,0,0,0,20,-20,0,1,0,20,20,0,1,1,-20,20,0,0,1};
    float pole[]={5,-.06f,0,0,0,5,.06f,0,1,0,5,.06f,1.5f,1,1,5,-.06f,1.5f,0,1};
    uint16_t idx[]={0,1,2,0,2,3};
    N2Mesh meshes[]={ {.verts=road,.idx=idx,.nverts=4,.nidx=6,.cat=N2_ROAD,.scen=N2_SC_TERRAIN},
        {.verts=pole,.idx=idx,.nverts=4,.nidx=6,.cat=N2_OTHER,.scen=N2_SC_PROP,
         .sound_object=1,.sound_material_hash=123,.placement_id=99} };
    strcpy(meshes[1].sname,"XO_TEST");N2Scene scene={meshes,2,2};
    float bounds[][4]={{-20,-20,20,20},{5,-.06f,5,.06f}};
    WGroundGrid grid={0};assert(world_ground_grid_build(&grid,&scene,bounds));
    world_ground_grid_activate(&grid);
    float walls[2][4],heights[2][2];int sources[2];
    assert(!phys_collect_walls(&scene,walls,sources,heights,2));
    float old[]={2,0,0},pos[]={3.1f,0,0},vel[]={10/PHYS_TICKRATE,0},bb[]={-2.2f,-1,0,2.2f,1,1.6f};
    PhysWallContact hit[2];float saved[3];memcpy(saved,pos,sizeof saved);
    assert(world_sound_contacts(&scene,old,pos,vel,0,bb,.05f,1.5f,hit,2)==1);
    assert(hit[0].mesh==1 && hit[0].incoming_mps>9.9f && !hit[0].first_prop_hit);
    assert(!memcmp(pos,saved,sizeof saved) && vel[0]==10/PHYS_TICKRATE && !meshes[1].prop_broken);
    assert(meshes[hit[0].mesh].sound_material_hash==123);
    meshes[1].prop_broken=1;
    assert(!world_sound_contacts(&scene,old,pos,vel,0,bb,.05f,1.5f,hit,2));
    /* A short, sloping cone-like face is physical sound geometry even though
       it fails both the wall normal and minimum-height policies. */
    meshes[1].prop_broken=0;meshes[1].wall_policy=1;
    float cone[]={4.8f,-.3f,0,0,0,4.8f,.3f,0,1,0,5.2f,0,.25f,1,1,4.8f,-.3f,0,0,0};
    memcpy(pole,cone,sizeof cone);
    assert(!phys_collect_walls(&scene,walls,sources,heights,2));
    assert(world_sound_contacts(&scene,old,pos,vel,0,bb,.05f,1.5f,hit,2)==1);
    assert(hit[0].incoming_mps>9.9f && hit[0].span<.3f);
    world_ground_grid_free(&grid);
}

static void local_contacts(void) {
    AiCar p=car(0,0,0,0,0), q=car(20,0,0,0,0), a=car(0,1.9f,0,0,0), b=car(20,1.9f,0,0,0);
    AiCar *cars[]={&p,&q,&a,&b}; AiCarContact observations[4]; int n=0;
    ai_car_contacts_two_players(cars,4,NULL,&p,&q,observations,4,&n);
    assert(a.local_contact && b.local_contact && p.local_contact==0 && q.local_contact==0);
    assert(!a.contact_impulse && !b.contact_impulse && n==1 && observations[0].other==&a);
    assert(p.pair_contact && q.pair_contact && a.pair_contact && b.pair_contact);
    ai_car_contacts_two_players(cars,4,NULL,&p,&q,observations,4,&n);
    assert(!a.local_contact && !b.local_contact && !p.local_contact && !q.local_contact);
    assert(!p.pair_contact && !q.pair_contact && !a.pair_contact && !b.pair_contact);
    p=car(0,0,0,0,0); a=car(0,2.01f,0,0,0);
    q=car(20,0,0,0,0); b=car(20,5,0,0,0);
    ai_car_contacts_two_players(cars,4,NULL,&p,&q,observations,4,&n);
    assert(!a.local_contact && !b.local_contact && n==1 && !observations[0].overlapping);
    assert(!p.pair_contact && !q.pair_contact && !a.pair_contact && !b.pair_contact);
    p=car(-50,0,0,0,0); q=car(50,0,0,0,0); a=car(0,0,0,0,0); b=car(0,1.9f,0,0,0);
    ai_car_contacts_two_players(cars,4,NULL,&p,&q,observations,4,&n);
    assert(!a.local_contact && !b.local_contact && !n);
    assert(a.pair_contact && b.pair_contact && !p.pair_contact && !q.pair_contact);
    assert(!a.contact_impulse && !b.contact_impulse);
    ai_car_contacts_two_players(cars,4,NULL,NULL,NULL,observations,4,&n);
    assert(!a.pair_contact && !b.pair_contact);
    a=car(0,0,0,0,0); b=car(0,1.9f,0,0,0);
    ai_car_contacts_two_players(cars,4,NULL,NULL,NULL,observations,4,&n);
    assert(a.pair_contact && b.pair_contact && !a.local_contact && !b.local_contact);
    p=car(0,0,0,0,0); a=car(0,1.9f,0,0,0); q=car(50,0,0,0,0); b=car(60,0,0,0,0);
    ai_car_contacts_observed(cars,4,NULL,&p,observations,4,&n);
    assert(a.local_contact && !b.local_contact);
}

int main(void) {
    thin_object(); local_contacts();
    AiCar a=car(0,0,10,3,0),b=car(4.3f,0,0,0,1),basea=a,baseb=b;
    AiCar *cars[]={&a,&b},*base[]={&basea,&baseb};
    AiCarContact contact[2];int count=-1;
    float result=ai_car_contacts_observed(cars,2,NULL,&a,contact,2,&count);
    float expected=ai_car_contacts(base,2,NULL,&basea);
    assert(result==expected && !memcmp(&a,&basea,sizeof a) && !memcmp(&b,&baseb,sizeof b));
    assert(count==1 && contact[0].other==&b && contact[0].other->traffic);
    assert(near(contact[0].normal[0],1) && near(contact[0].normal[1],0));
    assert(near(contact[0].closing_mps,10) && near(contact[0].tangent_mps,3));
    assert(near(contact[0].player_momentum,14) && near(contact[0].normal_impulse,7.7f));
    assert(contact[0].overlapping);
    assert(contact[0].heading_dot>.99f && fabsf(contact[0].end_dot_player)>.8f);
    /* Solver adds a 1 cm separation. The following tick remains observable
       while tangent velocity continues, but has no new normal impulse. */
    a.vel[0]=b.vel[0]=0;a.vel[1]=4/PHYS_TICKRATE;b.vel[1]=0;
    assert(!ai_car_contacts_observed(cars,2,NULL,&a,contact,2,&count));
    assert(count==1 && near(contact[0].closing_mps,0) && near(contact[0].tangent_mps,4));
    assert(!contact[0].overlapping && !contact[0].normal_impulse);
    b.pos[0]+=0.02f;
    ai_car_contacts_observed(cars,2,NULL,&a,contact,2,&count);assert(count==0);

    a=car(0,0,0,0,0);b=car(0,1.9f,0,0,0);
    ai_car_contacts_observed(cars,2,NULL,&a,contact,2,&count);
    assert(count==1 && contact[0].overlapping && !contact[0].closing_mps);
    assert(near(contact[0].normal[0],0) && near(contact[0].normal[1],1));
    assert(!contact[0].normal_impulse && !contact[0].player_momentum);
    b=car(0,1.9f,0,0,0);a=car(0,0,0,5,0);
    AiCar c=car(-4.3f,0,0,0,1);AiCar *three[]={&b,&a,&c};
    ai_car_contacts_observed(three,3,NULL,&a,contact,2,&count);
    assert(count==2 && contact[0].other==&b && contact[1].other==&c);
    assert(near(contact[0].closing_mps,5) && contact[0].normal[1]>.99f);
    ai_car_contacts_observed(three,3,NULL,&a,contact,1,&count);assert(count<=1);
    puts("vehicle contact observation: PASS");
    return 0;
}

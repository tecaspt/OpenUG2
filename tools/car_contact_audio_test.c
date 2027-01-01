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

static void same_contact(const PhysWallContact *a,const PhysWallContact *b) {
    assert(a->mesh==b->mesh && a->tri==b->tri && a->first_prop_hit==b->first_prop_hit);
    assert(a->cx==b->cx && a->cy==b->cy && a->nx==b->nx && a->ny==b->ny);
    assert(a->dist==b->dist && a->pen==b->pen && a->span==b->span);
    assert(a->incoming_mps==b->incoming_mps && a->tangent_mps==b->tangent_mps);
}

static int compare_sweep(const N2Scene *scene,WGroundGrid *grid,float from,float to,
                         float y,float z,float heading,int limit,PhysWallContact hits[8]) {
    const float old[]={from,y,z},pos[]={to,y,z},vel[]={(to-from)/PHYS_TICKRATE,0};
    const float bb[]={-2.2f,-1,0,2.2f,1,1.6f};
    PhysWallContact reference[8]={0};
    WCameraIndex *index=grid->camera;
    assert(index && limit<=8);
    grid->camera=NULL;
    int n=world_sound_contacts(scene,old,pos,vel,heading,bb,z+.05f,z+1.5f,reference,limit);
    grid->camera=index;
    assert(world_sound_contacts(scene,old,pos,vel,heading,bb,z+.05f,z+1.5f,hits,limit)==n);
    for (int i=0;i<n;i++) same_contact(&hits[i],&reference[i]);
    return n;
}

static void sound_grid(void) {
    enum { POLES=96 };
    float floor[]={-4096,-4096,0,0,0, 4096,-4096,0,1,0, 4096,4096,0,1,1, -4096,4096,0,0,1};
    float poles[POLES][20],bounds[POLES+1][4]={{-4096,-4096,4096,4096}};
    uint16_t idx[]={0,1,2,0,2,3};
    N2Mesh meshes[POLES+1]={{.verts=floor,.idx=idx,.nverts=4,.nidx=6,.cat=N2_ROAD}};
    N2Scene scene={meshes,POLES+1,POLES+1};
    for (int i=1;i<=POLES;i++) {
        float x=i<=6?128:32.0f*i;
        float h=i==1?8:0;
        float v[]={x,-.06f,h,0,0,x,.06f,h,1,0,x,.06f,h+1.5f,1,1,x,-.06f,h+1.5f,0,1};
        memcpy(poles[i-1],v,sizeof v);
        meshes[i]=(N2Mesh){.verts=poles[i-1],.idx=idx,.nverts=4,.nidx=6,
                           .cat=N2_OTHER,.scen=N2_SC_PROP,.sound_object=1,.placement_id=i<=3?1:i};
        bounds[i][0]=bounds[i][2]=x;
        bounds[i][1]=-.06f; bounds[i][3]=.06f;
    }
    /* A camera-only grid omits the glow. The narrow phase rejects the
     * light shaft, and pole 6 has camera bounds in a different cell. */
    meshes[4].cat=N2_GLOW;
    meshes[5].mat_exact=1; meshes[5].texkey=N2_TEX_SFX_LIGHT_BEAMA;
    bounds[6][0]=bounds[6][2]=-600;
    WGroundGrid grid={0};
    assert(world_ground_grid_build(&grid,&scene,(const float (*)[4])bounds));
    world_ground_grid_activate(&grid);
    PhysWallContact hits[8]={0};
    assert(compare_sweep(&scene,&grid,124,130,0,0,0,8,hits)==3);
    assert(hits[0].mesh==2 && hits[1].mesh==4 && hits[2].mesh==6);
    assert(compare_sweep(&scene,&grid,124,130,0,0,0,2,hits)==2);
    assert(hits[0].mesh==2 && hits[1].mesh==4);
    assert(compare_sweep(&scene,&grid,124,130,0,8,0,8,hits)==1 && hits[0].mesh==1);
    meshes[2].prop_broken=1; meshes[4].prop_door=1;
    assert(compare_sweep(&scene,&grid,124,130,0,0,0,8,hits)==2);
    assert(hits[0].mesh==3 && hits[1].mesh==6);
    assert(meshes[2].prop_broken && meshes[4].prop_door);
    for (int i=0;i<320;i++) {
        float x=128+(float)(i%90)*32;
        compare_sweep(&scene,&grid,x-4,x+2,(float)(i%11-5)*.25f,0,(float)i*.17f,8,hits);
    }
    compare_sweep(&scene,&grid,128,128,0,0,0,8,hits);
    compare_sweep(&scene,&grid,-3800,3800,0,0,0,8,hits);
    world_ground_grid_free(&grid);
    puts("sound grid: swept, stacked and duplicate contacts match a full scan");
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
    thin_object(); sound_grid(); local_contacts();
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

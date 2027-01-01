/* Synthetic host composition. Prescribed pitch/roll are fixture trajectories,
 * never presented as a recovered dynamic angular/body producer. */
#define main stage123_regressions
#include "drive_stage1_test.c"
#undef main
static LatCar lateral_car(void){return (LatCar){.mount={{1.25f,.75f,0},{1.25f,-.75f,0},{-1.25f,.75f,0},{-1.25f,-.75f,0}},.angle={12,12},.reference={1,1},.factor={1,1},.dimensions={4,1.8f,1.3f},.gain=1};}
static void lateral_init(Trace*t,float v){init(t,1.2f);LatCar c=lateral_car();assert(!stage4_drive_lateral(&t->drive,&c,1/lat_inertia(1.2f,c.dimensions),0));t->v[0]=v/60;stage1_drive_reset(&t->drive,t->v,0);t->drive.disable_stabilize=1;}
static int ground_found=1,surface_id=1;static float ground_z=0,normal[3]={0,0,1};
static CtGround query(void*u,const float q[3],int i){(void)u;(void)q;(void)i;CtGround g={.found=ground_found,.height=ground_z,.surface=surface_id};memcpy(g.normal,normal,sizeof normal);return g;}
static CtCar contact_car(void){LatCar l=lateral_car();CtCar c={.mass=1.2f,.dimensions={4,1.8f,1.3f},.yaw_scale=1.2f,.aero_preload=.4f,.bonus={.4f,.2f}};memcpy(c.mount,l.mount,sizeof c.mount);for(int i=0;i<4;i++)c.radius[i]=.32f;for(int i=0;i<2;i++)c.axle[i]=(CtAxle){.stiffness=18,.progression=2,.d_positive=1,.d_nonpositive=1.5f,.antiroll=4,.upper=.2f,.lower=-.2f,.reference=.13f};return c;}
static void contact_init(Trace*t,float v){ground_found=1;ground_z=0;surface_id=1;normal[0]=normal[1]=0;normal[2]=1;lateral_init(t,v);CtCar c=contact_car();assert(!stage5_drive_contacts(&t->drive,&c,query,NULL));t->drive.disable_stabilize=1;}
static void tick5(Trace*t,float pedal,float steer,int hb,const PhysRideState*r){stage1_drive_step(&t->drive,t->p,t->v,&t->h,&t->s,pedal,steer,hb,NULL,NULL,r);t->tick++;assert(isfinite(t->h)&&isfinite(t->s)&&isfinite(stage1_drive_rpm(&t->drive)));for(int i=0;i<4;i++)assert(isfinite(t->drive.contacts.wheel[i].load)&&t->drive.contacts.wheel[i].load>=0);}
typedef struct PairQuery {
 Stage1Drive *drive;
 int surface[4], initial_queries;
 float height;
} PairQuery;

static CtGround pair_query(void *user,const float point[3],int wheel)
{
 PairQuery *q=user;(void)point;
 int initial=!q->drive->prepared;
 if(initial) {
  q->initial_queries++;
  assert(q->drive->contacts.paired_surface[0]==CT_SURFACE_ID_INVALID);
  assert(q->drive->contacts.paired_surface[1]==CT_SURFACE_ID_INVALID);
 }
 return (CtGround){.found=1,.height=q->height,.surface=initial?8:q->surface[wheel],.normal={0,0,1}};
}

static void paired_surfaces5(void)
{
 Trace t;contact_init(&t,0);
 PairQuery q={.drive=&t.drive,.surface={2,3,3,2}};
 t.drive.contact_query=pair_query;t.drive.contact_user=&q;
 PhysRideState ride={.contact_mask=15};
 assert(t.drive.contacts.paired_surface[0]==CT_SURFACE_ID_INVALID &&
        t.drive.contacts.paired_surface[1]==CT_SURFACE_ID_INVALID);
 t.drive.start_hold=1;tick5(&t,0,0,0,&ride);
 assert(q.initial_queries>=4 && t.drive.contacts.zero_sweeps>0);
 assert(t.drive.contacts.paired_surface[0]==CT_SURFACE_ID_INVALID &&
        t.drive.contacts.paired_surface[1]==CT_SURFACE_ID_INVALID);
 t.drive.start_hold=0;tick5(&t,0,0,0,&ride);
 assert(t.drive.contacts.paired_surface[0]==2 && t.drive.contacts.paired_surface[1]==3);
 q.surface[0]=4;q.surface[3]=4;q.surface[1]=5;q.surface[2]=6;
 tick5(&t,0,0,0,&ride);
 assert(t.drive.contacts.paired_surface[0]==4 && t.drive.contacts.paired_surface[1]==3);
 /* A polygon five metres below the wheels gives a material but no spring load. */
 q.height=-5;q.surface[0]=7;q.surface[3]=7;q.surface[1]=5;q.surface[2]=5;
 tick5(&t,0,0,0,&ride);
 assert(!t.drive.contacts.exported_mask);
 assert(t.drive.contacts.paired_surface[0]==7 && t.drive.contacts.paired_surface[1]==5);
 stage1_drive_reset(&t.drive,t.v,t.h);
 assert(t.drive.contacts.paired_surface[0]==CT_SURFACE_ID_INVALID &&
        t.drive.contacts.paired_surface[1]==CT_SURFACE_ID_INVALID);
}

static void reconfigure_nitrous5(void){
 Trace t;contact_init(&t,0);BodyCar body={.inertia={.5f,1.5f,2},.yaw_scale=3};
 assert(!stage5_drive_body(&t.drive,&body,1,0,0));
 t.drive.nos_capacity=t.drive.drivetrain.car.nos_capacity=4;t.drive.nos_remaining=2;
 t.drive.damage_mask=5;t.drive.body_surface[0]=.7f;
 DrvCar c=t.drive.drivetrain.car;c.final_front=c.final_rear=4.2f;c.nos_capacity=3;
 LatCar l=lateral_car();CtCar contacts=contact_car();float velocity[2]={.1f,0};
 Stage1Drive before=t.drive;BodyCar bad=body;bad.inertia[0]=0;
 assert(stage1_drive_reconfigure(&t.drive,&c,&resistance,&brakes,&l,&contacts,&bad,velocity,0)<0);
 assert(!memcmp(&before,&t.drive,sizeof before));
 assert(!stage1_drive_reconfigure(&t.drive,&c,&resistance,&brakes,&l,&contacts,&body,velocity,0));
 assert(fabsf(t.drive.drivetrain.car.final_front-4.2f)<1e-6f && t.drive.nos_capacity==3 && t.drive.nos_remaining==2);
 assert(t.drive.damage_mask==5 && t.drive.body_surface[0]==.7f && t.drive.contact_query==query);
 assert(t.drive.exported_forward>0);
 c.nos_capacity=0;t.drive.nos_on=1;t.drive.drivetrain.nos_level=1;
 assert(!stage1_drive_reconfigure(&t.drive,&c,&resistance,&brakes,&l,&contacts,&body,velocity,0));
 assert(t.drive.nos_remaining==0 && !t.drive.nos_on && !t.drive.drivetrain.nos_level);
}
static void components_extra(void){
 CtCar c=contact_car();float a[3],b[3];ct_inertia(&c,a,b);assert(fabsf(a[0]-1.2f*(1.8f*1.8f+1.3f*1.3f)/12)<1e-6f);assert(b[2]==a[2]*c.yaw_scale);
 float p[3]={1,2,3},old[3]={0},changed[3]={1,2,3};ResBasis basis=res_basis_level(0);ct_change_centre(p,&basis,old,changed);assert(p[0]==2&&p[1]==4&&p[2]==6);
 CtPreload pc=ct_preload(1,.2f,1.4f,-1.2f,0,&resistance,0,0,1);assert(fabsf(pc.rear_share-.5f*1.4f/2.6f)<1e-7f);
 CtGround g={.found=1,.height=0,.surface=8,.override_surface=1,.normal={0,0,1}};int surface;float q[3]={.5f,.5f,.3f};float bump=ct_bump(q[0],q[1],ct_surface(8)->frequency,ct_surface(8)->amplitude);assert(bump!=0);ct_ground_distance(q,basis.up,&g,bump,&surface);assert(surface==1);g.normal[2]=0;g.normal[0]=1;assert(ct_ground_distance(q,basis.up,&g,bump,&surface)==-100&&surface==0);
 float linear[3],angular[3];ct_impulse((float[3]){0,0,1},(float[3]){2,0,0},10,3,2,0,linear,angular);assert(linear[2]==3&&angular[1]==-2);ct_impulse((float[3]){0,0,1},(float[3]){2,0,0},10,3,2,1,linear,angular);assert(linear[2]==0&&angular[1]==0);
 CtPose pose={.axes={{1,0,0},{0,1,0},{0,0,1}}};CtWheel w={.contact=1,.load=4,.normal={.6f,0,.8f},.point={1,1,0}};
 for(int selector=1;selector<=4;selector++){float f[3]={0},m[3]={0};ct_apply(&pose,&w,&pose.axes,selector,2,1,f,m);assert(isfinite(f[0])&&isfinite(m[2]));if(selector==1)assert(f[0]==2&&f[1]==1&&f[2]==4);if(selector==4)assert(f[0]==4.4f&&f[1]==1&&f[2]==3.2f);if(selector==2)assert(fabsf(f[0]-3.68f)<1e-6f&&fabsf(f[2]-2.24f)<1e-6f);if(selector==3)assert(fabsf(f[0]-4)<1e-6f&&fabsf(f[2]-2)<1e-6f);}
}
static void parser5(void){
 unsigned char bytes[16+0x890]={0};uint32_t tag=0x34600,size=8+0x890;memcpy(bytes,&tag,4);memcpy(bytes+4,&size,4);memset(bytes+8,0x11,8);unsigned char*row=bytes+16;strcpy((char*)row,"SYNTH");strcpy((char*)row+0x40,"CARS\\SYNTH\\GEOMETRY.BIN");CtCar c=contact_car(),out;
#define PUT(f,o) memcpy(row+(o),&(f),sizeof(f))
 PUT(c.centre,0x110);PUT(c.mass,0x220);PUT(c.dimensions,0x224);PUT(c.yaw_scale,0x270);PUT(c.aero_preload,0x37c);PUT(c.bonus,0x390);
 for(int i=0;i<4;i++){PUT(c.mount[i],0x120+0x30*i);PUT(c.radius[i],0x130+0x30*i);}
 for(int i=0;i<2;i++){CtAxle*a=c.axle+i;int o=0x280+0x20*i;PUT(a->progression,o);PUT(a->stiffness,o+4);PUT(a->d_positive,o+8);PUT(a->d_nonpositive,o+12);PUT(a->antiroll,o+16);PUT(a->upper,o+20);PUT(a->lower,o+24);PUT(a->reference,o+28);}
 assert(stage5_car_read(bytes,sizeof bytes,"SYNTH",&out)&&!memcmp(&c,&out,sizeof c));assert(!stage5_car_read(bytes,sizeof bytes-1,"SYNTH",&out));assert(!stage5_car_read(bytes,sizeof bytes,"MISSING",&out));float invalid=NAN;PUT(invalid,0x290);assert(!stage5_car_read(bytes,sizeof bytes,"SYNTH",&out));
#undef PUT
}
static float first_velocity;static int observations,zero_sweep_gear;static Stage1Drive*observed;
static CtGround observed_query(void*u,const float q[3],int w){if(observations==4)zero_sweep_gear=observed->drivetrain.gear;if(observations++==0)first_velocity=observed->body.velocity[0];return query(u,q,w);}
static void accounting(const Trace*t){const Stage1Drive*s=&t->drive;float sum[3]={0,0,-s->body.mass*9.8f},m[3]={0};for(int k=0;k<3;k++){sum[k]+=s->aero.drag[k]+s->aero.front[k]+s->aero.rear[k];/* aero moment checked separately by fresh isolated preparation below */for(int i=0;i<4;i++)sum[k]+=s->contact_force[i][k];assert(fabsf(sum[k]-s->body.force[k])<3e-5f);}ResBody b={.mass=s->body.mass};memcpy(b.velocity,s->body.velocity,sizeof b.velocity);res_prepare_aero(&b,&s->resistance_car,&s->resistance_input,&s->contact_pose.axes,NULL);for(int k=0;k<3;k++){m[k]=b.moment[k];for(int i=0;i<4;i++)m[k]+=s->contact_moment[i][k];assert(fabsf(m[k]-s->body.moment[k])<3e-5f);}}
typedef struct {float expected;int count,different;} ForwardWatch;
static void forward_observe(void*u,const Stage1Drive*s,float h,int prepared){
 ForwardWatch*w=u;(void)h;if(!prepared)return;
 assert(fabsf(s->drivetrain.env.signed_forward-w->expected)<1e-5f);
 if(fabsf((float)res_dot(s->contact_pose.velocity,s->contact_pose.axes.forward)-w->expected)>.1f)w->different++;
 w->count++;
}
static void forward_snapshot5(void){
 Trace t;PhysRideState ride={.contact_mask=15};BodyCar body={.inertia={.5f,1.5f,2},.yaw_scale=3};
 contact_init(&t,10);assert(!stage5_drive_body(&t.drive,&body,1,0,1));
 tick5(&t,0,0,0,&ride);assert(t.drive.prepared&&t.drive.contacts.exported_forward>1);
 ForwardWatch watch={0};t.drive.body_observe=forward_observe;t.drive.body_observe_user=&watch;
 for(int frame=0;frame<2;frame++){
  watch.expected=t.drive.contacts.exported_forward;watch.count=watch.different=0;
  float v=frame?4:25;
  t.drive.body.velocity[0]=v;t.drive.body.momentum[0]=t.drive.body.mass*v;
  tick5(&t,0,0,0,&ride);
  assert(watch.count>1&&watch.different==watch.count);
 }
}
static void stability5(void){
 PhysRideState ride={.contact_mask=15};
 BodyCar body={.inertia={.5f,1.5f,2},.yaw_scale=3,.limit={8,13}};
 DriftDriveData drift=drift_fixture();
 for(int off=0;off<=1;off++)for(int mode=0;mode<=1;mode++){
  Trace t;contact_init(&t,12);
  assert(t.drive.drivetrain.tune.is_player && t.drive.drivetrain.tune.stability_off==1);
  assert(!stage5_drive_body(&t.drive,&body,1,0,1));
  if(mode)stage1_drive_drift(&t.drive,&drift,NULL);
  t.drive.drivetrain.tune.stability_off=off;
  stage1_drive_reset(&t.drive,t.v,0);
  assert(t.drive.drivetrain.tune.stability_off==off);
  tick5(&t,0,0,1,&ride);
  assert(t.drive.body_mode.torque_limit==body.limit[off]);
  assert(t.drive.drivetrain.handbrake==1);
  assert(t.drive.drivetrain.brakes.handbrake[0]==0);
  assert(t.drive.drivetrain.brakes.handbrake[2]==10*brakes.handbrake*(off?1.f:1.5f));
  assert(t.drive.contacts.grip_front==(mode||off?1.f:.85f));
  assert(t.drive.contacts.grip_rear==t.drive.contacts.grip_front);
  /* Changing the setting on an attached vehicle takes effect on the next step. */
  t.drive.drivetrain.tune.stability_off=!off;
  tick5(&t,0,0,1,&ride);
  assert(t.drive.body_mode.torque_limit==body.limit[!off]);
  assert(t.drive.drivetrain.brakes.handbrake[2]==10*brakes.handbrake*(off?1.5f:1.f));
  assert(t.drive.contacts.grip_front==(mode||!off?1.f:.85f));
  assert(t.drive.drivetrain.tune.is_player);
 }
}
static void integration5(void){
 stability5();
 Trace a,b;PhysRideState ride={.contact_mask=15};contact_init(&a,12);b=a;
 for(int i=0;i<20;i++){tick5(&a,0,0,0,&ride);tick5(&b,0,.1f,1,&ride);}printf("Stage5 moving hb: coast %.5f hb %.5f blend %.5f\n",a.s*60,b.s*60,b.drive.contacts.blend);assert(b.s<a.s&&b.s>0&&b.drive.contacts.blend==.5f&&b.drive.drivetrain.brakes.handbrake[2]>0);assert(b.drive.drivetrain.brakes.handbrake[0]==0);float before=b.drive.contacts.blend;for(int i=0;i<30;i++)tick5(&b,.3f,0,0,&ride);assert(b.drive.contacts.blend>before&&b.drive.drivetrain.brakes.handbrake[2]==0);accounting(&b);assert(b.drive.contacts.blend_refreshes==50&&b.drive.contacts.frame_refreshes==51&&b.drive.contacts.post_sweeps==201);
 contact_init(&a,12);b=a;for(int i=0;i<30;i++){tick5(&a,-1,.15f,0,&ride);tick5(&b,0,.15f,0,&ride);}assert(a.s<b.s&&a.h>0);accounting(&a);
 contact_init(&a,10);b=a;for(int i=0;i<60;i++){tick5(&a,.3f,.25f,0,&ride);tick5(&b,.3f,-.25f,0,&ride);}assert(a.h>0&&b.h<0&&fabsf(a.h+b.h)<.005f);assert(fabsf(a.v[1]+b.v[1])<.005f);
 /* Prescribed pitch, versus flat ground with identical brake command. No
  * algebraic pedal/acceleration transfer operation is present. */
 contact_init(&a,10);b=a;PhysRideState pitch=ride;pitch.pitch=-.07f;tick5(&a,-1,0,0,&pitch);tick5(&b,-1,0,0,&ride);assert(a.drive.contacts.wheel[0].load>b.drive.contacts.wheel[0].load&&a.drive.contacts.wheel[2].load<b.drive.contacts.wheel[2].load);accounting(&a);
 Trace mirrored;contact_init(&mirrored,10);PhysRideState noseup=ride;noseup.pitch=.07f;tick5(&mirrored,1,0,0,&noseup);
 for(int i=0;i<2;i++){assert(fabsf(a.drive.contacts.wheel[i].load-mirrored.drive.contacts.wheel[i+2].load)<1e-4f);assert(fabsf(a.drive.contacts.wheel[i+2].load-mirrored.drive.contacts.wheel[i].load)<1e-4f);}
 contact_init(&a,10);PhysRideState roll=ride;roll.roll=.07f;tick5(&a,0,.2f,0,&roll);assert(a.drive.contacts.wheel[0].load<a.drive.contacts.wheel[1].load);accounting(&a);
 contact_init(&b,10);roll.roll=-.07f;tick5(&b,0,-.2f,0,&roll);assert(b.drive.contacts.wheel[0].load>b.drive.contacts.wheel[1].load);
 /* First derivative consumes the prior frame's prepared force under changed
  * handbrake and newly missing terrain. Observe at first post-Euler query. */
 contact_init(&a,10);tick5(&a,.3f,0,0,&ride);a.drive.contact_query=observed_query;observed=&a.drive;observations=0;float old=a.drive.body.velocity[0],f=a.drive.body.force[0],h;drv_substep_count(1/60.0f,&h);ground_found=0;tick5(&a,0,0,1,&ride);assert(fabsf(first_velocity-(old+h*f/a.drive.body.mass))<2e-6f);assert(a.drive.contacts.exported_mask==0);for(int i=0;i<4;i++){assert(a.drive.contacts.wheel[i].load==0&&a.drive.contacts.wheel[i].scalar==0);for(int k=0;k<3;k++)assert(a.drive.contact_force[i][k]==0);}accounting(&a);
 float oldtravel=a.drive.contacts.wheel[0].travel;ground_found=1;tick5(&a,0,0,0,&ride);assert(a.drive.contacts.exported_mask==15&&oldtravel==a.drive.contacts.car.axle[0].lower&&isfinite(a.drive.contacts.wheel[0].rate));
 /* Current mode changes only after preload reads preceding enable. */
 contact_init(&a,20);tick5(&a,0,0,0,&ride);a.drive.state_code=1;float exported=a.drive.contacts.exported_forward;tick5(&a,0,0,0,&ride);CtPreload pl=ct_preload(1.2f,0,1.25f,-1.25f,1,&resistance,.4f,exported,1);assert(a.drive.contacts.preload[0]==pl.front&&a.drive.resistance_input.enable==0);tick5(&a,0,0,0,&ride);assert(fabsf(a.drive.contacts.preload[0]-1.2f*9.8f/4)<1e-6f);
 /* Immediate tyre surfaces versus exported body-drag latency. */
 contact_init(&a,10);tick5(&a,0,0,0,&ride);surface_id=15;tick5(&a,0,0,0,&ride);assert(a.drive.resistance_input.surface==1&&a.drive.drivetrain.env.wheel[0].roll_drag==ct_surface(15)->spin&&a.drive.drivetrain.env.wheel[0].mu_peak_surface==ct_surface(15)->peak);tick5(&a,0,0,0,&ride);assert(a.drive.resistance_input.surface==5);
 /* Explicit suppression avoids guessed impulse caps, retains extra sweep. */
 contact_init(&a,0);ground_z=.24f;a.drive.contact_query=observed_query;observed=&a.drive;observations=0;zero_sweep_gear=-1;a.drive.drivetrain.mode=DRV_CLUTCH_OPEN;a.drive.drivetrain.target_gear=2;a.drive.drivetrain.pending_shift=1;tick5(&a,0,0,0,&ride);assert(zero_sweep_gear==2);assert(a.drive.contacts.zero_sweeps>1);assert(a.drive.contacts.wheel[0].travel==.2f);assert(a.drive.body.velocity[2]==0);
 contact_init(&a,-10);for(int i=0;i<10;i++)tick5(&a,-.2f,.2f,1,&ride);assert(a.drive.drivetrain.brakes.handbrake[2]==7.5f&&a.drive.contacts.exported_forward<0&&isfinite(a.h));
 /* Reset discards transient preparation/contact/blend and retains providers. */
 stage1_drive_reset(&a.drive,a.v,a.h);assert(a.drive.contact_ready&&a.drive.contact_query==query&&a.drive.contacts.blend==1&&!a.drive.prepared&&!a.drive.contacts.exported_mask);for(int i=0;i<4;i++)assert(a.drive.contacts.wheel[i].travel==0&&a.drive.contacts.wheel[i].rate==0);Stage1Drive saved=a.drive;PhysClock clock={0};assert(phys_clock_steps(&clock,0)==0&&!memcmp(&saved,&a.drive,sizeof saved));
 DrvCar car2=car(1.8f);assert(!configured_init(&a.drive,&car2,&resistance,0)&&!a.drive.contact_ready);
 /* Collision velocity changes are accepted without reassigning wheel spin. */
 contact_init(&a,10);tick5(&a,.2f,.1f,0,&ride);float spin=a.drive.drivetrain.wheel[0].omega;a.v[0]=0;a.v[1]=.04f;float beforewall[2]={.1f,.04f};assert(phys_ride_wall_response(&ride,beforewall,a.v)>0);tick5(&a,0,0,0,&ride);assert(isfinite(spin)&&a.drive.drivetrain.wheel[0].omega!=a.drive.drivetrain.env.wheel[0].vx/.32f);
}
static void clock5(void){Trace ref,a;PhysRideState ride={.contact_mask=15};contact_init(&ref,10);for(int k=0;k<180;k++)tick5(&ref,k<120?.4f:-1,k<60?.2f:k<120?-.2f:0,k>=75&&k<90,&ride);int rates[]={30,60,90,144,240};for(unsigned i=0;i<sizeof rates/sizeof*rates;i++){contact_init(&a,10);PhysClock c={0};for(int frame=0;frame<3*rates[i];frame++){int count=phys_clock_steps(&c,1.0/rates[i]);for(int k=0;k<count;k++)tick5(&a,a.tick<120?.4f:-1,a.tick<60?.2f:a.tick<120?-.2f:0,a.tick>=75&&a.tick<90,&ride);}assert(a.tick==180&&a.h==ref.h&&a.p[0]==ref.p[0]&&!memcmp(&a.drive,&ref.drive,sizeof a.drive));}}
/* Independent keyboard policy: a direction request is not an accelerator for
 * the opposite actual gear. Inspect each post-step query, not only tick exit:
 * an Open clutch can change gear in the middle of a host tick. */
static Stage1Drive *direction_observed;
static int direction_samples;
static float direction_first_velocity;
static int direction_frame_samples;
static CtGround direction_query(void *u,const float q[3],int wheel){
 Stage1Drive *s=direction_observed;Drivetrain *d=&s->drivetrain;
 int opposite=s->reverse?d->gear>DRV_GEAR_N:d->gear==DRV_GEAR_R;
 assert(!opposite||d->throttle==0);
 assert(s->resistance_input.throttle==d->throttle);
 if(!direction_frame_samples++)direction_first_velocity=s->body.velocity[0];
 direction_samples++;return query(u,q,wheel);
}
static void watch_direction(Trace *t){direction_observed=&t->drive;t->drive.contact_query=direction_query;}
static void direction_handoff5(void){
 PhysRideState ride={.contact_mask=15};
 Trace launch;contact_init(&launch,0);watch_direction(&launch);
 tick5(&launch,1,0,0,&ride);assert(launch.drive.drivetrain.throttle==1);
 for(int k=0;k<600;k++)tick5(&launch,1,0,0,&ride);
 assert(launch.s>.05f&&launch.drive.drivetrain.gear>DRV_GEAR_N);
 for(int reverse=0;reverse<=1;reverse++)for(int mode=0;mode<4;mode++){
  Trace t;contact_init(&t,reverse?.1f:-.1f);tick5(&t,0,0,0,&ride);
  Drivetrain *d=&t.drive.drivetrain;int actual=reverse?2:DRV_GEAR_R;
  d->gear=d->target_gear=actual;d->mode=mode;
  d->engage=mode==DRV_CLUTCH_OPEN?0:mode==DRV_CLUTCH_LOCKED?1:.6f;
  d->pending_shift=0;t.drive.reverse=!reverse;
  float pedal=reverse?-1:1;watch_direction(&t);
  float h;drv_substep_count(1/PHYS_TICKRATE,&h);
  float incoming=t.drive.body.velocity[0]+h*t.drive.body.force[0]/t.drive.body.mass;
  direction_frame_samples=0;
  tick5(&t,pedal,0,0,&ride);
  assert(fabsf(direction_first_velocity-incoming)<2e-6f);
  /* TASK-BS: on this near-stationary car the pre-fix braking deadband recognised braking
   * only beyond 0.3 m/s, so the moment the car crossed zero the held pedal became full
   * throttle into a gearbox already latched to the pedalled direction. That idle thrust is
   * the shimmer, and these arms were its engine: pre-fix the reverse ones reached -19 m/s
   * and 19 m away in 10 s. A held pedal at standstill now keeps braking, so an arm that
   * starts inside the window and ends with no clutch to transmit thrust holds at its idle
   * limit instead of driving away - which is what the clutch progression decides here, not
   * the mode the fixture seeded, since an engaging clutch opened by an absent gear ends
   * fully open. Every arm with a thrust path leaves the window on its first tick and behaves
   * exactly as before, so the pedalled handoff stays covered here and in the game. */
  assert(d->throttle==0);
  if(!reverse)assert(d->brake==0&&d->target_gear==2);
  int holds=reverse&&mode!=DRV_CLUTCH_LOCKED;
  for(int k=0;k<600;k++)tick5(&t,pedal,0,0,&ride);
  holds=d->brake==1&&d->throttle==0;
  if(holds)assert(fabsf(t.s)<.03f);
  else      assert(t.s*(reverse?-1:1)>.02f);
  assert(reverse?d->gear==DRV_GEAR_R:d->gear>DRV_GEAR_N);
  assert(d->throttle==(holds?0:1)&&stage1_drive_rpm(&t.drive)>=d->car.idle_rpm-.01f);
 }
 /* The safety hold does not alter ordinary in-gear demand or the existing
  * forward anti-stall floor. Neutral launches are exercised by integration. */
 for(int reverse=0;reverse<=1;reverse++)for(int mode=0;mode<4;mode++){
  Trace t;contact_init(&t,0);tick5(&t,0,0,0,&ride);
  Drivetrain *d=&t.drive.drivetrain;d->gear=d->target_gear=reverse?DRV_GEAR_R:2;
  d->mode=mode;d->engage=mode==DRV_CLUTCH_OPEN?0:mode==DRV_CLUTCH_LOCKED?1:.6f;
  t.drive.reverse=reverse;watch_direction(&t);
  tick5(&t,reverse?-.3f:.3f,0,0,&ride);
  /* TASK-BS: a brake pedal held on a car that is already still now stays a service brake
   * instead of becoming reverse demand, which is what the reverse arm of this loop shows.
   * The forward arm keeps the pre-existing anti-stall floor untouched. */
  if(reverse)assert(d->throttle==0&&d->brake==.3f);
  else       assert(d->throttle==.5f&&d->brake==0);
 }
 /* Cancel/reissue a direction while an Open clutch still has the previous
  * target. This exercises gear changes within the tick and rapid W/S changes. */
 for(int reverse=0;reverse<=1;reverse++){
  Trace t;contact_init(&t,0);tick5(&t,0,0,0,&ride);
  Drivetrain *d=&t.drive.drivetrain;d->gear=reverse?DRV_GEAR_R:2;
  d->target_gear=reverse?2:DRV_GEAR_R;d->mode=DRV_CLUTCH_OPEN;
  d->engage=0;d->pending_shift=1;t.drive.reverse=reverse;watch_direction(&t);
  tick5(&t,reverse?-1:1,0,0,&ride);
  for(int k=0;k<240;k++)tick5(&t,k&1?-1:1,0,0,&ride);
  for(int k=0;k<900;k++)tick5(&t,1,0,0,&ride);
  assert(t.s>.05f&&d->gear>DRV_GEAR_N&&d->throttle==1);
 }
 /* Actual movement still determines service braking, including a direction
  * latch retained from an interrupted transition or external collision. */
 for(int reverse=0;reverse<=1;reverse++){
  Trace t;contact_init(&t,reverse?5:-5);tick5(&t,0,0,0,&ride);
  t.drive.reverse=reverse;watch_direction(&t);
  tick5(&t,reverse?-1:1,0,0,&ride);
  assert(t.drive.drivetrain.brake==1&&t.drive.drivetrain.throttle==0);
 }
 assert(direction_samples>10000);
 printf("Stage5 direction handoff: %d substep observations passed\n",direction_samples);
}
#ifndef STAGE5_TEST_NO_MAIN
static void reconfigure5(void){
 Trace t;contact_init(&t,10);BodyCar body={.inertia={.5f,1.5f,2},.yaw_scale=3};
 assert(!stage5_drive_body(&t.drive,&body,1,0,1));
 t.drive.nos_capacity=t.drive.drivetrain.car.nos_capacity=4;t.drive.nos_remaining=2;t.drive.body_surface[0]=.4f;t.drive.contact_event=7;t.drive.damage_mask=3;
 DrvCar c=car(1.8f);c.nos_capacity=3;LatCar l=lateral_car();CtCar ct=contact_car();ct.mass=c.mass;
 t.drive.drivetrain.tune.stability_off=0;
 Stage1Drive before=t.drive;BrkCar invalid=brakes;invalid.service=-1;
 assert(stage1_drive_reconfigure(&t.drive,&c,&resistance,&invalid,&l,&ct,&body,t.v,t.h)<0);
 assert(!memcmp(&t.drive,&before,sizeof before));
 assert(!stage1_drive_reconfigure(&t.drive,&c,&resistance,&brakes,&l,&ct,&body,t.v,t.h));
 assert(t.drive.drivetrain.car.mass==1.8f&&t.drive.contacts.car.mass==1.8f&&t.drive.dynamic_body);
 assert(t.drive.drivetrain.tune.stability_off==0 && t.drive.drivetrain.tune.is_player);
 assert(t.drive.contact_query==query&&t.drive.contact_event==7&&t.drive.body_surface[0]==.4f);
 assert(t.drive.damage_mask==3&&t.drive.nos_remaining==2&&fabsf(t.drive.exported_forward-10)<1e-5f);
}
/* The start-line hold: free revs in neutral, no movement, first gear after the hold. */
static void start_hold5(void){
 PhysRideState ride={.contact_mask=15};BodyCar body={.inertia={.5f,1.5f,2},.yaw_scale=3};Trace t;contact_init(&t,0);
 assert(!stage5_drive_body(&t.drive,&body,1,0,1));
 const Drivetrain *d=&t.drive.drivetrain;float low=1e9f,top=0;
 for(int k=0;k<30;k++)tick5(&t,0,0,1,&ride);   /* the scripted camera: automatic gearbox, so first gear is pending */
 assert(d->gear==DRV_GEAR_N&&d->target_gear==2);
 for(int k=0;k<30;k++){t.drive.start_hold=1;tick5(&t,0,0,1,&ride);}
 float x=t.p[0],y=t.p[1],idle=stage1_drive_rpm(&t.drive);
 assert(d->gear==DRV_GEAR_N&&fabsf(idle-d->car.idle_rpm)<50);
 for(int k=0;k<600;k++){t.drive.start_hold=1;tick5(&t,1,0,1,&ride);
  float rpm=stage1_drive_rpm(&t.drive);top=fmaxf(top,rpm);if(k>120)low=fminf(low,rpm);
  assert(d->gear==DRV_GEAR_N&&d->throttle==1&&d->brake==1);
  assert(hypotf(t.p[0]-x,t.p[1]-y)<.001f);}
 assert(top>d->car.max_rpm-100&&low>d->car.max_rpm*.95f);   /* on the limiter */
 for(int k=0;k<240;k++){t.drive.start_hold=1;tick5(&t,k<180?0:-1,0,1,&ride);}   /* the brake pedal asks for nothing */
 assert(stage1_drive_rpm(&t.drive)<low&&d->gear==DRV_GEAR_N&&!t.drive.reverse&&d->throttle==0);
 assert(hypotf(t.p[0]-x,t.p[1]-y)<.001f);
 t.drive.start_hold=0;for(int k=0;k<120;k++)tick5(&t,1,0,0,&ride);
 assert(d->gear>DRV_GEAR_N&&t.s>.05f);
 printf("Stage5 start hold: idle %.0f, limiter %.0f..%.0f, no movement before GO\n",idle,low,top);
}
/* Exercise the contact path, with and without the dynamic body. */
static void manual5(void){
 for(int dynamic=0;dynamic<2;dynamic++){
  Trace t;contact_init(&t,0);PhysRideState ride={.contact_mask=15};
  if(dynamic){BodyCar body={.inertia={.5f,1.5f,2},.yaw_scale=3};assert(!stage5_drive_body(&t.drive,&body,1,0,0));}
  Stage1Drive *s=&t.drive;Drivetrain *d=&s->drivetrain;
  stage1_drive_controls(s,1,0,0);s->start_hold=1;
  for(int i=0;i<60;i++)tick5(&t,1,0,0,&ride);
  assert(d->gear==DRV_GEAR_N);
  s->start_hold=0;
  for(int i=0;i<180;i++)tick5(&t,.2f,0,0,&ride);
  assert(d->gear==2);
  stage1_drive_controls(s,1,1,0);
  for(int i=0;i<120 && d->gear!=3;i++)tick5(&t,.2f,0,0,&ride);
  assert(d->gear==3);stage1_drive_controls(s,1,0,0);
  /* The pause option changes the next contact frame's selector as well. */
  stage1_drive_controls(s,0,0,0);tick5(&t,.2f,0,0,&ride);assert(d->sel_gear==-1);
  stage1_drive_controls(s,1,0,0);assert(s->manual_gear==d->gear);
  for(int i=0;i<900;i++)tick5(&t,-1,0,0,&ride);
  assert(d->gear==DRV_GEAR_R&&t.s<0);
  for(int i=0;i<900;i++)tick5(&t,1,0,0,&ride);
  assert(d->gear>=2&&t.s>0);
 }
}
static void automatic_trace5(void){
 Trace t;contact_init(&t,0);PhysRideState ride={.contact_mask=15};uint32_t hash=2166136261u;
 for(int i=0;i<1800;i++){
  tick5(&t,i<900?1:i<1200?0:-1,0,i>=1500,&ride);
  float values[]={t.p[0],t.p[1],t.v[0],t.v[1],t.s,t.drive.drivetrain.omega_e,
   t.drive.drivetrain.engage,t.drive.drivetrain.wheel[0].omega,t.drive.drivetrain.wheel[2].omega};
  for(unsigned j=0;j<sizeof values/sizeof *values;j++){
   uint32_t bits;memcpy(&bits,&values[j],4);hash=(hash^bits)*16777619u;
  }
  hash=(hash^(unsigned)t.drive.drivetrain.gear)*16777619u;
  hash=(hash^(unsigned)t.drive.drivetrain.target_gear)*16777619u;
 }
 assert(hash==0x206f7d98u);
}
typedef struct {float before_first,after_first,after_later,last;int before,after;} PeakWatch;
static void peak_watch(void *user,const Stage1Drive *s,float h,int prepared){
 PeakWatch *w=user;(void)h;
 float expected=prepared?(w->after?w->after_later:w->after_first):(w->before?w->last:w->before_first);
 for(int i=0;i<4;i++)assert(fabsf(s->drivetrain.env.wheel[i].peak_scale-(i<2?1:expected))<1e-6f);
 if(prepared){w->last=expected;w->after++;}else w->before++;
}
static void drift_peak_delay5(void){
 Trace t;PhysRideState ride={.contact_mask=15};DriftDriveData data=drift_fixture();
 BodyCar body={.inertia={.5f,1.5f,2},.yaw_scale=3};
 data.rear.value[0]=data.rear.value[1]=.75f;
 contact_init(&t,20);assert(!stage5_drive_body(&t.drive,&body,1,0,0));
 stage1_drive_drift(&t.drive,&data,NULL);
 PeakWatch watch={.before_first=1,.after_first=.75f,.after_later=.75f};
 t.drive.body_observe=peak_watch;t.drive.body_observe_user=&watch;
 tick5(&t,0,0,0,&ride);assert(watch.before>1 && watch.before==watch.after);
 data.rear.value[0]=data.rear.value[1]=.6f;
 watch=(PeakWatch){.before_first=.75f,.after_first=.75f,.after_later=.6f};
 tick5(&t,0,0,0,&ride);assert(watch.after>1 && watch.before==watch.after);
 stage1_drive_reset(&t.drive,t.v,t.h);assert(t.drive.drift_data==&data);
 watch=(PeakWatch){.before_first=1,.after_first=.6f,.after_later=.6f};
 tick5(&t,0,0,0,&ride);assert(watch.after>1 && watch.before==watch.after);
 /* Separate the previous export from this frame's straight, moving car.
  * Even below 1 m/s, the exported diagonal makes a 45 degree slide. */
 for(int i=0;i<3;i++)data.blend[i]=0;
 data.rear.value[0]=.25f;data.rear.value[1]=1.25f;
 CtState *c=&t.drive.contacts;
 c->exported_heading[0]=1;c->exported_heading[1]=0;
 c->exported_velocity[0]=.5f;c->exported_velocity[1]=-.5f;c->exported_forward=.5f;
 const float diagonal=.25f+.7853981634f;
 watch=(PeakWatch){.before_first=.6f,.after_first=.6f,.after_later=diagonal};
 tick5(&t,0,0,0,&ride);assert(watch.after>1 && watch.before==watch.after);
 c->exported_heading[0]=1;c->exported_heading[1]=0;
 c->exported_velocity[0]=10;c->exported_velocity[1]=0;c->exported_forward=10;
 watch=(PeakWatch){.before_first=diagonal,.after_first=diagonal,.after_later=.25f};
 tick5(&t,0,0,0,&ride);assert(watch.after>1 && watch.before==watch.after);
 stage1_drive_drift(&t.drive,NULL,NULL);assert(!t.drive.drift_data);
 watch=(PeakWatch){.before_first=1,.after_first=1,.after_later=1};
 tick5(&t,0,0,0,&ride);assert(watch.after>1 && watch.before==watch.after);
}
/* The wheel solver keeps full throttle and rear handbrake together.
 * The service brake also has an independent channel while moving. */
static void drift_pedals5(void) {
 const PhysRideState ride={.contact_mask=15};
 DriftDriveData drift=drift_fixture();
 const float pedals[]={0, nextafterf(.5f,0), .5f, 1, -1};
 for(int mode=0;mode<2;mode++)for(int i=0;i<5;i++){
  Trace t;contact_init(&t,20);
  if(mode)stage1_drive_drift(&t.drive,&drift,NULL);
  tick5(&t,pedals[i],.2f,1,&ride);
  const Drivetrain *d=&t.drive.drivetrain;
  assert(d->handbrake==1 && d->brake==(pedals[i]<0));
  assert(d->throttle==(pedals[i]>=.5f?pedals[i]:0));
  for(int k=0;k<4;k++){
   assert((d->brakes.handbrake[k]>0)==(k>=2));
   assert((d->brakes.frame.service[k]>0)==(pedals[i]<0));
  }
  tick5(&t,1,.2f,0,&ride);
  assert(d->throttle==1 && !d->handbrake && !d->brake);
  for(int k=0;k<4;k++)assert(!d->brakes.handbrake[k] && !d->brakes.frame.service[k]);
 }
}

static void drift5(void) {
 drift_pedals5();
 Trace ordinary,drift;PhysRideState ride={.contact_mask=15};DriftDriveData data=drift_fixture();
 contact_init(&ordinary,20);ordinary.v[1]=10/60.0f;
 ordinary.drive.contacts.car.bonus[0]=ordinary.drive.contacts.car.bonus[1]=0;
 stage1_drive_reset(&ordinary.drive,ordinary.v,0);drift=ordinary;
 stage1_drive_drift(&drift.drive,&data,NULL);
 /* The synthetic half-grip car takes twice as long to shed lateral speed.
  * Compare after 1.25 s: between the two constant-friction stopping times. */
 for(int i=0;i<75;i++){tick5(&ordinary,0,0,0,&ride);tick5(&drift,0,0,0,&ride);}
 float a=fabsf(60*(ordinary.v[1]*cosf(ordinary.h)-ordinary.v[0]*sinf(ordinary.h)));
 float b=fabsf(60*(drift.v[1]*cosf(drift.h)-drift.v[0]*sinf(drift.h)));
 printf("Stage5 synthetic drift: lateral ordinary %.5f drift %.5f m/s\n",a,b);
 assert(a<.1f&&b>1);
 assert(drift.drive.resistance_input.alternate==1);
 assert(drift.drive.contacts.grip_front==1&&drift.drive.contacts.grip_rear==1);
 /* No contact-memory steering cut or rear bonus in drift, including a bump. */
 drift.drive.contact_age=.1f;drift.drive.contact_top=20;
 stage1_steering_frame(&drift.drive,.5f,&drift.drive.contact_pose.axes);
 Stage1Drive bumped=drift.drive;drift.drive.contact_age=-1;
 drift.drive.steering=bumped.steering; /* compare from identical history and command */
 Stage1Drive clean=bumped;clean.contact_age=-1;
 stage1_steering_frame(&bumped,.5f,&bumped.contact_pose.axes);
 stage1_steering_frame(&clean,.5f,&clean.contact_pose.axes);
 assert(!memcmp(&bumped.steering,&clean.steering,sizeof clean.steering));
 for(int i=0;i<3;i++){drift.drive.drift_difficulty=i;assert(stage1_drift_yaw(&drift.drive,.5f,.25f)==-.0625f*(i+1));}
 assert(stage1_drift_yaw(&drift.drive,-.5f,.25f)==0);
 /* The final yaw knot differs for the local car and its opponent. */
 {
  DriftDriveData curves=data;Stage1Drive yaw=drift.drive;
  curves.yaw_curve[0][6][1]=0;curves.yaw_curve[1][6][1]=2;
  yaw.drift_data=&curves;yaw.drift_difficulty=0;yaw.resistance_input.contacts=2;
  float x0=curves.yaw_curve[0][5][0],x1=curves.yaw_curve[0][6][0];
  float mid=(x0+x1)*.5f,early=(curves.yaw_curve[0][4][0]+x0)*.5f;
  int layout=drv_drive_class(yaw.drivetrain.car.rear_share);
  float scale=curves.yaw[layout][0]*.25f;
  for(int player=0;player<=1;player++){
   yaw.drivetrain.tune.is_player=player;
   float end=player?0:2,prior=curves.yaw_curve[0][5][1];
   float shared=(curves.yaw_curve[0][4][1]+prior)*.5f;
   assert(fabsf(stage1_drift_yaw(&yaw,early,.25f)-shared*scale)<1e-6f);
   assert(fabsf(stage1_drift_yaw(&yaw,mid,.25f)-(prior+end)*.5f*scale)<1e-6f);
   assert(fabsf(stage1_drift_yaw(&yaw,x1,.25f)-end*scale)<1e-6f);
   assert(fabsf(stage1_drift_yaw(&yaw,x1+1,.25f)-end*scale)<1e-6f);
   assert(fabsf(stage1_drift_yaw(&yaw,-mid,-.25f)+(prior+end)*.5f*scale)<1e-6f);
   assert(stage1_drift_yaw(&yaw,mid,-.25f)==0);
   yaw.resistance_input.contacts=1;assert(stage1_drift_yaw(&yaw,mid,.25f)==0);
   yaw.resistance_input.contacts=2;
  }
 }
 /* Actual manual gearbox state advances on the drift contact path. */
 contact_init(&drift,20);stage1_drive_drift(&drift.drive,&data,NULL);
 stage1_drive_controls(&drift.drive,1,0,0);
 for(int i=0;i<240;i++)tick5(&drift,.6f,0,0,&ride);
 assert(drift.drive.drivetrain.gear==2);
 stage1_drive_controls(&drift.drive,1,1,0);
 for(int i=0;i<240;i++)tick5(&drift,.6f,0,0,&ride);
 assert(drift.drive.drivetrain.gear==3);
 /* Drift: a full handbrake opens the clutch, the pedal stays down and the engine revs
  * freely. Releasing it closes the clutch. A lighter pull and other races do not. */
 {
  Drivetrain*d=&drift.drive.drivetrain;
  assert(d->mode==DRV_CLUTCH_LOCKED&&!d->clutch_hold);
  float revs=d->omega_e;
  for(int i=0;i<12;i++){tick5(&drift,1,0,1,&ride);assert(d->mode==DRV_CLUTCH_OPEN&&d->throttle==1&&d->throttle_mult==1&&d->gear==3);}
  assert(d->omega_e>revs);
  for(int i=0;i<60;i++)tick5(&drift,1,0,0,&ride);
  assert(d->mode==DRV_CLUTCH_LOCKED&&!d->clutch_hold);
  /* The built-in Drift values are complete and favour rear grip only with rear drive. */
  DriftDriveData own;drift_drive_builtin(&own);assert(own.loaded&&DRV_CLASS_C==2);
  for(int k=0;k<3;k++)for(int i=2;i<11;i++)if(i!=6)assert(own.profile[k][i]>0&&own.profile[k][i]==own.profile[k][i+11]);
  assert(own.profile[DRV_CLASS_C][8]>own.profile[DRV_CLASS_C][7]&&own.profile[DRV_CLASS_A][8]<own.profile[DRV_CLASS_A][7]);
  /* The performance class survives a reset and rejects values outside 0..3. */
  assert(d->perf_class==-1);stage1_drive_class(&drift.drive,2);stage1_drive_class(&drift.drive,7);
  stage1_drive_reset(&drift.drive,drift.v,drift.h);assert(d->perf_class==2&&d->tune.perf_class==2);
  stage1_drive_controls(&drift.drive,1,0,0);
  Trace road;contact_init(&road,20);stage1_drive_controls(&road.drive,1,0,0);
  for(int i=0;i<240;i++)tick5(&road,.6f,0,0,&ride);
  int before=road.drive.drivetrain.mode;
  for(int i=0;i<12;i++)tick5(&road,1,0,1,&ride);
  assert(before==DRV_CLUTCH_LOCKED&&road.drive.drivetrain.mode==before&&!road.drive.drivetrain.clutch_hold);
 }
 /* Reconfiguration builds from ordinary data, then applies the mode once. */
 DrvCar c=car(1.2f);CtCar ct=contact_car();LatCar lat=lateral_car();BodyCar body={.inertia={1,2,3},.yaw_scale=1};
 assert(!stage1_drive_reconfigure(&drift.drive,&c,&resistance,&brakes,&lat,&ct,&body,drift.v,drift.h));
 assert(drift.drive.drift_data==&data&&drift.drive.drivetrain.car.mu_peak[0]==c.mu_peak[0]*.5f);
 stage1_drive_drift(&drift.drive,NULL,NULL);assert(!drift.drive.resistance_input.alternate);
 assert(!memcmp(&drift.drive.drivetrain.car,&c,sizeof c));
 /* The gameplay dynamic body retains its ordinary state/lifecycle selectors;
  * drift changes aero alignment and wheel grip, including on authored ID 3. */
 contact_init(&drift,20);surface_id=3;data.rear.value[0]=data.rear.value[1]=.75f;
 assert(!stage5_drive_body(&drift.drive,&body,1,0,0));
 drift.drive.session=drive_session_local(1,0);stage1_drive_drift(&drift.drive,&data,NULL);
 stage1_drive_controls(&drift.drive,1,0,0);
 for(int i=0;i<120;i++)tick5(&drift,.6f,0,0,&ride);
 assert(drift.drive.dynamic_initialized&&drift.drive.motion.adjusted&&drift.drive.body_mode.curve);
 assert(drift.drive.body_race==4&&drift.drive.drivetrain.gear==2);
 assert(drift.drive.drivetrain.env.wheel[2].peak_scale==.75f&&drift.drive.drivetrain.env.wheel[0].peak_scale==1);
 assert(drift.drive.contacts.wheel[0].surface==3);
}
int main(void){paired_surfaces5();automatic_trace5();manual5();direction_handoff5();start_hold5();components_extra();parser5();forward_snapshot5();integration5();clock5();reconfigure_nitrous5();reconfigure5();drift_peak_delay5();drift5();puts("Stage5 adapter: contact lifecycle, force accounting, handbrake/recovery, host pose, surfaces, reset/collision/clock passed");return 0;}

#endif

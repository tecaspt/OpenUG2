#include "career.h"
#include "drive_stage1.h"
#include "settings.h"
#include "car_rating.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    static CareerState saved, loaded;
    unsigned char file[16384], data[16+0x890]={0};
    uint32_t tag=0x34600, size=8+0x890;
    memcpy(data,&tag,4); memcpy(data+4,&size,4); memset(data+8,0x11,8);
    unsigned char *r=data+16;
    strcpy((char *)r,"SYNTH"); strcpy((char *)r+0x40,"CARS\\SYNTH\\GEOMETRY.BIN");
#define PUT(offset,value) do { float v=(value); memcpy(r+(offset),&v,4); } while(0)
    PUT(0x220,1.2f);
    for (unsigned i=0;i<4;i++) { PUT(0x130+0x30*i,.32f); memcpy(r+0x138+0x30*i,&i,4); }
    for (unsigned i=0;i<2;i++) { PUT(0x1e0+0x20*i,12); PUT(0x1ec+0x20*i,1.3f); PUT(0x1f0+0x20*i,1.1f); }
    PUT(0x2c8,4); PUT(0x2cc,4); PUT(0x2d0,.9f); PUT(0x2d4,.05f); PUT(0x2dc,2.5f);
    uint32_t count=4; memcpy(r+0x2d8,&count,4);
    PUT(0x2e0,-3); PUT(0x2e8,3); PUT(0x2ec,2); PUT(0x2f0,1.4f); PUT(0x2f4,1);
    PUT(0x300,1000); PUT(0x304,6000); PUT(0x308,7000); PUT(0x30c,.0003f);
    for (unsigned i=0;i<9;i++) PUT(0x310+4*i,.3f);
    for (unsigned i=0;i<3;i++) PUT(0x358+4*i,.03f);
    PUT(0x4e8,4.5f);
    cr_new(&saved,NULL,"SYNTH"); saved.tuning[0][0][9]=200; saved.tuning[0][3][9]=0;
    size_t n=cr_serialize(&saved,file,sizeof file);
    assert(n && cr_parse(&loaded,file,n)==ST_OK);
    const uint8_t (*tune)[41]=cr_physics_tuning(&loaded); assert(tune);
    DrvTuneDesc desc={9,2,9,1,-.1f,.2f};
    DrvUpgrade up={0}; up.tune=tune[0]; up.tune_desc=&desc; up.ntune_desc=1;
    DrvCar car; assert(stage1_car_read_upgraded(data,sizeof data,"SYNTH",&up,&car));
    assert(fabsf(car.final_front-4.2f)<1e-5f && car.final_front==car.final_rear);
    Stage1Drive drive; ResCar air={.drag=.0005f,.front=.12f,.rear=.18f};
    assert(stage1_drive_init(&drive,&car,&air,0)==0);
    assert(fabsf(drive.drivetrain.car.final_front-4.2f)<1e-5f);
    /* The grade-3 final-drive envelope depends on this car's top value.
     * The same saved byte therefore reaches different drivetrain ratios. */
    DrvTuneDesc final3={11,3,9,0,-.2f,.4f};
    up.tune_desc=&final3;
    assert(stage1_car_read_upgraded(data,sizeof data,"SYNTH",&up,&car));
    assert(fabsf(car.final_front-4.9f)<1e-5f);
    PUT(0x4e8,5.5f);
    assert(stage1_car_read_upgraded(data,sizeof data,"SYNTH",&up,&car));
    assert(fabsf(car.final_front-5.9f)<1e-5f);
    assert(stage1_drive_init(&drive,&car,&air,0)==0);
    assert(fabsf(drive.drivetrain.car.final_front-5.9f)<1e-5f);
    PUT(0x4e8,4.5f); up.tune_desc=&desc;
    up.tune=tune[cr_event_tuning_slot(2)]; /* Street X uses the fourth saved slot. */
    assert(stage1_car_read_upgraded(data,sizeof data,"SYNTH",&up,&car));
    assert(fabsf(car.final_front-3.9f)<1e-5f);
    /* Turbo edits change the composed curve while retaining its pre-edit sum. */
    for (unsigned i=0;i<9;i++) { PUT(0x334+4*i,.1f); PUT(0x620+4*i,.3f); }
    memset(loaded.tuning[0][0]+23,100,18);
    loaded.tuning[0][0][32]=200;
    DrvTuneDesc turbo={26,1,24,1,-.03f,.015f};
    up.tune=loaded.tuning[0][0]; up.tune_desc=&turbo;
    assert(stage1_car_read_upgraded(data,sizeof data,"SYNTH",&up,&car));
    assert(car.torque_secondary[0]>.1f);
    float sum=0; for (unsigned i=0;i<9;i++) sum+=car.torque[i];
    assert(fabsf(sum-3.6f)<1e-4f);
    assert(car.torque[0]>car.torque[1]);
    /* A tuned tire pair retains the separately installed unique grip. */
    PUT(0x65c,1.8f); PUT(0x660,1.6f);
    PUT(0x3d0,.2f); PUT(0x3d8,.1f);
    DrvTuneDesc tire={42,1,19,1,-.1f,.1f};
    up.tune_desc=&tire;
    loaded.tuning[0][0][19]=200;
    up.unique=0;
    DrvCar plain; assert(stage1_car_read_upgraded(data,sizeof data,"SYNTH",&up,&plain));
    assert(plain.mu_peak[0]>1.3f && plain.mu_slide[0]>1.1f);
    up.unique=CRAT_UNIQUE_TIRES;
    assert(stage1_car_read_upgraded(data,sizeof data,"SYNTH",&up,&car));
    assert(fabsf(car.mu_peak[0]-plain.mu_peak[0]-.2f)<1e-5f);
    assert(fabsf(car.mu_slide[0]-plain.mu_slide[0]-.1f)<1e-5f);
    memset(loaded.tuning[0][0]+23,100,18);
    loaded.tuning[0][0][23]=200;
    for (unsigned i=0;i<9;i++) PUT(0x5f0+4*i,.2f);
    DrvTuneDesc ecu={48,1,23,1,-.06f,.03f};
    up.tune_desc=&ecu;
    assert(stage1_car_read_upgraded(data,sizeof data,"SYNTH",&up,&car));
    assert(car.torque[0]>car.torque[1]);
    sum=0; for (unsigned i=0;i<9;i++) sum+=car.torque[i];
    assert(fabsf(sum-3.6f)<1e-4f);
    /* The scalar dispatch accepts non-rule-4 descriptors too. Verify that
     * the selected interval reaches the brake force distribution. */
    PUT(0x384,10); PUT(0x388,1); PUT(0x38c,.5f);
    DrvTuneDesc brake={40,1,18,1,-.1f,.2f};
    loaded.tuning[0][0][18]=200;
    up=(DrvUpgrade){.tune=loaded.tuning[0][0],.tune_desc=&brake,.ntune_desc=1};
    BrkCar brakes; BrkFrame frame;
    assert(stage3_car_read_upgraded(data,sizeof data,"SYNTH",&up,&brakes));
    assert(fabsf(brakes.rear_share-.7f)<1e-5f);
    brk_distribute(&brakes,&(BrkPedals){.service=1},0,&frame);
    assert(fabsf(frame.coefficient[2]-1.4f)<1e-5f);
    loaded.tuning[0][0][18]=0;
    assert(stage3_car_read_upgraded(data,sizeof data,"SYNTH",&up,&brakes));
    assert(fabsf(brakes.rear_share-.4f)<1e-5f);
    puts("save tuning physics: PASS");
    return 0;
}

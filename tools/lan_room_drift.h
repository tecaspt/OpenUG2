/* Two complete Drift drivers on the in-memory room transport. */
#include "lan_drift_host.h"
#include "race.h"

enum { DRIFT_FINISH, DRIFT_TIE, DRIFT_WITHDRAW, DRIFT_ENGINE, DRIFT_MENU, DRIFT_NO_POSE };

static void room_drift_case(int scenario) {
    int tie=scenario==DRIFT_TIE;
    int menu=scenario==DRIFT_MENU || scenario==DRIFT_NO_POSE;
    int ending=scenario==DRIFT_WITHDRAW?HOST:menu || scenario==DRIFT_ENGINE?GUEST:-1;
    Network *net=calloc(1,sizeof *net);assert(net);init(net);
    Lan *host=net->node[HOST].lan,*guest=net->node[GUEST].lan;
    LanRace settings={.event=4174,.kind=N2_RACE_DRIFT,.laps=1,.seed=7};
    host_room(net,&settings,"");
    LanGame game=discover(net);begin_join(net,&game);compare(net);finish_join(net,0);
    lan_set_ready(guest,1);advance(net,8);
    assert(lan_player(host,1) && lan_player(host,1)->ready);
    assert(lan_start(host,lan_race(host)) && lan_state(host)==LAN_LOADING);

    WRace race={.active=1,.kind=N2_RACE_DRIFT,.maxlaps=1,.ngate=1};
    race.gate[0]=(WGate){.x=0,.dx=1,.half=4};
    LanLayout layout;assert(lan_course_export(&layout,&race,0));
    LanCourse courses[LAN_PLAYERS]={0};LanDriftField field={0};
    for(int k=0;k<LAN_PLAYERS;k++)assert(lan_course_begin(&courses[k],&race,0,-1,0));
    assert(lan_drift_bind_host(host,&layout,&field,courses));
    for(int k=0;k<200 && !lan_loading_course(guest);k++)tick(net);
    assert(lan_loading_course(guest));
    lan_loaded(host);lan_loaded(guest);
    wait_state(net,HOST,LAN_RACE);wait_state(net,GUEST,LAN_RACE);
    uint32_t revision=lan_race(host)->revision;
    assert(!lan_drift_defer_quit(host));
    WRace reference[2]={race,race};
    for(int k=0;k<2;k++)world_race_begin(&reference[k],-1,0);
    const LanDriftProfile profile={.reference_speed=100,.vehicle_class=2};
    uint32_t finish[2]={50,90};
    if(tie)finish[1]=finish[0];
    if(ending>=0)finish[0]=finish[1]=90;
    for(uint32_t n=1;n<=90;n++) {
        for(int k=0;k<2;k++) {
            if(n>finish[k] || (ending==k && n>80))continue;
            const float velocity[2]={ending==k && n>20?0:.4f,ending==k && n>20?0:.3f};
            RrDriftInputs input=rr_drift_inputs_default();
            input.vehicle_class=profile.vehicle_class;
            input.wheel_reference_speed=profile.reference_speed;
            input.wheel_nonunit_count=4;
            race_drift_step_supplied(&reference[k].drift,velocity,0,1.0f/PHYS_TICKRATE,&input);
            LanDriftSample sample={.speed=input.speed,.angle=input.angle,
                                   .negative=(uint8_t)input.directional_trigger,.wheels=4};
            if(n==finish[k] && ending!=k) {
                sample.crossed=1;sample.from[0]=-1;sample.to[0]=1;
                world_race_rebase(&reference[k],-1,0);
                assert(world_race_progress_update(&reference[k],0,1,0) && reference[k].finished);
            }
            assert(lan_record_drift(net->node[k].lan,n,&profile,&sample));
            LanPose pose={.tick=n,.pos={1,0,0}};
            if(k!=GUEST || scenario!=DRIFT_NO_POSE)lan_pose(net->node[k].lan,&pose);
            if(ending==k && n==80) {
                assert(reference[k].drift.bank>0);
                if(k==HOST)lan_withdraw(host);
                else if(menu)assert(lan_drift_defer_quit(guest));
                else lan_failure(guest,LAN_FAIL_ENGINE);
                assert(!lan_record_drift(net->node[k].lan,n+1,&profile,&sample));
            }
        }
        /* Accumulate more than one batch, then allow normal delivery. */
        if(!menu && n>(ending>=0?80:30))tick(net);
    }
    assert(reference[0].drift.bank>0 && reference[1].drift.bank>0);
    if(ending<0)assert(tie ? reference[1].drift.bank==reference[0].drift.bank :
                             reference[1].drift.bank>reference[0].drift.bank);
    if(menu) {
        double begin=net->now;
        while(lan_drift_defer_quit(guest) && net->now-begin<6)tick(net);
        double delay=net->now-begin;
        assert(!lan_drift_defer_quit(guest) && delay>0 && delay<5.1);
        if(scenario==DRIFT_NO_POSE)assert(delay>=5);
        else assert(delay<5);
        leave_guest(net);
        wait_state(net,HOST,LAN_RESULTS);
        const LanStandings *table=lan_timed_results(host,revision);
        assert(table && table->row[0].status==LAN_ROW_FINISHED && table->row[1].status==LAN_ROW_QUIT);
        assert(table->row[1].score==(scenario==DRIFT_NO_POSE?0:(uint32_t)reference[1].drift.bank));
        cleanup(net);free(net);return;
    }
    wait_state(net,HOST,LAN_RESULTS);wait_state(net,GUEST,LAN_RESULTS);
    const LanStandings *a=lan_timed_results(host,revision),*b=lan_timed_results(guest,revision);
    assert(a && b && a->by_score && b->by_score);
    for(int k=0;k<2;k++) {
        int status=ending==k?(k==HOST?LAN_ROW_QUIT:LAN_ROW_ENGINE):LAN_ROW_FINISHED;
        uint32_t result_tick=ending==k?0:finish[k];
        assert(a->row[k].status==status && b->row[k].status==status);
        assert(a->row[k].tick==result_tick && b->row[k].tick==result_tick);
        assert(a->row[k].score==(uint32_t)reference[k].drift.bank);
        assert(b->row[k].score==a->row[k].score);
    }
    if(ending<0) {
        assert(lan_standings_place(a,1)==1 && lan_standings_place(a,0)==(tie?1:2));
        assert(lan_standings_place(b,1)==1 && lan_standings_place(b,0)==(tie?1:2));
    }
    if(tie) {
        /* If the host closes the room before the results page appears,
         * keep the completed table until the guest leaves. */
        lan_leave(host);drain(net);
        assert(lan_state(guest)==LAN_LOST);
        b=lan_timed_results(guest,revision);
        assert(b && b->row[0].score==b->row[1].score && b->row[0].score>0);
        lan_leave(guest);assert(!lan_timed_results(guest,revision));
        cleanup(net);free(net);return;
    }
    lan_lobby(host);wait_state(net,GUEST,LAN_LOBBY);
    a=lan_timed_results(host,revision);b=lan_timed_results(guest,revision);
    assert(a && b);
    for(int k=0;k<2;k++) {
        assert(a->row[k].score==(uint32_t)reference[k].drift.bank);
        assert(a->row[k].score==b->row[k].score && a->row[k].status==b->row[k].status);
    }
    if(ending==GUEST) {
        /* Reuse the room after a failure. Neither the old profile, the
         * terminal flag nor the previous tick number may leak into play. */
        LanTimedFixture fresh;
        lan_set_ready(guest,1);advance(net,8);
        assert(lan_start(host,lan_race(host)) && lan_state(host)==LAN_LOADING);
        lan_fixture_host(&fresh,host,N2_RACE_DRIFT,1);
        for(int k=0;k<200 && !lan_loading_course(guest);k++)tick(net);
        lan_fixture_loaded(&fresh,host);lan_fixture_loaded(&fresh,guest);
        wait_state(net,HOST,LAN_RACE);wait_state(net,GUEST,LAN_RACE);
        uint32_t next=lan_race(host)->revision;
        assert(next!=revision && !lan_timed_results(guest,revision));
        uint32_t expected[2];
        expected[0]=lan_fixture_drift(&fresh,host,100);
        expected[1]=lan_fixture_drift(&fresh,guest,400);
        assert(expected[1]>expected[0]);
        wait_state(net,HOST,LAN_RESULTS);wait_state(net,GUEST,LAN_RESULTS);
        for(int k=0;k<2;k++) {
            const LanStandings *table=lan_timed_results(net->node[k].lan,next);
            assert(table && table->by_score && lan_standings_place(table,1)==1);
            for(int j=0;j<2;j++) {
                assert(table->row[j].status==LAN_ROW_FINISHED && table->row[j].score==expected[j]);
                assert(lan_player(net->node[k].lan,j)->score==expected[j]);
            }
        }
    }
    cleanup(net);free(net);
}

static void room_drift(void) {
    room_drift_case(DRIFT_FINISH);room_drift_case(DRIFT_TIE);
    room_drift_case(DRIFT_WITHDRAW);room_drift_case(DRIFT_ENGINE);
    room_drift_case(DRIFT_MENU);room_drift_case(DRIFT_NO_POSE);
}

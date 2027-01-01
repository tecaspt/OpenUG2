#include "lan_outrun.h"
#include <assert.h>
#include <stdio.h>

static void samples(lan_outrun_sample p[4]) {
    unsigned i; memset(p,0,4*sizeof *p);
    for(i=0;i<4;i++) {
        p[i].present=p[i].road_valid=1;
        p[i].position.x=-(double)i*5;
        p[i].heading.x=p[i].road_direction.x=1;
        p[i].velocity.x=20;
    }
}
static void equal(const lan_outrun *a,const lan_outrun *b) {
    uint8_t x[LOR_STATE_BYTES],y[LOR_STATE_BYTES];
    assert(lan_outrun_write(a,x,sizeof x)); assert(lan_outrun_write(b,y,sizeof y));
    assert(memcmp(x,y,sizeof x)==0);
}
static int step(lan_outrun *s,lan_outrun_sample p[4],lan_outrun_event e[8]) {
    int n=lan_outrun_step(s,p,e); assert(n>0 && n<=8); assert(lor_valid(s)); return n;
}
static unsigned permutations;
static void replay_all(const lan_outrun *initial,const lan_outrun *want,
                       const lan_outrun_event *events,unsigned n,unsigned used,
                       lan_outrun peer) {
    unsigned i;
    if(used==((1u<<n)-1u)) { equal(&peer,want); ++permutations; return; }
    for(i=0;i<n;i++) if(!(used&(1u<<i))) {
        lan_outrun next=peer; int r=lan_outrun_apply(&next,&events[i]);
        assert(r>=0); assert(lan_outrun_apply(&next,&events[i])==0);
        replay_all(initial,want,events,n,used|(1u<<i),next);
    }
    (void)initial;
}
static void pass_tests(void) {
    lan_outrun_sample p[4]; double score; samples(p);
    p[1].position.x=1;
    assert(lor_pass(&p[0],&p[1],&score) && score==1);
    p[1].position.x=-1; assert(!lor_pass(&p[0],&p[1],&score));
    p[1].position.x=0; assert(lor_pass(&p[0],&p[1],&score) && score==0);
    p[1].position.x=30; assert(lor_pass(&p[0],&p[1],&score));
    p[1].position.x=30.0001; assert(!lor_pass(&p[0],&p[1],&score));
    /* Gate is road reference to challenger, not car-to-car distance. */
    p[0].position.x=-100; p[1].position.x=1;
    assert(lor_pass(&p[0],&p[1],&score) && score==101);
    p[1].heading.x=-1; assert(!lor_pass(&p[0],&p[1],&score));
    p[1].heading.x=0; p[1].heading.y=1;
    assert(lor_pass(&p[0],&p[1],&score)); /* perpendicular is admitted */
    samples(p); p[1].position.x=1; p[1].velocity.x=9.999;
    assert(!lor_pass(&p[0],&p[1],&score));
    p[1].velocity.x=10; assert(lor_pass(&p[0],&p[1],&score));
    p[0].velocity.x=9.999; p[1].velocity.x=0;
    assert(lor_pass(&p[0],&p[1],&score));
    p[0].road_valid=0; assert(!lor_pass(&p[0],&p[1],&score));
    samples(p); p[0].velocity.x=-20; p[0].heading.x=-1;
    p[1].position.x=-1; p[1].heading.x=-1;
    assert(lor_pass(&p[0],&p[1],&score) && score==1);
    p[1].heading.x=1; assert(!lor_pass(&p[0],&p[1],&score));
    /* Near-zero road-axis speed chooses orientation by heading. */
    p[0].velocity.x=0; p[0].velocity.y=20; p[1].heading.x=-1;
    assert(lor_pass(&p[0],&p[1],&score));
    p[0].heading.x=1; assert(!lor_pass(&p[0],&p[1],&score));
    /* Slow branch falls back to heading below squared 5 km/h velocity. */
    samples(p); p[0].velocity.x=0; p[1].velocity.x=0; p[1].position.x=1;
    assert(lor_pass(&p[0],&p[1],&score));
    p[1].position.x=0; assert(!lor_pass(&p[0],&p[1],&score));
    p[1].position.x=1; p[1].heading.x=-1;
    assert(!lor_pass(&p[0],&p[1],&score));
    p[1].heading.x=1; p[0].velocity.x=-1;
    assert(lor_pass(&p[0],&p[1],&score));
    p[0].velocity.x=-2; assert(!lor_pass(&p[0],&p[1],&score));
    /* The +/-5 km/h road-axis endpoints belong to the heading branch. */
    samples(p); p[0].velocity.y=20; p[0].heading.x=-1;
    p[1].heading.x=-1; p[1].position.x=-1;
    p[0].velocity.x=1.388888955116272;
    assert(lor_pass(&p[0],&p[1],&score));
    p[0].velocity.x+=0.000001; assert(!lor_pass(&p[0],&p[1],&score));
    p[0].heading.x=1; p[1].heading.x=1; p[1].position.x=1;
    p[0].velocity.x=-1.388888955116272;
    assert(lor_pass(&p[0],&p[1],&score));
    p[0].velocity.x-=0.000001; assert(!lor_pass(&p[0],&p[1],&score));
}
static void escape_tests(void) {
    unsigned count; lan_outrun_sample p[4]; lan_outrun_event e[8];
    for(count=2;count<=4;count++) {
        lan_outrun s,initial; int n;
        assert(lan_outrun_init(&s,count,0,123,0,0,0)); samples(p); initial=s;
        p[1].position.x=-301; n=step(&s,p,e);
        assert(s.eliminated[1]==1 && s.eliminated[0]==(count==2?1:LOR_NONE));
        assert(s.phase==(count==2?LOR_ROUND_OVER:LOR_RUNNING));
        replay_all(&initial,&s,e,(unsigned)n,0,initial);
        if(count>2) {
            p[1].position.x=0; step(&s,p,e); assert(s.eliminated[1]==1);
            p[2].position.x=-301;
            if(count==4) p[3].position.x=-302;
            step(&s,p,e); assert(s.phase==LOR_ROUND_OVER);
            assert(s.place[0]==1 && s.place[1]==count);
        }
        assert(s.points[0]==10 && s.lead_ticks[0]==s.tick);
        { unsigned id; for(id=0;id<count;id++) {
            unsigned place=s.place[id];
            assert(s.points[id]==(place==1?10u:place==2?6u:place==3?3u:0u));
        } }
        assert(s.points[1]==(count==2?6u:count==3?3u:0u));
    }
    {
        lan_outrun s; assert(lan_outrun_init(&s,2,0,1,0,0,0)); samples(p);
        p[1].position.x=-300; step(&s,p,e); assert(s.phase==LOR_RUNNING);
        p[1].position.z=0.01; step(&s,p,e); assert(s.phase==LOR_ROUND_OVER);
        assert(lan_outrun_init(&s,2,0,1,0,0,1)); samples(p);
        p[1].position.x=-304.9; step(&s,p,e); assert(s.phase==LOR_RUNNING);
        p[1].position.x=-304.9001; step(&s,p,e); assert(s.phase==LOR_ROUND_OVER);
    }
}
static void handoffs(void) {
    lan_outrun s; lan_outrun_sample p[4]; lan_outrun_event e[8]; unsigned i;
    assert(lan_outrun_init(&s,3,0,2,0,0,0)); samples(p);
    p[1].position.x=5; p[2].position.x=10; step(&s,p,e);
    assert(s.leader==2 && s.lead_ticks[0]==1 && s.pass_after==121);
    p[0].position.x=20; p[1].position.x=15;
    for(i=2;i<=121;i++) { step(&s,p,e); assert(s.leader==2); }
    step(&s,p,e); assert(s.leader==0 && s.lead_ticks[2]==121);
    assert(s.lead_since==122 && s.pass_after==242);
    /* Lockout guards only passing; an escape still settles immediately. */
    p[1].position.x=-400; p[2].position.x=-401; step(&s,p,e);
    assert(s.phase==LOR_ROUND_OVER && s.lead_ticks[0]==2);
    /* Equal candidate scores retain the first slot. */
    assert(lan_outrun_init(&s,4,0,2,0,0,0)); samples(p);
    p[1].position.x=p[2].position.x=p[3].position.x=2;
    step(&s,p,e); assert(s.leader==1);
}
static void departures(void) {
    lan_outrun s,peer; lan_outrun_sample p[4]; lan_outrun_event e[8]; int n;
    assert(lan_outrun_init(&s,4,3,12,0,0,0)); peer=s; samples(p);
    p[0].present=0; n=step(&s,p,e);
    assert(s.leader==1 && s.left[0] && s.eliminated[0]==1);
    replay_all(&peer,&s,e,(unsigned)n,0,peer);
    p[2].terminal=1; step(&s,p,e); assert(s.left[2]);
    p[3].position.x=-400; step(&s,p,e);
    assert(s.phase==LOR_ROUND_OVER && s.place[0]>=3 && s.place[2]>=3);
    assert(s.points[0]==0 && s.points[2]==0);
    assert(lan_outrun_next_round(&s,e)); assert(s.leader==1 && s.grid[1]==1);
    p[0].present=1; p[2].terminal=0; p[3].position.x=-10;
    step(&s,p,e); assert(!s.live[0] && !s.live[2]);
    p[3].present=0; step(&s,p,e); assert(s.phase==LOR_ABORTED);
    assert(s.points[1]==10 && !lan_outrun_next_round(&s,e));
    assert(lan_outrun_init(&s,2,0,0,0,0,0)); samples(p);
    p[1].present=0; step(&s,p,e);
    assert(s.phase==LOR_MATCH_OVER && s.winner==0 && s.points[1]==0);
    assert(lan_outrun_init(&s,3,0,0,0,0,0)); samples(p);
    p[1].position.x=1; step(&s,p,e); p[1].terminal=1;
    step(&s,p,e); assert(s.leader==0 && s.left[1]);
}
static void expiry(void) {
    lan_outrun s; lan_outrun_sample p[4]; lan_outrun_event e[8]; unsigned i;
    assert(lan_outrun_init(&s,2,0,9,2,0,0)); samples(p);
    /* Each leads exactly half the round. Second leader may lose the grid tie. */
    for(i=1;i<3600;i++) step(&s,p,e);
    p[1].position.x=1; step(&s,p,e); assert(s.leader==1);
    p[0].position.x=-1; p[1].position.x=0;
    for(i=3601;i<7200;i++) step(&s,p,e);
    assert(s.phase==LOR_RUNNING); step(&s,p,e);
    assert(s.phase==LOR_ROUND_OVER && s.timed);
    assert(s.lead_ticks[0]==3600 && s.lead_ticks[1]==3600);
    assert(s.place[0]==s.grid[0] && s.place[1]==s.grid[1]);
    assert(s.leader==(s.grid[0]==1?0u:1u));
    /* Three- and four-person expiry preserves every place and point award. */
    { unsigned count; for(count=3;count<=4;count++) {
        assert(lan_outrun_init(&s,count,0,9,2,0,0)); samples(p);
        for(i=0;i<7200;i++) step(&s,p,e);
        assert(s.phase==LOR_ROUND_OVER && s.timed && s.place[0]==1);
        for(i=0;i<count;i++) {
            assert(s.eliminated[i]==7200);
            if(i) assert(s.lead_ticks[i]==0);
            if(i && i+1<count) assert((s.grid[i]<s.grid[i+1])==(s.place[i]<s.place[i+1]));
        }
    } }
    /* Expiry executes during a handoff lockout too. */
    assert(lan_outrun_init(&s,2,0,9,2,0,0)); samples(p);
    for(i=1;i<7199;i++) step(&s,p,e);
    p[1].position.x=1; step(&s,p,e); assert(s.leader==1);
    step(&s,p,e); assert(s.timed && s.place[0]==1 && s.lead_ticks[1]==1);
}
static void targets_and_districts(void) {
    lan_outrun s,t; lan_outrun_sample p[4]; lan_outrun_event e[8]; unsigned i,mask=0;
    assert(lan_outrun_init(&s,2,0,4,0,10,0)); samples(p);
    p[1].position.x=-301; step(&s,p,e);
    assert(s.phase==LOR_MATCH_OVER && s.winner==0);
    assert(!lan_outrun_next_round(&s,e));
    /* 6+10 and 10+6 tie at 16; target reached, unique highest required. */
    assert(lan_outrun_init(&s,2,0,4,0,16,0)); samples(p);
    p[1].position.x=-301; step(&s,p,e); assert(s.phase==LOR_ROUND_OVER);
    assert(lan_outrun_next_round(&s,e)); samples(p); p[1].position.x=1;
    step(&s,p,e); assert(s.leader==1);
    p[0].position.x=-301; step(&s,p,e);
    assert(s.points[0]==16 && s.points[1]==16 && s.phase==LOR_ROUND_OVER);
    assert(lan_outrun_next_round(&s,e)); assert(s.leader==1 && s.grid[1]==1);
    samples(p); p[0].position.x=-400; step(&s,p,e);
    assert(s.phase==LOR_MATCH_OVER && s.winner==1 && s.points[1]==26);
    assert(lan_outrun_init(&s,4,0,12345,0,0,0)); t=s;
    for(i=0;i<1000;i++) {
        uint32_t previous=s.district; mask|=1u<<(previous-4091);
        equal(&s,&t); samples(p);
        p[1].position.x=p[2].position.x=p[3].position.x=-400;
        step(&s,p,e); step(&t,p,e); assert(s.phase==LOR_ROUND_OVER);
        assert(lan_outrun_next_round(&s,e)); assert(lan_outrun_next_round(&t,e));
        assert(s.district!=previous && s.leader==0 && s.grid[0]==1);
    }
    assert(mask==15);
    assert(lan_outrun_init(&s,4,0,123,0,0,0));
    assert(s.grid[0]==3 && s.grid[1]==1 && s.grid[2]==4 && s.grid[3]==2);
    /* Exhaustive seed sample: every district reachable, deterministic shuffle. */
    for(i=0;i<256;i++) {
        assert(lan_outrun_init(&s,4,3,i,0,0,0));
        assert(s.leader==0 && lor_valid(&s));
        assert(lan_outrun_init(&t,4,3,i,0,0,0)); equal(&s,&t);
    }
    { uint32_t seed=123; assert(lor_random(&seed,7)==4); assert(seed==UINT32_C(0x18ec3959)); }
}
static void state_and_replay(void) {
    lan_outrun s,initial,t,unchanged; lan_outrun_sample p[4];
    lan_outrun_event e[8],history[8],bad; uint8_t bytes[LOR_STATE_BYTES],broken[LOR_STATE_BYTES];
    unsigned i,total=0; int n;
    assert(lan_outrun_init(&s,2,0,19,0,0,0)); initial=s; samples(p);
    p[1].position.x=1; n=step(&s,p,e);
    for(i=0;i<(unsigned)n;i++) history[total++]=e[i];
    p[0].position.x=-301; n=step(&s,p,e);
    for(i=0;i<(unsigned)n;i++) history[total++]=e[i];
    assert(lan_outrun_next_round(&s,e)); history[total++]=e[0];
    samples(p); n=step(&s,p,e);
    for(i=0;i<(unsigned)n;i++) history[total++]=e[i];
    assert(total<=8); replay_all(&initial,&s,history,total,0,initial);
    t=initial; for(i=0;i<total;i++) assert(lan_outrun_apply(&t,&history[i])==1);
    equal(&s,&t);
    assert(lan_outrun_write(&s,bytes,sizeof bytes));
    { uint8_t guarded[LOR_STATE_BYTES+2]; memset(guarded,0xa5,sizeof guarded);
      assert(lan_outrun_write(&s,guarded+1,LOR_STATE_BYTES));
      assert(guarded[0]==0xa5 && guarded[LOR_STATE_BYTES+1]==0xa5);
      assert(memcmp(guarded+1,bytes,sizeof bytes)==0);
    }
    t=initial; assert(lan_outrun_read(&t,bytes,sizeof bytes)); equal(&s,&t);
    unchanged=t;
    for(i=0;i<sizeof bytes;i++) {
        assert(!lan_outrun_read(&t,bytes,i)); equal(&t,&unchanged);
    }
    assert(!lan_outrun_read(&t,bytes,sizeof bytes+1));
    assert(!lan_outrun_read(&t,NULL,sizeof bytes));
    /* Mutate every invariant class by word offset in canonical form. */
    {
        const unsigned word[]={0,4,5,6,7,8,10,12,14,15,16,18,22,34,38,42,46,47,48};
        for(i=0;i<sizeof word/sizeof word[0];i++) {
            unsigned j; memcpy(broken,bytes,sizeof bytes);
            for(j=0;j<4;j++) broken[word[i]*4+j]=255;
            assert(!lan_outrun_read(&t,broken,sizeof broken)); equal(&t,&unchanged);
        }
    }
    memcpy(broken,bytes,sizeof broken); memset(broken+13*4,0,4);
    assert(!lan_outrun_read(&t,broken,sizeof broken));
    memcpy(broken,bytes,sizeof broken); memset(broken+17*4,0,4);
    assert(!lan_outrun_read(&t,broken,sizeof broken));
    memcpy(broken,bytes,sizeof broken); broken[26*4]=2;
    broken[26*4+1]=broken[26*4+2]=broken[26*4+3]=0;
    assert(!lan_outrun_read(&t,broken,sizeof broken));
    bad=history[total-1]; bad.participant=4; assert(lan_outrun_apply(&t,&bad)==-1);
    bad=history[total-1]; ++bad.race_tick; assert(lan_outrun_apply(&t,&bad)==-1);
    bad=history[total-1]; bad.state.leader=4; assert(lan_outrun_apply(&t,&bad)==-1);
    equal(&t,&unchanged);
    p[1].position.x=NAN; assert(lan_outrun_step(&s,p,e)==-1); equal(&s,&unchanged);
    assert(!lan_outrun_init(&t,1,0,0,0,0,0));
    assert(!lan_outrun_init(&t,5,0,0,0,0,0));
    assert(!lan_outrun_init(&t,2,2,0,0,0,0));
    assert(!lan_outrun_init(&t,2,0,0,UINT32_MAX,0,0));
    assert(!lan_outrun_init(&t,2,0,0,0,0,2));
    /* Explicit refusal to wrap revision/tick protects ordering forever. */
    t=initial; t.revision=UINT32_MAX; samples(p);
    unchanged=t; assert(lan_outrun_step(&t,p,e)==-1); equal(&t,&unchanged);
    t=initial; t.tick=LOR_MAX_TICK; t.lead_since=t.tick; t.lead_ticks[0]=t.tick;
    unchanged=t; assert(lan_outrun_step(&t,p,e)==-1); equal(&t,&unchanged);
}
static void prestart(void) {
    lan_outrun s, before, read;lan_outrun_event e[LOR_MAX_EVENTS];
    uint8_t bytes[LOR_STATE_BYTES];
    assert(lan_outrun_init(&s,4,0,9,0,0,0));
    s.points[0]=10;s.points[1]=6;s.points[2]=3;s.points[3]=1;
    s.leader=2;before=s;
    assert(lan_outrun_prestart(&s,0xbu,e)==2);
    assert(e[0].kind==LOR_LEFT && e[0].participant==2 && e[1].kind==LOR_HANDOFF && e[1].participant==0);
    assert(s.phase==LOR_RUNNING && !s.tick && s.leader==0 && s.left[2] && !s.live[2] && s.eliminated[2]==0);
    assert(!memcmp(s.points,before.points,sizeof s.points) && !memcmp(s.grid,before.grid,sizeof s.grid));
    assert(lan_outrun_write(&s,bytes,sizeof bytes) && lan_outrun_read(&read,bytes,sizeof bytes));equal(&s,&read);
    before=s;assert(lan_outrun_prestart(&s,0xbu,e)==0);equal(&s,&before);
    assert(lan_outrun_prestart(&s,1u,e)==2 && s.phase==LOR_ABORTED);
    assert(!memcmp(s.points,before.points,sizeof s.points) && !memcmp(s.grid,before.grid,sizeof s.grid));
    assert(lan_outrun_write(&s,bytes,sizeof bytes) && lan_outrun_read(&read,bytes,sizeof bytes));equal(&s,&read);
    assert(lan_outrun_init(&s,3,0,1,0,0,0));before=s;
    assert(lan_outrun_prestart(&s,6u,e)==1 && s.phase==LOR_ABORTED && e[0].kind==LOR_HOST_LEFT);
    assert(!memcmp(s.points,before.points,sizeof s.points));
    s=before;s.tick=1;s.lead_since=1;s.lead_ticks[s.leader]=1;before=s;
    assert(lan_outrun_prestart(&s,7u,e)==-1);equal(&s,&before);
    s=before;s.tick=s.lead_since=s.lead_ticks[s.leader]=0;s.revision=UINT32_MAX;before=s;
    assert(lan_outrun_prestart(&s,3u,e)==-1);equal(&s,&before);
}
int main(void) {
    prestart(); pass_tests(); escape_tests(); handoffs(); departures(); expiry();
    targets_and_districts(); state_and_replay();
    printf("lan-outrun-test: passed (%u event permutations, duplicate delivery included)\n",permutations);
    return 0;
}

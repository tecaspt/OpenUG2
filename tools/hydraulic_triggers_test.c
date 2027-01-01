#undef NDEBUG
#include <assert.h>
#include <string.h>
#include "hydraulic_triggers.h"

static HydTriggers fresh(void) {
    HydTriggers t={0};
    return t;
}
static void none(HydEvents e) {
    assert(e.corner==-1 && e.direction==0 && e.bounce==0);
}
static void idle_and_bounce(void) {
    HydTriggers t=fresh(),before=t;const int zero[4]={0,0,0,0};
    none(hydraulic_triggers_tick(&t,zero,0,0,0));
    assert(!memcmp(&t,&before,sizeof t));
    HydEvents e=hydraulic_triggers_tick(&t,zero,4,0,0);
    assert(e.corner==-1 && e.direction==0 && e.bounce==1);
    assert(!memcmp(&t,&before,sizeof t));
    e=hydraulic_triggers_tick(&t,zero,4,0,1);
    assert(e.corner==-1 && e.bounce==0);
}
static void simultaneous_and_repeat(void) {
    HydTriggers t=fresh();const int in[4]={2,2,0,0};
    HydEvents e=hydraulic_triggers_tick(&t,in,0,0,0);
    assert(e.corner==0 && e.direction==1 && e.bounce==0);
    assert(t.state[0]==2 && t.state[1]==2);
    assert(t.history[0]==2 && t.history[1]==2);
    e=hydraulic_triggers_tick(&t,in,0,1,0);
    none(e);
    assert(t.state[0]==2 && t.state[1]==2);
}
static void stops_and_direction_changes(void) {
    HydTriggers t=fresh();
    t.state[0]=t.history[0]=2;t.state[1]=t.history[1]=2;t.attached=3;
    int in[4]={0,1,0,0};
    HydEvents e=hydraulic_triggers_tick(&t,in,0,0,0);
    assert(e.corner==0 && e.direction==0);
    assert(t.state[0]==0 && t.state[1]==1 && t.history[1]==2 && t.attached==2);
    e=hydraulic_triggers_tick(&t,in,0,0,0);
    assert(e.corner==1 && e.direction==0);
    assert(t.state[1]==1 && t.history[1]==1 && t.attached==0);
    in[0]=3;
    e=hydraulic_triggers_tick(&t,in,0,0,0);
    assert(e.corner==0 && e.direction==2);
    in[0]=2;
    e=hydraulic_triggers_tick(&t,in,0,0,0);
    assert(e.corner==0 && e.direction==1);
}
static void rapid_changes_and_history(void) {
    HydTriggers t=fresh();
    t.state[0]=1;t.state[1]=0;t.state[2]=3;t.state[3]=3;
    t.attached=1u<<2;
    const int in[4]={2,2,3,3};
    HydEvents e=hydraulic_triggers_tick(&t,in,0,1u,0);
    assert(e.corner==0 && e.direction==1);
    assert(t.history[0]==2 && t.state[0]==2);
    /* Status-2 history is refreshed for both fronts. Status 3 excludes an attached corner. */
    assert(t.history[1]==2 && t.history[2]==0 && t.history[3]==3);
}
static void invalid_inputs(void) {
    HydTriggers t=fresh(),before;int in[4]={0,0,0,0};
    in[2]=4;before=t;none(hydraulic_triggers_tick(&t,in,0,0,0));
    assert(!memcmp(&t,&before,sizeof t));
    in[2]=0;before=t;none(hydraulic_triggers_tick(&t,in,0x10,0,0));
    assert(!memcmp(&t,&before,sizeof t));
    before=t;none(hydraulic_triggers_tick(&t,in,0,0x10,0));
    assert(!memcmp(&t,&before,sizeof t));
    none(hydraulic_triggers_tick(NULL,in,0,0,0));
    none(hydraulic_triggers_tick(&t,NULL,0,0,0));
    assert(!memcmp(&t,&before,sizeof t));
}
static void finished_old_low_state(void) {
    HydTriggers t=fresh();t.state[1]=1;t.history[1]=3;t.attached=2;
    const int in[4]={2,1,0,0};
    HydEvents e=hydraulic_triggers_tick(&t,in,0,1u<<1,0);
    assert(e.corner==0 && e.direction==1);
    assert(t.history[1]==1 && t.state[1]==1);
    assert(t.attached==1);
}
static void status_three_attached_rules(void) {
    HydTriggers t=fresh();t.attached=1u<<2;
    const int in[4]={3,3,3,3};
    HydEvents e=hydraulic_triggers_tick(&t,in,0,0,0);
    assert(e.corner==0 && e.direction==2);
    assert(t.history[0]==3 && t.history[1]==3 && t.history[2]==0 && t.history[3]==3);
}
int main(void) {
    idle_and_bounce();simultaneous_and_repeat();stops_and_direction_changes();
    rapid_changes_and_history();invalid_inputs();finished_old_low_state();
    status_three_attached_rules();
    return 0;
}

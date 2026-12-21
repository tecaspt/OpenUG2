/* Synthetic vectors only; retail checks are a separate runtime helper. */
#include "fe_menu.h"
#include "race.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void quick_race_options(void) {
    const int max[]={0,3,3,3,3,3,5};
    RrOptions rules={.opponents=-1,.reverse=1};
    for(int kind=N2_RACE_CIRCUIT;kind<=N2_RACE_URL;kind++)
        assert(fet_race_options(rules,kind,0,0,1).opponents==max[kind]);
    assert(fet_race_options(rules,N2_RACE_DRAG,4402,0,1).opponents==2);
    assert(fet_race_options(rules,N2_RACE_DRIFT,4174,1,0).opponents==0);
    rules.opponents=5;
    assert(fet_race_options(rules,N2_RACE_STREETX,4601,0,1).opponents==3);
    assert(!fet_race_options(rules,N2_RACE_DRIFT,4311,0,0).reverse);
    assert(fet_race_options(rules,N2_RACE_URL,4701,0,1).reverse);
    rules.opponents=0;
    rules.lap_knockout=1;
    assert(fet_race_options(rules,N2_RACE_CIRCUIT,4011,0,1).opponents==3);
    assert(!fet_race_options(rules,N2_RACE_SPRINT,4101,0,1).lap_knockout);

    GameCatalog cat={.nev=2,.ev={
        {.id=4221,.kind=N2_RACE_DRAG,.allows_reverse=1},
        {.id=4202,.kind=N2_RACE_DRAG}
    }};
    FeChoice choice={.cat=&cat,.kind=N2_RACE_DRAG,.nevents=2,
        .event_indices={0,1},.option=1,.rules={.opponents=-1}};
    assert(fet_row_enabled(&choice,1));
    fet_move(&choice,-1,0,1);
    assert(choice.rules.reverse==1);
    fet_move(&choice,1,0,0);
    assert(choice.event_index==1 && !choice.rules.reverse && !fet_row_enabled(&choice,1));
    fet_move(&choice,1,0,1);
    assert(!choice.rules.reverse);
    cat.ev[1].id=4402;
    cat.ev[1].allows_reverse=1;
    choice.options_page=1;
    fet_move(&choice,1,0,1);
    assert(choice.rules.opponents==0);
    fet_move(&choice,-1,0,1);
    assert(choice.rules.opponents==2);
}

static void quick_race_cars(void) {
    GameCatalog cat={.ncar=9,.car={
        {.name="MIATA",.rated=1,.retail_type=4,.rating={0,0.5f}},
        {.name="CIVIC",.rated=1,.retail_type=5,.rating={0,0.5f}},
        {.name="CORSA",.rated=1,.retail_type=7,.rating={0,0.5f}},
        {.name="HUMMER",.rated=1,.retail_type=8,.rating={0,0.4f}},
        {.name="ESCALADE",.rated=1,.retail_type=10,.rating={0,0.5f}},
        {.name="SKYLINE",.rated=1,.retail_type=27,.rating={0,0.8f}},
        {.name="TRAFFIC",.rated=1,.traffic=1,.retail_type=3,.rating={0,0.4f}},
        {.name="CUSTOM",.rated=1,.retail_type=31,.rating={0,0.4f}},
        {.name="RX7",.rated=1,.retail_type=29,.rating={0,0.85f}}
    }};
    uint32_t seed=123;
    assert(fet_opponent_car(&cat,"MIATA",0,&seed)==1);
    assert(fet_opponent_car(&cat,"MIATA",1,&seed)==2);
    assert(fet_opponent_car(&cat,"HUMMER",0,&seed)==4);
    cat.car[1].rated=0;
    seed=3;
    assert(fet_opponent_car(&cat,"MIATA",0,&seed)==5);
    cat.ncar=1;
    assert(fet_opponent_car(&cat,"MIATA",0,&seed)==-1);

    GameCatalog widened={.ncar=3,.car={
        {.name="MIATA",.rated=1,.retail_type=4,.rating={0,0.5f}},
        {.name="SKYLINE",.rated=1,.retail_type=27,.rating={0,0.511f}},
        {.name="RX7",.rated=1,.retail_type=29,.rating={0,0.509f}}
    }};
    seed=3; /* The full retail pool puts SKYLINE before RX7. */
    assert(fet_opponent_car(&widened,"MIATA",0,&seed)==1);
    assert(seed==UINT32_C(4201007709));
    widened.car[0].opponent_scored=widened.car[1].opponent_scored=widened.car[2].opponent_scored=1;
    widened.car[0].opponent_score=0.5f;
    widened.car[1].opponent_score=0.9f;
    widened.car[2].opponent_score=0.5f;
    seed=3;
    assert(fet_opponent_car(&widened,"MIATA",0,&seed)==2);
    widened.car[2].opponent_scored=0;
    seed=3;
    assert(fet_opponent_car(&widened,"MIATA",0,&seed)==1);
}

int main(void) {
    assert(!fet_name_is_real(NULL));assert(!fet_name_is_real(""));
    assert(!fet_name_is_real(" 4202 "));assert(!fet_name_is_real("123"));
    assert(fet_name_is_real("Synthetic Avenue"));assert(fet_name_is_real("Route 12"));
    unsigned char a[48]={0},b[48]={0};
    assert(fet_same_layout(a,sizeof a,b,sizeof b));b[47]=1;
    assert(!fet_same_layout(a,sizeof a,b,sizeof b));b[47]=0;
    assert(!fet_same_layout(a,24,b,48));assert(!fet_same_layout(a,23,b,23));
    assert(!fet_same_layout(a,0,b,0));assert(!fet_same_layout(NULL,24,b,24));
    uint8_t rgba[]={1,2,3,0,4,5,6,0};
    assert(fet_map_opaque(rgba,2));assert(rgba[0]==1 && rgba[7]==255);
    rgba[7]=0;assert(!fet_map_opaque(rgba,2) && rgba[7]==0);
    assert(!fet_map_opaque(NULL,0));
    quick_race_options();
    quick_race_cars();
    puts("fe_polish_test: PASS");return 0;
}

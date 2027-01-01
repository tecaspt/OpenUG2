/* Bundle-derived impact and scrape rules, independent of the executable. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../src/sfx_game.c"

static uint32_t hash_name(const char *s) {
    uint32_t h=0xffffffffu;
    while (*s) h=h*33u+(unsigned char)*s++;
    return h;
}
static int active_layers(const SfxGame *g) {
    int n=0;for (int i=0;i<SFG_PENDING;i++) n+=g->pending[i].used;
    return n;
}

/* Frozen pre-change selector oracle, exercised independently of the current
 * dispatcher across the complete quantized range and its boundaries. */
static int previous_selector(int cls,float momentum,unsigned variant) {
    int base;float full;
    switch(cls) {
    case 0:base=6;full=54;break;
    case 1:base=22;full=7.5f;break;
    case 4:base=38;full=60;break;
    case 5:base=54;full=24;break;
    default:return -1;
    }
    if (!(momentum>0)) return -1;
    float norm=momentum/full;if(norm>1)norm=1;
    int strength=(int)(127*norm),q=(int)(strength*.15625f);
    if(q>19)q=19;
    int tier=(q>=2)+(q>=5)+(q>=11);
    return base+(int)(variant%4)+4*tier;
}
static void previous_selector_regression(SfxGame *g) {
    const int cls[]={0,1,4,5};const float full[]={54,7.5f,60,24};
    for (unsigned c=0;c<4;c++) for (unsigned v=0;v<12;v++) {
        assert(sfg_collision_select(g,cls[c],0,0,v)==-1);
        assert(sfg_collision_select(g,cls[c],0,-1,v)==-1);
        assert(sfg_collision_select(g,cls[c],0,NAN,v)==-1);
        assert(sfg_collision_select(g,cls[c],0,INFINITY,v)==-1);
        for (int i=0;i<=127;i++) {
            float x=full[c]*(float)i/127.0f;
            const float edge[]={nextafterf(x,-INFINITY),x,nextafterf(x,INFINITY)};
            for (int j=0;j<3;j++)
                assert(sfg_collision_select(g,cls[c],0,edge[j],v)==previous_selector(cls[c],edge[j],v));
        }
        for (int i=1;i<=20000;i++) {
            float x=full[c]*(float)i/10000;
            assert(sfg_collision_select(g,cls[c],0,x,v)==previous_selector(cls[c],x,v));
        }
    }
    assert(sfg_collision_select(g,0,0,28,0)==14);
    assert(sfg_collision_select(g,4,0,28,0)==46);
    assert(sfg_world_class(g,0,.707f,1)==5);
    assert(sfg_world_class(g,0,nextafterf(.707f,INFINITY),1)==4);
    assert(sfg_world_class(g,0,-.707f,1)==5);
    assert(sfg_world_class(g,0,nextafterf(-.707f,-INFINITY),1)==4);
}

static void check_material_gain(const SfxGame *source,int material_a,float momentum_a,
                                int material_b,float momentum_b,float ratio) {
    SfxGame *a=malloc(sizeof *a),*b=malloc(sizeof *b);assert(a && b);
    *a=*source;*b=*source;
    memset(a->pending,0,sizeof a->pending);memset(b->pending,0,sizeof b->pending);
    assert(sfg_collision_select(a,7,material_a,momentum_a,0)==
           sfg_collision_select(b,7,material_b,momentum_b,0));
    assert(collision_play(a,7,material_a,momentum_a));
    assert(collision_play(b,7,material_b,momentum_b));
    int compared=0;
    for (int i=0;i<SFG_PENDING;i++) {
        assert(a->pending[i].used==b->pending[i].used);
        if (a->pending[i].used) {
            assert(a->pending[i].sample==b->pending[i].sample);
            assert(fabsf(a->pending[i].gain-b->pending[i].gain*ratio)<1e-6f);
            compared++;
        }
    }
    assert(compared>0);free(a);free(b);
}

static void synthetic_bundle(void) {
    SfxGame *g=calloc(1,sizeof *g);assert(g);
    /* A made-up family starts at a different index and has no retail data. */
    for (int i=0;i<32;i++) {
        int f=i/16,t=i/4%4,v=i%4;
        SfgEvent *e=g->event+13+i;
        e->valid=1;e->count=(uint8_t)(2+t);e->name_hash=10000u+f*1000u+t*10u+v;
    }
    builtin_rules(g);
    for (int f=0;f<2;f++) for (int t=0;t<4;t++) for (int v=0;v<4;v++)
        assert(g->builtin_event[f][t][v]==13+f*16+t*4+v);
    /* A broken run takes the bounded first-valid general fallback. */
    g->event[20].valid=0;builtin_rules(g);
    assert(g->builtin_event[0][0][0]==13 && g->builtin_event[1][3][3]==13);
    /* A damaged event can supply the full unsigned range for both gains.
       Exercise the upper clamp and a variance that exceeds the layer gain. */
    int16_t pcm=0;
    g->have_events=g->have_impact=g->nimpact=1;
    g->impact[0].pcm=&pcm;g->impact_gain[0]=1;
    g->event[13].volume=UINT16_MAX;
    g->event[13].layer[0].gain=UINT16_MAX;
    g->event[13].layer[1].gain_variance=UINT16_MAX;
    g->seed=UINT16_MAX-1;
    assert(collision_play(g,7,0,1));
    assert(active_layers(g)==2 && g->pending[0].gain==1 && g->pending[1].gain==0);
    memset(g->event,0,sizeof g->event);builtin_rules(g);
    assert(sfg_collision_select(g,3,0,8,0)==-1);
    free(g);
}

int main(int argc,char **argv) {
    assert(argc==2);
    synthetic_bundle();
    SfxGame *automatic=sfg_create(argv[1],44100);
    SfxGame *g=sfg_create_builtin(argv[1],44100);
    assert(automatic && g && !sfg_routing_loaded(g));
    assert(!strcmp(sfg_rules_name(g),"built-in"));
    assert(sfg_material_count(g)==6 && (sfg_groups(g)&SFG_HAS_SCRAPE));
    assert(g->have_events && g->have_impact);
    assert(g->have_pass_events && g->pass_event[0].valid && g->pass_event[STITCH_PASS_COUNT-1].valid);
    previous_selector_regression(g);
    /* Its published rules and object hashes do not depend on a readable PE. */
    assert(sfg_material_index(g,hash_name("TRAFFIC_CONE"))==1);
    assert(sfg_material_index(g,hash_name("ROAD_SIGN_METAL"))==2);
    assert(sfg_material_index(g,hash_name("TRASHCAN"))==3);
    assert(sfg_material_index(g,hash_name("METAL_FENCE"))==4);
    assert(sfg_material_index(g,hash_name("GLASS"))==5);
    assert(sfg_material_index(g,hash_name("UNRECOGNISED"))==0);
    for (int i=0;i<sfg_material_count(g);i++) {
        const char *name=sfg_material_name(g,i);
        assert(name && sfg_material_index(g,hash_name(name))==i);
    }
    assert(sfg_vehicle_class(g,0,.6f,0)==0);
    assert(sfg_vehicle_class(g,0,.601f,0)==1);
    assert(sfg_world_class(g,.6f,.6f,1)==5);
    assert(sfg_world_class(g,.601f,0,1)==3);
    assert(sfg_world_class(g,0,.707f,1)==5);
    assert(sfg_world_class(g,0,.7071f,1)==4);
    assert(sfg_vehicle_class(g,NAN,0,0)==-1 && sfg_world_class(g,0,NAN,1)==-1);
    assert(sfg_scrape_level(g,15)==63.0f/127.0f);
    assert(sfg_scrape_level(g,30)==1 && sfg_scrape_level(g,NAN)==0);

    /* On the installed bundle the discovered tiers have distinct variants;
       bounds straddle each of the chosen round thresholds. */
    for (int family=0;family<2;family++) for (int tier=0;tier<4;tier++) {
        SfgEvent ev;int first=g->builtin_event[family][tier][0];
        assert(first>=0 && sfg_collision_event(g,first,&ev));
        for (int v=0;v<4;v++) {
            int id=g->builtin_event[family][tier][v];SfgEvent e;
            assert(sfg_collision_event(g,id,&e) && e.name_hash==ev.name_hash+(unsigned)v);
        }
    }
    const float boundary[]={2,8,16};
    for (int k=0;k<3;k++) {
        int lo=sfg_collision_select(g,7,0,boundary[k]-.01f,0);
        int hi=sfg_collision_select(g,7,0,boundary[k],0);
        assert(lo!=hi && lo==g->builtin_event[0][k][0] && hi==g->builtin_event[0][k+1][0]);
    }
    assert(sfg_collision_select(g,7,1,16,0)==g->builtin_event[0][2][0]);
    assert(sfg_collision_select(g,7,2,8,0)==g->builtin_event[1][2][0]);
    assert(sfg_collision_select(g,7,3,8,0)==g->builtin_event[1][2][0]);
    assert(sfg_collision_select(g,7,4,8,0)==g->builtin_event[1][2][0]);
    assert(sfg_collision_select(g,7,5,8,0)==g->builtin_event[0][2][0]);
    assert(sfg_collision_select(g,3,0,16,0)==g->builtin_event[0][2][0]);
    assert(builtin_impact_gain(7,1)==.3f && builtin_impact_gain(7,2)==1);
    assert(builtin_impact_gain(7,3)==1 && builtin_impact_gain(7,4)==.5f);
    assert(builtin_impact_gain(7,5)==.5f && builtin_impact_gain(3,0)==1);
    for (int cls=0;cls<=6;cls++) assert(builtin_impact_gain(cls,1)==1);
    check_material_gain(g,1,16,5,8,.6f); /* cone .3 vs glass .5 */
    check_material_gain(g,4,8,2,8,.5f);  /* fence .5 vs sign 1 */
    check_material_gain(g,3,8,2,8,1);   /* bin and sign are unity */
    assert(sfg_collision_select(g,0,0,NAN,0)==-1);

    assert(sfg_contact(g,1,0,0,0)==0);
    assert(sfg_contact(g,1,0,0,8)==1 && active_layers(g)>0);
    assert(sfg_contact(g,1,0,0,8)==0);
    assert(sfg_contact(g,2,1,0,8)==1);
    SfgInput impact={.master=1};int16_t block[735];long long hit_energy=0;
    for (int tick=0;tick<90;tick++) {
        memset(block,0,sizeof block);sfg_render(g,&impact,block,735);
        for (int i=0;i<735;i++) hit_energy+=(long long)block[i]*block[i];
    }
    assert(hit_energy>0);
    sfg_contacts_begin(g,sfg_contact_lifetime(g));
    assert(sfg_contact(g,1,0,0,8)==0);
    sfg_contacts_begin(g,.001f);
    assert(sfg_contact(g,2,1,0,8)==1);
    memset(g->pending,0,sizeof g->pending);sfx_stop_all(g->mix);

    SfgInput in={.master=1,.scrape=sfg_scrape_level(g,15),.scrape_gain=1};
    int16_t pcm[735];long long energy=0;
    for (int tick=0;tick<90;tick++) {
        memset(pcm,0,sizeof pcm);sfg_render(g,&in,pcm,735);
        assert(g->vscrape && sfx_active(g->mix,g->vscrape));
        for (int i=0;i<735;i++) energy+=(long long)pcm[i]*pcm[i];
    }
    assert(energy>0);
    int voice=g->vscrape;in.scrape=0;memset(pcm,0,sizeof pcm);sfg_render(g,&in,pcm,735);
    assert(g->vscrape==voice && sfx_active(g->mix,voice));
    in.scrape_gain=0;sfg_render(g,&in,pcm,735);assert(!g->vscrape);

    if (!sfg_routing_loaded(automatic)) {
        assert(!strcmp(sfg_rules_name(automatic),"built-in"));
        assert(sfg_contact(automatic,1,0,0,8)==1);
        assert(sfg_groups(automatic)&SFG_HAS_SCRAPE);
    }
    sfg_destroy(g);sfg_destroy(automatic);
    puts("built-in collision routing, material hashes, repeat and scrape: PASS");
    return 0;
}

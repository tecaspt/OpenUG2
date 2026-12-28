/* Collision events and scheduling for the installed PC sound banks and mix map. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../src/sfx_game.c"

int main(int argc, char **argv)
{
    assert(argc == 2);
    SfxGame *g = sfg_create(argv[1], 44100); assert(g && g->have_events);
    assert(!sfg_routing_loaded(g) && !strcmp(sfg_rules_name(g),"built-in"));
    for (int i = 0; i < g->nimpact; i++) {
        assert(g->bimpact.samples[i].priority == 50);
        assert(g->bimpact.samples[i].sample_volume == 127);
        assert(g->impact_gain[i] == 1.0f);
    }
    /* Slot attenuation applies to the absolute map output; exercise a different
       authored slot value and truncated input without copying a map table. */
    char map_path[1024];
    assert(snprintf(map_path,sizeof map_path,"%s/SOUND/MIXMAPS/MAPOUTPUT.mxb",argv[1])<(int)sizeof map_path);
    FILE *map=fopen(map_path,"rb");assert(map && !fseek(map,0,SEEK_END));
    long map_len=ftell(map);assert(map_len>64 && !fseek(map,0,SEEK_SET));
    unsigned char *map_data=malloc((size_t)map_len);assert(map_data);
    assert(fread(map_data,1,(size_t)map_len,map)==(size_t)map_len);fclose(map);
    float map_gain,lower_gain;
    assert(scrape_mix_parse(map_data,(size_t)map_len,&map_gain));
    assert(fabsf(map_gain-g->scrape_static_gain)<1e-6f);
    assert(!scrape_mix_parse(map_data,16,&lower_gain));
    size_t base=pe_u32(map_data+0x24), pos=base+pe_u32(map_data+base+20);
    while (pos+4<(size_t)map_len && ((pe_u32(map_data+pos)>>8)&15)!=1)
        pos+=4*(1+(pe_u32(map_data+pos)&15));
    assert(pos+8<=(size_t)map_len && ((pe_u32(map_data+pos+4)>>16)&255)==9);
    map_data[pos+4]=(unsigned char)(-600);map_data[pos+5]=(unsigned char)((uint16_t)-600>>8);
    assert(scrape_mix_parse(map_data,(size_t)map_len,&lower_gain));
    assert(fabsf(lower_gain-map_gain*powf(10,-600.0f/2000))<1e-5f);
    free(map_data);
    SfgEvent e;
    assert(sfg_collision_event(g, 38, &e));
    SfgEvent wall_event=e;
    assert(e.count > 0 && e.volume > 0);
    for (unsigned i = 0; i < e.count; i++) assert(e.layer[i].bank == 0);
    assert(sfg_collision_event(g, 50, &e) && e.count == 11);
    assert(!sfg_collision_event(g, 289, &e));
    assert(sfg_wall_class(.707f) == 5 && sfg_wall_class(.7071f) == 4);
    assert(sfg_wall_class(-.7071f) == 4);
    assert(sfg_collision_select(g, 4, 0, .001f, 0) == 38);
    assert(sfg_collision_select(g, 4, 0, .001f, 3) == 41);
    assert(sfg_collision_select(g, 4, 0, 60.f, 0) == 50);
    assert(sfg_collision_select(g, 5, 0, 24.f, 0) == 66);
    assert(sfg_collision_select(g, 0, 0, 54.f, 0) == 18);
    assert(sfg_collision_select(g, 1, 0, 7.5f, 0) == 34);
    assert(sfg_collision_select(g, 4, 0, 0, 0) == -1);
    assert(sfg_collision_select(g, 9, 0, 1, 0) == -1);

    assert(sfg_vehicle_class(g,0,0,0)==0);
    assert(sfg_vehicle_class(g,0,.7f,0)==1);
    assert(sfg_vehicle_class(g,NAN,0,0)==-1);
    assert(sfg_world_class(g,.7f,0,1)==3);
    assert(sfg_world_class(g,0,1,1)==4);
    assert(sfg_world_class(g,0,0,1)==5);
    SfxGame empty={0};
    assert(!sfg_routing_loaded(&empty));
    assert(sfg_contact(&empty,1,4,0,10)==-1);
    assert(sfg_collision_select(&empty,4,0,10,0)==-1);
    for (int cls=0;cls<=8;cls++) for (int material=0;material<sfg_material_count(g);material++) {
        for (unsigned variant=0;variant<8;variant++) {
            int low=sfg_collision_select(g,cls,material,.001f,variant);
            int high=sfg_collision_select(g,cls,material,100,variant);
            assert(low>=0 && high>=0 && high<SFG_EVENTS);
            assert(sfg_collision_event(g,low,&e) && sfg_collision_event(g,high,&e));
        }
    }
    assert(sfg_collision_select(g,0,0,NAN,0)==-1);
    assert(sfg_collision_select(g,0,0,INFINITY,0)==-1);
    assert(sfg_material_count(g)==BUILTIN_MATERIALS);
    assert(sfg_material_name(g,1) && !strcmp(sfg_material_name(g,1),"TRAFFIC_CONE"));
    assert(!sfg_material_name(g,BUILTIN_MATERIALS) && sfg_contact_lifetime(g)>0);
    assert(sfg_scrape_level(g,0)==0 && sfg_scrape_level(g,NAN)==0);
    assert(sfg_scrape_level(g,30)>=1);
    assert(sfg_scrape_level(g,15)==63.0f/127.0f);
    assert(sfg_material_index(g,0)==0);
    assert(sfg_contact(g, 10, 4, 0, 0)==0);
    assert(sfg_contact(g, 10, 4, 0, 1)==1);
    assert(sfg_contact(g, 10, 4, 0, 1)==0);
    assert(sfg_contact(g, 11, 4, 0, 1)==1);
    sfg_contacts_begin(g,g->routing.lifetime);
    assert(sfg_contact(g, 10, 4, 0, 1)==0);
    sfg_contacts_begin(g,.001f);
    assert(sfg_contact(g, 11, 4, 0, 1)==1);
    assert(sfg_contact(g, 10, 4, 0, 1)==0);
    memset(g->pending,0,sizeof g->pending);
    memset(g->pair,0,sizeof g->pair);
    memset(g->variant,0,sizeof g->variant);

    /* The priority is independent of the volume applied to each layer. */
    uint32_t seed = g->seed;
    assert(sfg_collision(g, 4, .001f));
    float unity = g->pending[0].gain;
    assert(unity > 0);
    memset(g->pending, 0, sizeof g->pending);
    g->seed = seed; g->variant[4] = 0;
    g->impact_gain[wall_event.layer[0].sample] = 64.0f / 127.0f;
    assert(sfg_collision(g, 4, .001f));
    assert(fabsf(g->pending[0].gain - unity * (64.0f / 127.0f)) < 1e-6f);
    memset(g->pending, 0, sizeof g->pending);
    g->seed = seed; g->variant[4] = 0; g->impact_gain[wall_event.layer[0].sample] = 1;

    /* A weak front contact schedules all authored layers with their delays. */
    assert(sfg_collision(g, 4, .001f));
    int used = 0;
    for (int i = 0; i < SFG_PENDING; i++) if (g->pending[i].used) {
        assert(used < wall_event.count);
        assert(g->pending[i].sample == wall_event.layer[used].sample);
        assert(g->pending[i].frames == (unsigned)((wall_event.layer[used].delay + 30) * 44100 / 1000));
        used++;
    }
    assert(used == wall_event.count);
    SfgInput in = {0}; in.master = 1;
    int first=0;
    for (int i=1;i<used;i++) if (g->pending[i].frames<g->pending[first].frames) first=i;
    unsigned frames=g->pending[first].frames;
    int16_t *out=calloc(frames+1,sizeof *out);assert(out);
    sfg_render(g, &in, out, (int)frames);
    for (unsigned i=0;i<frames;i++) assert(out[i]==0);
    assert(g->pending[first].used && !g->pending[first].frames);
    sfg_render(g, &in, out+frames, 1);
    assert(!g->pending[first].used);free(out);
    /* The scrape graph owns one loop: level changes retune the same voice,
       a zero release stops it, and replay uses a separate mixer. */
    sfx_stop_all(g->mix);memset(g->pending,0,sizeof g->pending);
    int16_t scrape_out[4096]={0};
    in.scrape=.5f;in.scrape_gain=1;
    sfg_render(g,&in,scrape_out,4096);
    int scrape_voice=g->vscrape;assert(scrape_voice && sfx_active(g->mix,scrape_voice));
    int audible=0;for (int i=0;i<4096;i++) audible|=scrape_out[i]!=0;assert(audible);
    float first_target=g->wander_pitch.target;
    for (int i=0;i<12;i++) {
        memset(scrape_out,0,sizeof scrape_out);sfg_render(g,&in,scrape_out,4096);
        assert(g->vscrape==scrape_voice && sfx_active(g->mix,scrape_voice));
    }
    assert(g->wander_pitch.target!=first_target || g->wander_pitch.remaining!=8);
    in.scrape=.8f;sfg_render(g,&in,scrape_out,512);
    assert(g->vscrape==scrape_voice && sfx_active(g->mix,scrape_voice));
    in.scrape=0;sfg_render(g,&in,scrape_out,512);
    assert(g->vscrape==scrape_voice && sfx_active(g->mix,scrape_voice));
    in.scrape=.25f;sfg_render(g,&in,scrape_out,512);
    assert(g->vscrape==scrape_voice && sfx_active(g->mix,scrape_voice));
    in.scrape_gain=0;sfg_render(g,&in,scrape_out,512);
    assert(!sfx_active(g->mix,scrape_voice) && !g->vscrape);
    in.scrape=NAN;in.scrape_gain=1;sfg_render(g,&in,scrape_out,512);
    assert(!g->vscrape);
    SfxGame bad={0};bad.bscrape.file=g->bscrape.file;bad.bscrape.file_len=0x40;
    assert(!scrape_graph(&bad));
    /* Replay seek drops delayed replay events and restores the live queue and loop. */
    in.scrape=.5f;in.scrape_gain=1;sfg_render(g,&in,scrape_out,512);
    int live_scrape=g->vscrape;assert(live_scrape && sfx_active(g->mix,live_scrape));
    SfxGame before = *g;
    assert(sfg_replay(g, 1));
    assert(sfg_collision(g, 5, 1));
    assert(sfg_replay(g, 2));
    for (int i = 0; i < SFG_PENDING; i++) assert(!g->pending[i].used);
    assert(sfg_replay(g, 0));
    assert(!memcmp(g, &before, sizeof before));
    assert(g->vscrape==live_scrape && sfx_active(g->mix,live_scrape));
    sfg_destroy(g);
    puts("collision event data, selection, delay and replay: PASS");
    return 0;
}

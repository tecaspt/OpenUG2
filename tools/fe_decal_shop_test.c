#include "fe_garage.c"
#include <assert.h>
#include <stdio.h>

static CareerData data;
typedef struct Purchase { CareerState *state; int calls, fail; } Purchase;
static int buy(void *user,int group,unsigned slot,uint32_t key) {
 Purchase *p=user; p->calls++;
 if(p->fail)return CR_VIS_E_SAVE;
 int zone=decal_group_zone(group);
 if(slot>=CR_DECAL_COLOUR_FIRST && slot<CR_DECAL_COLOUR_FIRST+CR_DECAL_SLOTS)
  return cr_decal_colour_set(p->state,slot-CR_DECAL_COLOUR_FIRST,key)==ST_OK?CR_PERF_OK:CR_PERF_E_ARG;
 if(slot>=CR_DECAL_LAYOUT_FIRST && slot<CR_DECAL_LAYOUT_FIRST+CR_DECAL_ZONES)
  return cr_decal_layout_set(p->state,(unsigned)zone,key)==ST_OK?CR_PERF_OK:CR_PERF_E_ARG;
 p->state->extra_visual[p->state->active][slot]=key;
 if(!key && slot>=CR_DECAL_FIRST && slot<CR_DECAL_FIRST+CR_DECAL_SLOTS)
  p->state->decal_colour[p->state->active][slot-CR_DECAL_FIRST]=0;
 return CR_PERF_OK;
}
int main(void) {
 const char *root=getenv("OPENUG2_DATA");assert(root && cd_load(&data,root));
 CareerState state;cr_new(&state,&data,"350Z");state.stage=5;state.bank=100000;
 Purchase p={.state=&state};FeGarage *g=feg_create(root);assert(g);
 assert(feg_shop(g,CD_SHOP_PAINT,0));
 feg_visual_shop(g,&state,&data,CR_VIS_DECALS,buy,&p);
 assert(g->nvisual==6);
 for(int zone=0;zone<4;zone++) {
  assert(g->cursor==zone && g->group==CR_VIS_DECALS);
  assert(feg_input(g,FES_IN_ACCEPT)==1 && g->page==FEG_VIS_MENU && !g->decal_stage);
  assert(g->decal_layout_skipped && g->nvisual==(zone<2?1:6));
  assert(feg_input(g,FES_IN_ACCEPT)==1 && g->decal_stage==2);
  assert(feg_input(g,FES_IN_BACK)==1 && g->page==FEG_VIS_MENU && !g->decal_stage);
  assert(feg_input(g,FES_IN_BACK)==1 && g->group==CR_VIS_DECALS && g->cursor==zone);
  assert(!p.calls);
  assert(feg_input(g,FES_IN_RIGHT)==0);
 }
 assert(feg_input(g,FES_IN_ACCEPT)==1 && g->decal_stage==1 && g->noffers>=2);
 unsigned slot;uint32_t key;
 assert(feg_visual_preview(g,&slot,&key) && slot==CR_DECAL_LAYOUT_FIRST+5);
 int initial=g->cursor;
 assert(feg_input(g,FES_IN_RIGHT)==0);
 if(g->cursor==initial)assert(feg_input(g,FES_IN_LEFT)==0);
 assert(g->cursor!=initial && feg_visual_preview(g,&slot,&key));
 uint32_t wanted=key;
 assert(feg_input(g,FES_IN_ACCEPT)==0 && g->confirm);
 assert(feg_input(g,FES_IN_BACK)==0 && !g->confirm && !p.calls);
 assert(feg_input(g,FES_IN_ACCEPT)==0 && g->confirm);
 p.fail=1;assert(feg_input(g,FES_IN_ACCEPT)==0 && p.calls==1);
 assert(!state.decal_layout[0][5] && g->decal_stage==1);
 while(g->cursor>0 && g->offers[g->cursor].part->key!=wanted)feg_input(g,FES_IN_LEFT);
 while(g->cursor+1<g->noffers && g->offers[g->cursor].part->key!=wanted)feg_input(g,FES_IN_RIGHT);
 assert(g->offers[g->cursor].part->key==wanted);
 p.fail=0;assert(feg_input(g,FES_IN_ACCEPT)==0 && g->confirm);
 assert(feg_input(g,FES_IN_ACCEPT)==1 && state.decal_layout[0][5]==wanted);
 assert(g->page==FEG_VIS_MENU && g->nvisual>0);
 const DecalLayout *layout=decal_layout_selected(&g->decal_catalog,"350Z",5,0,wanted);
 assert(layout);
 for(int i=0;i<g->nvisual;i++)assert(layout->slot_mask & (1u<<((g->visual[i].id-CR_DECAL_FIRST)%8)));
 snprintf(g->root,sizeof g->root,"/missing-decal-data");
 assert(feg_input(g,FES_IN_ACCEPT)==1 && g->decal_stage==2);
 assert(g->noffers==1 && !g->offers[0].part);
 assert(feg_input(g,FES_IN_BACK)==1 && g->page==FEG_VIS_MENU);
 snprintf(g->root,sizeof g->root,"%s",root);
 assert(feg_input(g,FES_IN_ACCEPT)==1 && g->decal_stage==2);
 assert(feg_panel_slot(g)==g->decal_slot);
 for(int i=1;i<g->noffers;i++) {
  assert(g->offers[i].part);
  g->cursor=i;g->offers[i].installed=1;
  int calls=p.calls;
  assert(feg_input(g,FES_IN_ACCEPT)==0 && g->decal_stage==2 && !g->confirm);
  assert(g->selected.id==g->decal_slot && !strcmp(g->notice,"Installed") && p.calls==calls);
  g->offers[i].installed=0;
 }
 g->cursor=0;
 int open=-1;for(int i=1;i<g->noffers;i++)if(g->offers[i].open){open=i;break;}
 assert(open>0);while(g->cursor<open)feg_input(g,FES_IN_RIGHT);
 assert(feg_visual_preview(g,&slot,&key) && slot==(unsigned)g->decal_slot && key);
 state.decal_colour[0][g->decal_slot-CR_DECAL_FIRST]=0x12345678u;
 assert(feg_input(g,FES_IN_ACCEPT)==0 && g->confirm);
 assert(feg_input(g,FES_IN_ACCEPT)==1 && !g->decal_stage && g->page==FEG_VIS_MENU);
 assert(state.extra_visual[0][g->decal_slot]==key);
 assert(state.decal_colour[0][g->decal_slot-CR_DECAL_FIRST]==0x12345678u);
 assert(feg_input(g,FES_IN_ACCEPT)==1 && g->decal_stage==2);
 assert(g->offers[g->cursor].installed);
 assert(feg_input(g,FES_IN_ACCEPT)==0 && g->decal_stage==2 && !g->confirm);
 while(g->cursor>0)feg_input(g,FES_IN_LEFT);
 assert(!g->offers[g->cursor].part);
 assert(feg_input(g,FES_IN_ACCEPT)==0 && g->confirm);
 assert(feg_input(g,FES_IN_ACCEPT)==1 && !state.extra_visual[0][g->decal_slot]);
 assert(!state.decal_colour[0][g->decal_slot-CR_DECAL_FIRST]);
 assert(!g->decal_stage && g->page==FEG_VIS_MENU);
 assert(feg_input(g,FES_IN_BACK)==1 && g->decal_stage==1);
 assert(feg_input(g,FES_IN_BACK)==1 && g->group==CR_VIS_DECALS);
 feg_destroy(g);puts("decal shop selection, save failure, preview, and back navigation: pass");
 return 0;
}

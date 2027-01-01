/* [inferred] Garage flow over retail carousel packages. See GARAGE.md. */
#include "fe_garage.h"
#include "fe_screen.h"
#include "car_mod.h"
#include "settings.h"
#include "decal_shop.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
typedef struct FegVisualPage {
 CrVisualMenu selected;
 int group, cursor;
} FegVisualPage;

struct FeGarage {
 char root[512],car[32],loaded_car[32],status[220];
 GarageConfig current;GarageCatalog catalog;Garage model;
 FegSaveFn save;void *save_user;int recovery;char notice[160];
 int shop_type;uint32_t slot_mask;
 int page,cursor,slot_cursor,first,count,slots[CR_VIS_MAX_MENU],nslots;
 GarageRims rims;int rims_ready,rims_suv,brands[32],nbrands,brand,back_page,exact_rims,rim_size_mode;
 CrRimBrands rim_brands;
 int rim_start[GARAGE_MAX_RIMS+1],rim_styles,rim_panel,rim_preview;
 const char *last_brand;
 uint16_t last_rim[2]; /* separate style memory for regular wheels and spinners */
 const CareerState *career;
 const CareerData *data;
 FegVisualBuyFn buy;
 void *buy_user;
 int group, depth, nvisual, noffers, direct, asked, step;
 uint32_t confirm; /* purchase or installation question, retained across a removal notice */
 uint32_t warning; /* text key of what the part would take off the car, or why it cannot be fitted */
 FegVisualPage trail[3];
 CrVisualMenu visual[CR_VIS_MAX_MENU], selected, parent_label;
 int lock_shown, career_order; /* lock icon state, -1 unknown; lists sorted for the career */
 uint8_t locked[CR_VIS_MAX_MENU]; /* category locks of `visual` */
 CrVisualOffer offers[CR_VIS_MAX_OFFERS];
 DecalCatalog decal_catalog;
 CdVisualPart decal_offers[CR_VIS_MAX_OFFERS];
 CrVisualMenu decal_zone_label, decal_slot_label;
 int decal_stage, decal_slot, decal_layout_cursor, decal_slot_cursor;
 int decal_layout_skipped;
 char cash[40], price[32],rim_label[80],rim_price[24];
 char labels[GC_MAX][72];
 GuiCarousel carousel;GvCarousel view;GvEntry entry[GC_MAX];
};
FeGarage *feg_create(const char *root){FeGarage *g=calloc(1,sizeof *g);if(g){g->shop_type=-1;g->slot_mask=~0u;snprintf(g->root,sizeof g->root,"%s",root?root:"");}return g;}
void feg_destroy(FeGarage *g){free(g);}
int feg_busy(const FeGarage *g){return g&&(g->model.editing||g->model.inflight||g->model.action||g->recovery);}
int feg_set_save(FeGarage *g,FegSaveFn save,void *user){if(!g||feg_busy(g))return 0;g->save=save;g->save_user=user;return 1;}
static void model_reset(FeGarage *g,const GarageConfig *cfg) {
 uint32_t serial=g->model.serial;garage_init(&g->model,&g->catalog,cfg);g->model.serial=serial;
}
static int career_outer(const FeGarage *g) {
 return g->career && g->data && g->career->active<g->career->nowned && g->career->active<CR_MAX_OWNED ?
  cd_rim_outer(g->data,g->career->owned[g->career->active]) : 0;
}
static void clear_career_rims(FeGarage *g) {
 if(!g->exact_rims)return;
 g->exact_rims=0;g->rims_ready=0;g->nbrands=0;g->rims.count=0;
 g->rim_styles=0;g->rim_size_mode=0;g->rim_preview=0;
}
static int spinner_page(const FeGarage *g) {
 return g->exact_rims && g->group==CR_VIS_SPECIALTY;
}
static int wheel_offer(const FeGarage *g,unsigned id,CrVisualOffer *offer) {
 return spinner_page(g)?cr_spinner_offer(g->career,g->data,id,offer):cr_rim_offer(g->career,g->data,id,offer);
}
static void slots_build(FeGarage *g) {
 g->nslots=0;if((g->slot_mask&(1u<<GARAGE_KIT))&&g->catalog.menu[GARAGE_KIT].count>1)g->slots[g->nslots++]=GARAGE_KIT;
 if((g->slot_mask&(1u<<GARAGE_RIM))&&g->rims.count)g->slots[g->nslots++]=GARAGE_RIM;
 for(int i=0;i<N2_PART_COUNT;i++)if((g->slot_mask&(1u<<i))&&g->catalog.menu[i].count>1)g->slots[g->nslots++]=i;
}
int feg_shop(FeGarage *g,int type,uint32_t mask) {
 if(!g||feg_busy(g)||type < -1||type>6)return 0;
 clear_career_rims(g);
 if(g->career_order){g->career_order=0;g->loaded_car[0]=0;}
 g->career=NULL;g->data=NULL;g->buy=NULL;g->group=0;g->depth=0;g->confirm=0;g->warning=0;
 g->decal_stage=0;g->decal_catalog=(DecalCatalog){0};
 g->shop_type=type;g->slot_mask=type<0?~0u:mask;slots_build(g);
 g->page=type<0?FEG_HUB:g->nslots?FEG_SLOTS:FEG_EMPTY;g->cursor=0;return 1;
}
static void visual_menu_build(FeGarage *g)
{
 g->nvisual=cr_visual_menu_state(g->group,g->career,g->visual);
 int zone=decal_group_zone(g->group);
 if(zone>=0 && g->career && g->career->active<g->career->nowned &&
    g->career->active<CR_MAX_OWNED) {
  N2CarConfig cfg=cr_car_config(g->career)->car;
  cr_visual_preview_config(g->career,g->data,CD_VISUAL_SLOTS,0,&cfg);
  const DecalLayout *layout=decal_layout_selected(&g->decal_catalog,
   g->career->owned[g->career->active],(unsigned)zone,cfg.widebody,
   g->career->decal_layout[g->career->active][zone]);
  int kept=0;
  for(int i=0;i<g->nvisual;i++) {
   unsigned placement=(unsigned)(g->visual[i].id-CR_DECAL_FIRST);
   if(layout && placement/8==(unsigned)zone && (layout->slot_mask&(1u<<(placement%8)))) {
    g->visual[kept]=g->visual[i];g->locked[kept]=0;kept++;
   }
  }
  g->nvisual=kept;return;
 }
 int count=0;
 for(int i=0;i<g->nvisual;i++) {
  CrVisualMenu row=g->visual[i];
  if(g->group==CR_VIS_COMPONENTS && !cr_audio_mount_available(g->career,g->data,(unsigned)row.id))continue;
  int slot=row.id-CR_VIS_LEGACY;
  if(slot>=0 && (!((1u<<slot)&g->slot_mask) ||
      (slot==GARAGE_RIM?(g->rims.count==0 && !(g->group==CR_VIS_BODY && career_outer(g))):g->catalog.menu[slot].count<=1)))continue;
  g->locked[count]=row.id<CD_VISUAL_SLOTS && cr_visual_menu_locked(g->career,g->data,g->group,(unsigned)row.id);
  g->visual[count++]=row;
 }
 g->nvisual=count;
}

void feg_visual_shop(FeGarage *g,const CareerState *s,const CareerData *cd,int group,
                     FegVisualBuyFn buy,void *user)
{
 if(!g||feg_busy(g)||!s||!cd||!buy)return;
 clear_career_rims(g);
 g->career=s;g->data=cd;g->buy=buy;g->buy_user=user;
 g->group=group;g->depth=0;g->direct=0;g->cursor=0;g->confirm=0;g->warning=0;g->notice[0]=0;
 g->decal_stage=0;g->decal_catalog=(DecalCatalog){0};
 if(group==CR_VIS_DECALS && s->active<s->nowned && s->active<CR_MAX_OWNED)
  decal_catalog_load(g->root,s->owned[s->active],cd,&g->decal_catalog);
 g->page=FEG_VIS_MENU;
 g->selected=(CrVisualMenu){0};
 visual_menu_build(g);
}

static void visual_parts_build(FeGarage *g)
{
 int zone=decal_group_zone(g->group);
 if(zone>=0 && g->decal_stage==1) {
  g->noffers=0;
  N2CarConfig cfg=cr_car_config(g->career)->car;
  cr_visual_preview_config(g->career,g->data,CD_VISUAL_SLOTS,0,&cfg);
  int kit=zone<3?0:cfg.widebody>1?cfg.widebody:0;
  const DecalLayout *installed=decal_layout_selected(&g->decal_catalog,
   g->career->owned[g->career->active],(unsigned)zone,cfg.widebody,
   g->career->decal_layout[g->career->active][zone]);
  for(int i=0;i<g->decal_catalog.count && g->noffers<CR_VIS_MAX_OFFERS;i++) {
   const DecalLayout *layout=&g->decal_catalog.entries[i];
   if(layout->zone!=zone || layout->widebody!=kit)continue;
   int n=g->noffers++;
   g->decal_offers[n]=(CdVisualPart){.key=layout->key};
   snprintf(g->decal_offers[n].name,sizeof g->decal_offers[n].name,"%s",layout->name);
   g->offers[n]=(CrVisualOffer){.part=&g->decal_offers[n],.open=1,
                               .installed=installed && installed->key==layout->key};
  }
  return;
 }
 g->noffers=cr_visual_offers(g->career,g->data,g->group,(unsigned)g->selected.id,g->offers);
 if(zone>=0 && g->decal_stage==2 && g->noffers>0) {
  char path[1024];long length=0;
  unsigned char *data=NULL;
  if(snprintf(path,sizeof path,"%s/CARS/TEXTURES.BIN",g->root)<(int)sizeof path)
   data=n2_read_file(path,&length);
  uint32_t size=0;
  const unsigned char *slots=data?n2_tpk_slots(data,length,&size):NULL;
  int kept=1;
  for(int i=1;i<g->noffers;i++) {
   const CdVisualPart *part=g->offers[i].part;
   uint32_t key=cr_visual_decal_texture(part,(unsigned)g->selected.id);
   N2Tex tex={0};
   int ok=key && slots && n2_load_car_tex_from_slots(data,length,slots,size,key,&tex);
   free(tex.rgb);free(tex.alpha);free(tex.dxt);
   if(ok)g->offers[kept++]=g->offers[i];
  }
  free(data);g->noffers=kept;
 }
}

static int visual_enter_parts(FeGarage *g,CrVisualMenu row)
{
 g->parent_label=g->selected;g->selected=row;g->slot_cursor=g->cursor;g->cursor=0;
 visual_parts_build(g);
 if(!g->noffers){g->cursor=g->slot_cursor;g->selected=g->parent_label;return 0;}
 for(int i=0;i<g->noffers;i++)if(g->offers[i].installed){g->cursor=i;break;}
 if(g->group==CR_VIS_CARBON && row.id==9)
  g->warning=cr_hood_warning(g->career,g->data,1);
 g->page=FEG_VIS_PARTS;return 1;
}

int feg_visual_preview(const FeGarage *g,unsigned *slot,uint32_t *key)
{
 if(!g || !slot || !key)return 0;
 if(g->exact_rims && g->page==FEG_RIMS) {
  /* The cursor can lead a delayed or rejected upload. Keep the fitted
   * spinner visible until the host actually replaces it. */
  if(!g->rim_preview)return 0;
  if(spinner_page(g)) {
   CrVisualOffer offer;
   if(!wheel_offer(g,g->model.displayed.rim_id,&offer) || !offer.part)return 0;
   *slot=31;*key=offer.part->key;return 1;
  }
  *slot=CR_VIS_LEGACY+GARAGE_RIM;*key=0;return 1;
 }
 if(g->career && g->page==FEG_PARTS && g->model.slot==N2_PART_HOOD) {
  *slot=CR_VIS_LEGACY+N2_PART_HOOD;*key=0;return 1;
 }
 if(g->page!=FEG_VIS_PARTS || g->cursor<0 || g->cursor>=g->noffers)return 0;
 const CrVisualOffer *offer=&g->offers[g->cursor];
 *slot=(unsigned)g->selected.id;
 *key=offer->part?offer->part->key:0;
 return 1;
}

int feg_panel_slot(const FeGarage *g)
{
 if(!g)return -1;
 if(g->page==FEG_PARTS)return CR_VIS_LEGACY+g->model.slot;
 if(g->page==FEG_RIMS && spinner_page(g))return 31;
 if(g->page==FEG_BRANDS || g->page==FEG_RIMS)return CR_VIS_LEGACY+GARAGE_RIM;
 if(!g->career)return -1;
 if(g->group==CR_VIS_AUDIO || g->group==CR_VIS_COMPONENTS)return 34;
 if(decal_group_zone(g->group)>=0 && g->decal_stage)
  return g->decal_stage==1?CR_DECAL_FIRST+decal_group_zone(g->group)*8:g->decal_slot;
 return g->page==FEG_VIS_PARTS?g->selected.id:-1;
}

int feg_open_slot(const FeGarage *g)
{
 int slot=feg_panel_slot(g);
 return slot==9 && g->group==CR_VIS_CARBON?-1:slot;
}

int feg_visual_target(FeGarage *g,int slot)
{
 if(!g||g->page!=FEG_VIS_MENU)return 0;
 for(int i=0;i<g->nvisual;i++)if(g->visual[i].id==slot && visual_enter_parts(g,g->visual[i])) {
  g->direct=1;return 1;
 }
 return 0;
}

static int decal_layout_page(FeGarage *g,int cursor)
{
 int zone=decal_group_zone(g->group);
 g->decal_stage=1;g->page=FEG_VIS_PARTS;g->selected=g->decal_zone_label;
 g->selected.id=CR_DECAL_LAYOUT_FIRST+zone;g->parent_label=g->decal_zone_label;
 visual_parts_build(g);g->cursor=cursor;
 if(g->cursor<0 || g->cursor>=g->noffers) {
  g->cursor=0;
  for(int i=0;i<g->noffers;i++)if(g->offers[i].installed){g->cursor=i;break;}
 }
 return g->noffers>0;
}

static void decal_slot_page(FeGarage *g,int cursor)
{
 g->decal_stage=0;g->page=FEG_VIS_MENU;g->selected=g->decal_zone_label;
 visual_menu_build(g);g->cursor=cursor>=0 && cursor<g->nvisual?cursor:0;
}

static int decal_texture_page(FeGarage *g,int cursor)
{
 g->decal_stage=2;g->page=FEG_VIS_PARTS;g->selected=g->decal_slot_label;
 g->parent_label=g->decal_zone_label;
 visual_parts_build(g);g->cursor=cursor;
 if(g->cursor<0 || g->cursor>=g->noffers) {
  g->cursor=0;
  for(int i=0;i<g->noffers;i++)if(g->offers[i].installed){g->cursor=i;break;}
 }
 return g->noffers>0;
}

static uint32_t notice_key(const char *text)
{
 return !strcmp(text,"Installed")?0xda15d7e5u:
  !strcmp(text,"Not enough cash")?0xd1ac60beu:0;
}
/* Accept on a locked part only sounds the refusal; the lock icon is there already (0x5664b1). */
int feg_locked(const FeGarage *g){return g && !strcmp(g->notice,"Part locked");}
/* 0x566dc5-0x566e8a asks before installing a stock part, too. */
static uint32_t part_question(const CrVisualOffer *offer)
{
 return offer->price>0?0x44b7167fu:ug_hash_upper("CUSTOMIZE_CONFIRM_APPLY_PART");
}
uint32_t feg_question(const FeGarage *g,int *notice)
{
 *notice=0;
 if(!g || !g->career)return 0;
 if(g->warning && g->warning!=(uint32_t)CR_WARN_CARBON_KIT){*notice=1;return g->warning;}
 uint32_t refusal=notice_key(g->notice);
 if(refusal){*notice=1;return refusal;}
 if(!g->confirm)return 0;
 return g->warning?g->warning:g->confirm;
}
void feg_seen(FeGarage *g){if(g){g->warning=0;g->notice[0]=0;}}
void feg_asked(FeGarage *g,int on){if(g)g->asked=on;}

/* Retail lists the kinds of part along the top and the parts at the side of one page (0x55e820, 0x566490).
 * Decals, spinners and rims keep their own pages. */
int feg_browser(const FeGarage *g)
{
 if(!g || !g->career || g->direct || g->slot_cursor<0 || g->slot_cursor>=g->nvisual)return 0;
 if(g->page==FEG_PARTS)return 1;
 return g->page==FEG_VIS_PARTS && g->selected.id!=31 && decal_group_zone(g->group)<0;
}
int feg_side_list(const FeGarage *g)
{
 return feg_browser(g) || (g && g->page==FEG_RIMS && g->exact_rims && g->rim_size_mode);
}
int feg_rating(const FeGarage *g,float *fitted,float *shown)
{
 if(!g || !g->career || !g->data || g->career->active>=g->career->nowned || g->career->active>=CR_MAX_OWNED)return 0;
 int rims=g->page==FEG_BRANDS || g->page==FEG_RIMS;
 if(g->group==CR_VIS_GAUGES || (!rims && g->page!=FEG_PARTS && !(g->page==FEG_VIS_PARTS && g->selected.id!=163)))return 0;
 *fitted=*shown=(float)cr_visual_points(g->career,g->data)/CR_STAR_POINTS;
 unsigned slot,car=g->career->active;uint32_t key;
 int exact=g->page==FEG_RIMS && g->exact_rims;
 if(exact && !g->rim_preview)return 1;
 int visual=feg_visual_preview(g,&slot,&key) && slot<CD_VISUAL_SLOTS;
 if(!visual && g->page!=FEG_PARTS && g->page!=FEG_RIMS)return 1;
 CareerState *with=malloc(sizeof *with);
 if(!with)return 1;
 *with=*g->career;
 if(visual)with->extra_visual[car][slot]=key;
 else {
  with->config[car]=exact?g->model.displayed:g->model.pending;
  if(exact)with->extra_visual[car][31]=0;
  if(g->page==FEG_PARTS && g->model.slot==N2_PART_HOOD)with->extra_visual[car][9]=0;
 }
 *shown=(float)cr_visual_points(with,g->data)/CR_STAR_POINTS;
 free(with);return 1;
}
/* Opens the row of the shop's menu: its parts, or the menu itself on a row that leads to further pages. */
static int browse_open(FeGarage *g,int row)
{
 int id=g->visual[row].id;
 g->page=FEG_VIS_MENU;g->cursor=row;g->confirm=0;
 if(id<CD_VISUAL_SLOTS ? id!=31 : id>=CR_VIS_LEGACY && id!=CR_VIS_LEGACY+GARAGE_RIM)feg_input(g,FES_IN_ACCEPT);
 return 1;
}
static int browse_step(FeGarage *g,int dir)
{
 int row=g->slot_cursor+dir;
 if(row<0 || row>=g->nvisual)return 0;
 if(g->page==FEG_VIS_PARTS){g->selected=g->parent_label;return browse_open(g,row);}
 g->confirm=0;g->step=dir;g->back_page=FEG_SLOTS;   /* the car gets its own parts back first */
 garage_finish(&g->model,0);return 0;
}

static int open_spinners(FeGarage *g);
static int visual_input(FeGarage *g,int in)
{
 int zone=decal_group_zone(g->group);
 if(in)g->notice[0]=0;
 if(in==FES_IN_BACK) {
  if(g->confirm){g->confirm=0;return 0;}
  if(zone>=0 && g->decal_stage==2) {
   decal_slot_page(g,g->decal_slot_cursor);return 1;
  }
  if(zone>=0 && !g->decal_stage && g->page==FEG_VIS_MENU) {
   if(!g->decal_layout_skipped) {
    decal_layout_page(g,g->decal_layout_cursor);return 1;
   }
  }
  if(zone>=0 && g->decal_stage==1) {
   g->decal_stage=0;
   if(!g->depth)return 2;
   FegVisualPage *parent=&g->trail[--g->depth];
   g->group=parent->group;g->cursor=parent->cursor;g->selected=parent->selected;
   g->page=FEG_VIS_MENU;visual_menu_build(g);return 1;
  }
  if(g->page==FEG_VIS_PARTS && g->direct)return 2;
  if(g->page==FEG_VIS_PARTS){g->page=FEG_VIS_MENU;g->cursor=g->slot_cursor;g->selected=g->parent_label;return 1;}
  if(!g->depth)return 2;
  FegVisualPage *parent=&g->trail[--g->depth];
  g->group=parent->group;g->cursor=parent->cursor;g->selected=parent->selected;
  visual_menu_build(g);return 1;
 }
 if(feg_browser(g) && (in==FES_IN_LEFT||in==FES_IN_RIGHT))return browse_step(g,in==FES_IN_LEFT?-1:1);
 int count=g->page==FEG_VIS_MENU?g->nvisual:g->noffers;
 if(in==FES_IN_LEFT||in==FES_IN_RIGHT||in==5||in==6) {
  int next=g->cursor+(in==FES_IN_LEFT||in==5?-1:1);
  if(next>=0&&next<count)g->cursor=next;
  g->confirm=0;return 0;
 }
 if(in!=FES_IN_ACCEPT||!count)return 0;
 if(g->page==FEG_VIS_PARTS) {
  const CrVisualOffer *offer=&g->offers[g->cursor];
  if(offer->installed){
   if(zone>=0 && g->decal_stage==1) {
    g->decal_layout_cursor=g->cursor;decal_slot_page(g,0);return 1;
   }
   snprintf(g->notice,sizeof g->notice,"Installed");return 0;
  }
  if(!offer->open){snprintf(g->notice,sizeof g->notice,"Part locked");return 0;}
  if(offer->price>0 && offer->price>g->career->bank){snprintf(g->notice,sizeof g->notice,"Not enough cash");return 0;}
  uint32_t key=offer->part?offer->part->key:0;
  if(!g->confirm){
   g->confirm=part_question(offer);
   /* Carbon Hoods already showed the notice when this list opened. */
   if(g->group!=CR_VIS_CARBON || g->selected.id!=9)
    g->warning=cr_visual_warning(g->career,g->data,(unsigned)g->selected.id,key);
   return 0;
  }
  int rc=g->buy(g->buy_user,g->group,(unsigned)g->selected.id,key);
  if(rc==CR_PERF_OK && zone>=0 && g->decal_stage==1) {
   g->confirm=0;g->decal_layout_cursor=g->cursor;decal_slot_page(g,0);return 1;
  }
  if(rc==CR_PERF_OK && zone>=0 && g->decal_stage==2) {
   g->confirm=0;
   decal_slot_page(g,g->decal_slot_cursor);return 1;
  }
  if(rc==CR_PERF_OK && g->selected.id==34)
   g->current.car.parts[N2_PART_AUDIO]=cr_car_config(g->career)->car.parts[N2_PART_AUDIO];
  g->confirm=0;visual_parts_build(g);
  for(int i=0;i<g->noffers;i++)if(g->offers[i].installed){g->cursor=i;break;}
  if(rc!=CR_PERF_OK)snprintf(g->notice,sizeof g->notice,"%s",
    rc==CR_PERF_E_LOCKED?"Part locked":rc==CR_PERF_E_FUNDS?"Not enough cash":"Purchase could not be saved");
  return 0;
 }
 CrVisualMenu row=g->visual[g->cursor];
 if(g->group==CR_VIS_SPECIALTY && row.id==31 && career_outer(g))return open_spinners(g);
 if(zone>=0 && g->page==FEG_VIS_MENU) {
  g->decal_slot_cursor=g->cursor;g->decal_slot=row.id;g->decal_slot_label=row;
  if(decal_texture_page(g,-1))return 1;
  decal_slot_page(g,g->decal_slot_cursor);return 0;
 }
 if(row.id>=CR_VIS_LEGACY) {
  /* Geometry and rim selection retain the garage's preview/acknowledgement path. */
  g->slots[g->cursor]=row.id-CR_VIS_LEGACY;
  g->page=FEG_SLOTS;
  int result=feg_input(g,in);
  if(!result)g->page=FEG_VIS_MENU;
  return result;
 }
 if(row.id>=CD_VISUAL_SLOTS) {
  if((unsigned)g->depth>=sizeof g->trail/sizeof g->trail[0])return 0;
  if(!feg_busy(g))clear_career_rims(g);
  g->trail[g->depth++]=(FegVisualPage){g->selected,g->group,g->cursor};
  g->selected=row;g->group=row.id;g->cursor=0;
  if(decal_group_zone(g->group)>=0) {
   g->decal_zone_label=row;g->decal_layout_cursor=0;g->decal_layout_skipped=0;
   if(decal_layout_page(g,-1)) {
    if(g->noffers==1) {
     g->decal_layout_skipped=1;decal_slot_page(g,0);
    }
    return 1;
   }
   FegVisualPage *parent=&g->trail[--g->depth];
   g->group=parent->group;g->cursor=parent->cursor;g->selected=parent->selected;
   g->decal_stage=0;g->page=FEG_VIS_MENU;visual_menu_build(g);return 0;
  }
  visual_menu_build(g);return 1;
 }
 return visual_enter_parts(g,row);
}

int feg_use_catalog(FeGarage *g,const GarageCatalog *cat,const GarageConfig *c) {
 if(!g||!cat||!c||!memchr(cat->car,0,sizeof cat->car)||!cat->car[0]||!garage_config_valid(c)||g->model.editing||g->model.inflight)return 0;
 for(int slot=0;slot<GARAGE_SLOTS;slot++) {
  const N2PartMenu *m=&cat->menu[slot];if(m->count<0||m->count>256)return 0;
  for(int i=0;i<m->count;i++)if(!memchr(m->options[i].label,0,sizeof m->options[i].label)||m->options[i].value<0||m->options[i].value>(slot==GARAGE_KIT?99:5999))return 0;
 }
 g->catalog=*cat;g->current=*c;snprintf(g->car,sizeof g->car,"%s",cat->car);snprintf(g->loaded_car,sizeof g->loaded_car,"%s",cat->car);
 model_reset(g,c);g->page=FEG_HUB;g->cursor=0;slots_build(g);return 1;
}
static int garage_suv(const char *car) {
 return !strcmp(car,"HUMMER")||!strcmp(car,"ESCALADE")||!strcmp(car,"NAVIGATOR");
}
int feg_use_rims(FeGarage *g,const GarageRims *rims) {
 if(!g||!rims||rims->count<0||rims->count>GARAGE_MAX_RIMS||g->model.editing||g->model.inflight)return 0;
 int brands[32],n=0;
 for(int i=0;i<rims->count;i++) {
  GarageConfig c={0};memcpy(c.rim_brand,rims->options[i].brand,24);c.rim_style=rims->options[i].style;
  if(!c.rim_brand[0]||!garage_config_valid(&c))return 0;
  int cmp=i?strcmp(rims->options[i-1].brand,c.rim_brand):-1;
  if(cmp>0||(i&&cmp==0&&rims->options[i-1].style>=c.rim_style))return 0;
  if(cmp<0){if(n==32)return 0;brands[n++]=i;}
 }
 g->rims=*rims;memcpy(g->brands,brands,(size_t)n*sizeof *brands);g->nbrands=n;g->exact_rims=0;g->rims_ready=1;slots_build(g);return 1;
}
int feg_current(FeGarage *g,const char *car,const GarageConfig *c) {
 if(!g||!car||strlen(car)>=sizeof g->car||!garage_config_valid(c)||g->model.editing||g->model.inflight)return 0;
 if(strcmp(g->car,car)){clear_career_rims(g);g->last_brand=NULL;g->last_rim[0]=g->last_rim[1]=0;}
 snprintf(g->car,sizeof g->car,"%s",car);g->current=*c;return 1;
}
int feg_page(const FeGarage *g){return g?g->page:0;}
static int brand_end(const FeGarage *g){return g->brand+1<g->nbrands?g->brands[g->brand+1]:g->rims.count;}
/* One cursor addresses the row used by preview, checkout and the applied
 * config. Keep a second index of adjacent display names for the style strip. */
static int rim_installed(const FeGarage *g,const GarageRimOption *r) {
 CrVisualOffer offer;
 return wheel_offer(g,r->rim_id,&offer) && offer.installed;
}
static int career_rims(FeGarage *g) {
 if(feg_busy(g))return 0;
 CrRimBrands b={0};
 if(g->group==CR_VIS_SPECIALTY) {
  if(!cr_spinner_catalogue(g->career,g->data,&g->rims,&b))return 0;
 } else if(!cr_rim_catalogue(g->career,g->data,&g->rims,&b))return 0;
 g->rim_brands=b;
 g->nbrands=b.count;
 memcpy(g->brands,b.start,(size_t)b.count*sizeof g->brands[0]);
 g->exact_rims=1;
 g->rims_ready=0;
 return 1;
}
static int rim_style(const FeGarage *g) {
 int i=0;
 while(i+1<g->rim_styles && g->cursor>=g->rim_start[i+1])i++;
 return i;
}
static int rim_first(const FeGarage *g,int style) {
 int first=g->rim_start[style];
 for(int i=first;i<g->rim_start[style+1];i++)
  if(rim_installed(g,&g->rims.options[g->brands[g->brand]+i]))return i;
 return first;
}
static int rim_open_brand(FeGarage *g) {
 int first=g->brands[g->brand],n=brand_end(g)-first;
 int installed=-1,cached=-1;
 const char *last=NULL;
 g->rim_styles=0;g->rim_preview=0;
 for(int i=0;i<n;i++) {
  const GarageRimOption *r=&g->rims.options[first+i];
  CrVisualOffer offer;
  if(!wheel_offer(g,r->rim_id,&offer))return 0;
  const char *name=offer.part?offer.part->name:"";
  if(!last || strcasecmp(last,name))g->rim_start[g->rim_styles++]=i;
  last=name;
  if(offer.installed)installed=i;
  if(r->rim_id && r->rim_id==g->last_rim[spinner_page(g)])cached=g->rim_start[g->rim_styles-1];
 }
 if(!g->rim_styles)return 0;
 g->rim_start[g->rim_styles]=n;
 g->cursor=installed>=0?installed:cached>=0?cached:0;
 if(!spinner_page(g))g->last_brand=g->rim_brands.name[g->brand];
 g->last_rim[spinner_page(g)]=g->rims.options[first+g->cursor].rim_id;
 g->rim_size_mode=0;
 return 1;
}
static int open_spinners(FeGarage *g) {
 if(g->locked[g->cursor] || !career_rims(g)) {
  snprintf(g->notice,sizeof g->notice,"Part locked");return 0;
 }
 g->brand=0;
 int row=g->cursor;
 if(!rim_open_brand(g) || !garage_begin_rims(&g->model,&g->rims)) {
  clear_career_rims(g);g->cursor=row;return 0;
 }
 g->slot_cursor=row;g->page=FEG_RIMS;
 garage_select_rim(&g->model,g->cursor);
 return 1;
}
static int rim_move(const FeGarage *g,int in) {
 int style=rim_style(g);
 if(g->rim_size_mode) {
  if(in==5 && g->cursor>g->rim_start[style])return g->cursor-1;
  if(in==6 && g->cursor+1<g->rim_start[style+1])return g->cursor+1;
 } else {
  if(in==FES_IN_LEFT && style>0)return rim_first(g,style-1);
  if(in==FES_IN_RIGHT && style+1<g->rim_styles)return rim_first(g,style+1);
 }
 return g->cursor;
}
static int list_count(FeGarage *g){
 if(g->page==FEG_VIS_MENU)return g->nvisual;
 if(g->page==FEG_VIS_PARTS)return g->noffers;
 if(g->page==FEG_EMPTY)return 1;
 if(g->page==FEG_HUB)return 4;
 if(g->page==FEG_SLOTS)return g->nslots;
 if(g->page==FEG_BRANDS)return g->nbrands;
 if(g->page==FEG_RIMS)return brand_end(g)-g->brands[g->brand];
 return g->catalog.menu[g->model.slot].count;
}
static const char *const slot_keys[GARAGE_SLOTS]={
 "VISUAL_PART_FRONT_BUMPER","VISUAL_PART_REAR_BUMPER","VISUAL_PART_SIDE_SKIRT","VISUAL_PART_HOOD",
 "VISUAL_PART_HEAD_LIGHT","VISUAL_PART_TAIL_LIGHT","PERF_CATEGORY_ENGINE","UI_ICE_TRUNK_AUDIO",
 "VISUAL_PART_SPOILER","VISUAL_PART_MUFFLER_TIP","VISUAL_PART_ROOF_SCOOP","VISUAL_PART_BODY_KIT"};
int feg_open(FeGarage *g,GvScreen *s,UgAssets *a) {
 if(!s||!a)return 0;
 if(!g||!g->car[0]){snprintf(s->status,sizeof s->status,"Current car is unavailable");return 0;}
 if(strcmp(g->loaded_car,g->car) && !(g->career && g->shop_type==CD_SHOP_PAINT)) {
  if(!n2_mod_garage_catalog(g->root,g->car,&g->catalog)){snprintf(s->status,sizeof s->status,"Car part catalogue is unavailable");return 0;}
  snprintf(g->loaded_car,sizeof g->loaded_car,"%s",g->car);if(!g->career){g->page=FEG_HUB;g->cursor=0;}
 }
 if(!g->model.editing&&!g->model.inflight)model_reset(g,&g->current);
 int suv=garage_suv(g->car);
 int use_geometry=!g->career || (g->group==CR_VIS_BODY && !career_outer(g));
 if(use_geometry && (!g->rims_ready || g->rims_suv!=suv) && !g->model.editing && !g->model.inflight) {
  GarageRims *r=calloc(1,sizeof *r);
  int ok=r&&n2_mod_rim_catalog(g->root,r);
  if(ok){n2_mod_rims_for(r,suv);ok=feg_use_rims(g,r);if(ok)g->rims_suv=suv;}
  free(r);
  if(!ok){snprintf(s->status,sizeof s->status,"Rim catalogue is unavailable");return 0;}
 }
 slots_build(g);
 if(g->shop_type>=0 && (g->page==FEG_HUB||g->page==FEG_EMPTY))g->page=g->nslots?FEG_SLOTS:FEG_EMPTY;
 if(g->page==FEG_VIS_MENU)visual_menu_build(g);
 int spinner=(g->page==FEG_VIS_PARTS && g->selected.id==31) ||
             (g->page==FEG_RIMS && spinner_page(g));
 const char *pkg=spinner?"UI_ChooseSpinner.fng":g->page==FEG_EMPTY?(g->shop_type==1?"UI_ChoosePaintCategory.fng":"UI_ChoosePerformanceCategory.fng"):(g->page==FEG_PARTS||g->page==FEG_VIS_PARTS)?"UI_GenericParts_Browser.fng":g->page==FEG_BRANDS?"UI_ChooseRimBrand.fng":g->page==FEG_RIMS?"UI_Rims_Browser.fng":g->page==FEG_VIS_MENU && g->group==CR_VIS_SPECIALTY?"UI_ICEMAIN.fng":
  g->page==FEG_VIS_MENU && g->group==CR_VIS_NEON?"UI_CustomNeonMain.fng":
  g->page==FEG_VIS_MENU && g->group==CR_VIS_DECALS?"UI_DecalMain.fng":
  "UI_ChooseCustomizeCategory.fng";
 if(!gv_screen_load(s,a,pkg))return 0;
 g->lock_shown=-1;g->rim_panel=0;
 /* [data] This root group contains placeholder player/bank values. No bank is supplied here. */
 for(int i=0;i<s->scene.n;i++) {
  const UgFngObject *o=s->scene.nodes[i].obj;
  if((!g->career&&!o->parent_guid&&o->type==UG_OBJ_GROUP&&o->name_hash==0x02ddf58cu)||o->guid==0xe50fe||(g->page==FEG_EMPTY&&(o->guid==0xe57d5||o->guid==0xe4f90))||(g->page==FEG_RIMS && !g->exact_rims && o->guid==0xe26b6))s->scene.nodes[i].app_hidden=1;
 }

 /* The side list of the parts page belongs to the browser alone; undimming after a dialog would show it. */
 static const uint32_t slider[]={0x640f0f22u,0x640f0f23u,0x38e39ad7u,0xd82b4a08u,0xf31e8ed3u,0x4a1316e9u,0x884fba76u};
 if((g->page==FEG_PARTS || (g->page==FEG_VIS_PARTS && !spinner)) && !feg_browser(g))
  for(unsigned i=0;i<sizeof slider/sizeof slider[0];i++) {
   int at=ug_scene_find_name(&s->scene,slider[i]);
   if(at>=0)s->scene.nodes[at].app_hidden=1;
  }
 gc_init(&g->carousel,GC_RAIL_PAUSE);
 if(!((g->page==FEG_PARTS||(g->page==FEG_VIS_PARTS&&!spinner))?gv_carousel_bind_parts(&g->view,s,&g->carousel):gv_carousel_bind(&g->view,s,&g->carousel)))return 0;
 if(feg_browser(g))gv_side_list_show(s);
 g->status[0]=0;return 1;
}
/* Bumpers and skirts do not go on over a wide body. */
static int wide_blocks(const FeGarage *g) {
 int slot=g->model.slot;
 return g->career && g->page==FEG_PARTS && (slot==N2_PART_FRONT || slot==N2_PART_REAR || slot==N2_PART_SKIRT) &&
  g->career->extra_visual[g->career->active][CD_VISUAL_WIDEBODY];
}
/* Career body shop entry under the cursor of a part or rim list; 0 elsewhere. */
static int body_offer(const FeGarage *g,int at,CrVisualOffer *offer) {
 if(!g->career || (g->page!=FEG_PARTS && g->page!=FEG_RIMS))return 0;
 if(g->page==FEG_RIMS) {
  if(at<0 || g->brand<0 || g->brand>=g->nbrands || at>=brand_end(g)-g->brands[g->brand])return 0;
  const GarageRimOption *rim=&g->rims.options[g->brands[g->brand]+at];
  if(g->exact_rims)return wheel_offer(g,rim->rim_id,offer);
  else cr_body_offer(g->career,g->data,GARAGE_RIM,rim->style,rim->brand,offer);
 } else cr_body_offer(g->career,g->data,g->model.slot,g->catalog.menu[g->model.slot].options[at].value,NULL,offer);
 return 1;
}
/* Retail walks the parts table: stock first, then table order, which groups the levels. */
static void career_order(FeGarage *g,int slot) {
 if(!g->career || slot<0 || slot>=N2_PART_COUNT)return;
 N2PartMenu *m=&g->catalog.menu[slot];
 int order[256],n=0;
 for(int i=0;i<m->count;i++) {
  N2PartOption option=m->options[i];
  CrVisualOffer offer;
  /* A zero choice follows a kit preset. Keep explicit KIT00 for Stock instead. */
  if(slot<=N2_PART_HOOD && i==0 && !option.value && m->count>1 && m->options[1].value==1)continue;
  if(option.value==1 && n && m->options[0].value==0)continue; /* KIT00 repeats the stock entry */
  cr_body_offer(g->career,g->data,slot,option.value,NULL,&offer);
  /* The ordinary hood browser skips the split designs sold at Specialties (0x544a62). */
  if(slot==N2_PART_HOOD && offer.part && offer.part->variant==5)continue;
  int key=offer.part?offer.part->order:option.value<2?-1:INT_MAX, j=n++;
  for(;j && order[j-1]>key;j--){order[j]=order[j-1];m->options[j]=m->options[j-1];}
  order[j]=key;m->options[j]=option;
 }
 m->count=n;g->career_order=1;
}
int feg_input(FeGarage *g,int in) {
 if(!g||g->model.action>GAR_PREVIEW||(g->model.inflight&&g->model.flight.action>GAR_PREVIEW))return 0;
 if(in&&!g->recovery)g->notice[0]=0;
 if(in)g->warning=0;
 if(g->page==FEG_VIS_MENU||g->page==FEG_VIS_PARTS)return visual_input(g,in);
 if(in==FES_IN_BACK) {
  if(g->exact_rims && g->page==FEG_RIMS && g->rim_size_mode && !g->confirm){
   gv_nav_notify(GV_NAV_BACK);
   g->cursor=rim_first(g,rim_style(g));
   g->rim_size_mode=0;
   garage_select_rim(&g->model,g->brands[g->brand]+g->cursor);
   return 0;
  }
  if(g->page==FEG_HUB||g->page==FEG_EMPTY||(g->shop_type>=0&&g->page==FEG_SLOTS))return 2;
  if(g->page==FEG_SLOTS){g->page=FEG_HUB;g->cursor=0;return 1;}
  if(g->confirm){g->confirm=0;return 0;}
  g->back_page=g->page==FEG_RIMS && !spinner_page(g)?FEG_BRANDS:FEG_SLOTS;
  garage_finish(&g->model,0);return 0;
 }
 int n=list_count(g);
 if(feg_browser(g) && (in==FES_IN_LEFT||in==FES_IN_RIGHT))return browse_step(g,in==FES_IN_LEFT?-1:1);
 if(in==FES_IN_LEFT||in==FES_IN_RIGHT||in==5||in==6) {
  int next=g->exact_rims && g->page==FEG_RIMS?rim_move(g,in):g->cursor+(in==FES_IN_LEFT||in==5?-1:1);
  if(g->exact_rims && g->page==FEG_RIMS && next==g->cursor)return 0;
  if(next<0||next>=n||g->page==FEG_HUB)return 0;
  g->confirm=0;
  g->cursor=next;if(g->page==FEG_PARTS)garage_select(&g->model,next);
  if(g->page==FEG_RIMS) {
   int at=g->brands[g->brand]+next;
   if(g->exact_rims) {
    g->last_rim[spinner_page(g)]=g->rims.options[at].rim_id;
    if(g->rim_size_mode)gv_nav_notify(in==5?GV_NAV_UP:GV_NAV_DOWN);
   }
   garage_select_rim(&g->model,at);
  }
  return 0;
 }
 if(in!=FES_IN_ACCEPT||g->page==FEG_EMPTY)return 0;
 if(g->page==FEG_HUB){if(!g->nslots)return 0;g->page=FEG_SLOTS;g->cursor=0;return 1;}
 if(g->page==FEG_SLOTS){
  if(g->cursor<0||g->cursor>=(g->career?g->nvisual:g->nslots))return 0;
  if(g->slots[g->cursor]==GARAGE_RIM) {
   if(g->career && career_outer(g) && !career_rims(g))return 0;
   if(!garage_begin_rims(&g->model,&g->rims))return 0;
   g->slot_cursor=g->cursor;g->page=FEG_BRANDS;g->cursor=0;
   for(int b=0;b<g->nbrands;b++) {
    int end=b+1<g->nbrands?g->brands[b+1]:g->rims.count;
    if(g->exact_rims && g->last_brand && !strcmp(g->last_brand,g->rim_brands.name[b]) && end>g->brands[b]) {
     g->cursor=b;break;
    }
    for(int i=g->brands[b];i<end;i++)
     if(g->exact_rims?rim_installed(g,&g->rims.options[i]):!strcmp(g->rims.options[i].brand,g->current.rim_brand))g->cursor=b;
   }
   return 1;
  }
  career_order(g,g->slots[g->cursor]);
  if(!garage_begin(&g->model,g->slots[g->cursor]))return 0;
  g->slot_cursor=g->cursor;g->page=FEG_PARTS;g->cursor=0;
  int value=g->model.slot==GARAGE_KIT?g->model.applied.car.body_kit:g->model.applied.car.parts[g->model.slot];
  int hood=g->career && g->model.slot==N2_PART_HOOD;
  if(hood)g->warning=cr_hood_warning(g->career,g->data,0);
  int preset=g->career && g->model.slot<=N2_PART_HOOD;
  if(preset)value=cr_body_model_value(g->career,g->data,g->model.slot);
  const N2PartMenu *m=&g->catalog.menu[g->model.slot];for(int i=0;i<m->count;i++)if(m->options[i].value==value)g->cursor=i;
  if((hood && cr_visual_preview_part(g->career,g->data,9,CD_VISUAL_SLOTS,0)) ||
     (preset && value>1 && m->options[g->cursor].value!=value))
   garage_select(&g->model,g->cursor);
  return 1;
 }
 if(g->page==FEG_BRANDS) {
  if(g->cursor<0||g->cursor>=g->nbrands)return 0;
  if(g->brands[g->cursor]>=(g->cursor+1<g->nbrands?g->brands[g->cursor+1]:g->rims.count))return 0;
  g->brand=g->cursor;
  if(g->exact_rims) {
   if(!rim_open_brand(g))return 0;
  } else {
   g->cursor=0;
   for(int i=g->brands[g->brand];i<brand_end(g);i++)
    if(!strcmp(g->rims.options[i].brand,g->current.rim_brand) && g->rims.options[i].style==g->current.rim_style)g->cursor=i-g->brands[g->brand];
  }
  g->page=FEG_RIMS;
  garage_select_rim(&g->model,g->brands[g->brand]+g->cursor);return 1;
 }
 if(g->exact_rims && g->page==FEG_RIMS && !g->rim_size_mode) {
  gv_nav_notify(GV_NAV_ACCEPT);g->rim_size_mode=1;return 0;
 }
 CrVisualOffer offer={0};
 if(body_offer(g,g->cursor,&offer) && !offer.installed) {
  if(!offer.open){snprintf(g->notice,sizeof g->notice,"Part locked");return 0;}
  if(offer.price>g->career->bank){snprintf(g->notice,sizeof g->notice,"Not enough cash");return 0;}
  if(!g->confirm) {
   if(wide_blocks(g)) {   /* 0x566b70 */
    g->warning=0x2efadf61u;return 0;
   }
   g->confirm=part_question(&offer);return 0;
  }
 }
 if(g->career && offer.installed){snprintf(g->notice,sizeof g->notice,"Installed");return 0;}
 /* A rejected preview restored the previous configuration. Retry the confirmed row. */
 if(g->career && g->page==FEG_PARTS && !garage_select(&g->model,g->cursor))return 0;
 if(g->career && g->page==FEG_RIMS && !garage_select_rim(&g->model,g->brands[g->brand]+g->cursor))return 0;
 g->confirm=0;
 garage_finish(&g->model,1);return 0;
}
int feg_advance(FeGarage *g,float seconds) {
 if(!g)return 0;
 garage_update(&g->model,seconds);
 if(g->model.event){
  int event=g->model.event,step=g->step,browser=feg_browser(g);
  g->current=g->model.applied;g->model.event=0;g->step=0;
  if(!g->recovery && event==GAR_KEEP && g->page==FEG_RIMS && g->exact_rims) {
   g->rim_size_mode=0;g->notice[0]=0;
   if(garage_begin_rims(&g->model,&g->rims))return 1;
  }
  if(!g->recovery&&event==GAR_RESTORE&&g->back_page==FEG_BRANDS){g->page=FEG_BRANDS;g->cursor=g->brand;garage_begin_rims(&g->model,&g->rims);}
  else {
   if(spinner_page(g))clear_career_rims(g);
   g->page=g->career?FEG_VIS_MENU:FEG_SLOTS;g->cursor=g->slot_cursor;
  }
  if(event==GAR_KEEP)g->notice[0]=0;
  if(!g->recovery && browser && (step || event==GAR_KEEP)) {   /* the next kind, or the same list after a purchase */
   g->recovery=0;return browse_open(g,g->slot_cursor+step);
  }
  g->recovery=0;return 1;
 }
 return 0;
}
static const char *visual_label(UgAssets const *assets,const CrVisualMenu *row)
{
 return row->label?gv_text(assets,row->label,row->fallback):row->fallback;
}

static void visual_text(GvScreen *s,uint32_t key,const char *label)
{
 int at=ug_scene_find_name(&s->scene,key);
 if(at>=0) {
  s->scene.nodes[at].text_override=label;
  s->scene.nodes[at].app_hidden=!label;
 }
}

/* U2_OL_LockIcon over the focused entry, through its own SHOW and HIDE scripts (0x51df00). */
static void lock_sync(FeGarage *g,UgScene *scene,int locked)
{
 if(g->lock_shown==locked)return;
 g->lock_shown=locked;
 for(int i=0;i<scene->n;i++)
  if(scene->nodes[i].obj->name_hash==0xa2f11b13u) {
   scene->nodes[i].app_hidden=!locked;
   ug_scene_start_script(scene,i,locked?0x001ca7c0u:0x0016a259u);
  }
}

/* Cash panel and the invoice total of the parts browser. */
static void visual_invoice(FeGarage *g,GvScreen *s,const CrVisualOffer *offer)
{
 snprintf(g->cash,sizeof g->cash,"$%lld",(long long)g->career->bank);
 if(offer)snprintf(g->price,sizeof g->price,"$%d",offer->installed?0:offer->price);
 visual_text(s,0xeb406fecu,NULL);
 visual_text(s,0xeb3a688au,g->cash);
 visual_text(s,0x2f5e7da3u,offer?g->price:NULL);
 visual_text(s,0x1c663aa6u,offer?gv_text(s->assets,ug_hash_upper("LABEL_TOTAL_COST"),"Total Cost:"):NULL);
 if(!offer)return;
 for(int i=0;i<s->scene.n;i++) {
  if(s->scene.nodes[i].obj->name_hash!=0x2f5e7da3u)continue;
  for(int p=s->scene.nodes[i].parent;p>=0;p=s->scene.nodes[p].parent) {
   float alpha=s->scene.nodes[p].obj->color.a;
   s->scene.nodes[p].app_hidden=0;
   ug_scene_app_write(&s->scene,p,UG_P_COLOR+3,1,&alpha);
  }
  break;
 }
}

/* Keep stored notices stable for logic; resolve captions at presentation. */
static const char *garage_notice(const FeGarage *g,const GvScreen *s)
{
 if(strcmp(s->assets->language,"English")) {
  if(!strcmp(g->notice,"Installed"))return gv_text(s->assets,0xed56be1fu,g->notice);
  if(!strcmp(g->notice,"Part locked"))return gv_text(s->assets,0xc9f7f7e5u,g->notice);
  if(!strcmp(g->notice,"Not enough cash"))return gv_text(s->assets,0xd1ac60beu,g->notice);
 }
 return g->notice;
}

/* Heading of the browser while a part is chosen. */
static const char *visual_heading(const FeGarage *g,const GvScreen *s,const CrVisualOffer *offer,const char *heading)
{
 if(g->notice[0] && !(g->career && (notice_key(g->notice) || feg_locked(g))))return garage_notice(g,s);
 int notice;
 if(g->asked)return heading;
 if(feg_question(g,&notice) && g->warning)return gv_text(s->assets,g->warning,"This changes other parts");
 if(g->confirm)return gv_text(s->assets,g->confirm,offer && offer->price>0?"Confirm purchase":"Apply this part?");
 return heading;   /* the lock icon and the box say the rest */
}

static const char *shop_heading(const FeGarage *g,const GvScreen *s,const CrVisualMenu *parent)
{
 return parent?visual_label(s->assets,parent):
   g->group==CR_VIS_BODY?gv_text(s->assets,0x0b9253e9u,"Body Shop"):
   g->group==CR_VIS_SPECIALTY?gv_text(s->assets,0xa4e5ee6cu,"Car Specialties Shop"):
   g->group==CR_VIS_DECALS?gv_text(s->assets,ug_hash_upper("DECAL_SHOP_TITLE"),"Decal Shop"):gv_text(s->assets,0x6a4c46a6u,"Paint");
}


static int browser_sync(FeGarage *g,GvScreen *s,float ms)
{
 int n=list_count(g),row=g->slot_cursor,capacity=g->view.nslots;
 int first=row>4?row-4:0;
 if(first+capacity>g->nvisual)first=g->nvisual>capacity?g->nvisual-capacity:0;
 int visible=g->nvisual-first<capacity?g->nvisual-first:capacity;
 for(int i=0;i<visible;i++) {
  const CrVisualMenu *kind=&g->visual[first+i];
  const char *label=visual_label(s->assets,kind);
  if(g->group==CR_VIS_COMPONENTS) {
   snprintf(g->labels[i],sizeof g->labels[i],"%s %d",label,first+i+1);
   label=g->labels[i];
  }
  g->entry[i]=(GvEntry){gv_texture(s->assets,kind->icon?kind->icon:g->parent_label.icon),label};
 }
 for(int i=visible;i<capacity;i++)s->scene.nodes[g->view.slot[i]].app_hidden=1;
 gc_set_entries(&g->carousel,visible,NULL);
 gc_snap_to(&g->carousel,row-first);
 gc_update(&g->carousel,ms/1000);

 CrVisualOffer offer={0};
 const char *name=NULL;
 int have=n>0;
 if(g->page==FEG_VIS_PARTS) {
  if(have)offer=g->offers[g->cursor];
 } else if(have) {
  body_offer(g,g->cursor,&offer);
  const N2PartOption *option=&g->catalog.menu[g->model.slot].options[g->cursor];
  if(!offer.part && option->value>=2)name=option->label;
 }
 if(!name)name=offer.part?offer.part->name:
  gv_text(s->assets,ug_hash_upper(g->page==FEG_VIS_PARTS && g->selected.id==153?"WINDOW_TINT_STOCK":
                                  g->page==FEG_VIS_PARTS && g->selected.id==163?"CUSTOM_HUD_STOCK":"STOCK"),"Stock");
 int failed=g->recovery || !strcmp(g->notice,"Save Failed") || !strcmp(g->notice,"Purchase could not be saved");
 const char *title=failed?gv_text(s->assets,0xa959b6beu,"Save Failed"):
  g->page==FEG_PARTS && g->model.status[0] && !wide_blocks(g)?g->model.status:
  shop_heading(g,s,!g->depth?NULL:g->page==FEG_VIS_PARTS?&g->parent_label:&g->selected);
 gv_carousel_apply(&g->view,&g->carousel,g->entry,visible,title,0,0);
 visual_invoice(g,s,NULL);
 snprintf(g->price,sizeof g->price,"$%d",offer.installed?0:offer.price);
 visual_text(s,0xd28b9316u,have?name:NULL);
 visual_text(s,0x0380b632u,have?g->price:NULL);
 gv_side_list(s,g->cursor,n);
 lock_sync(g,&s->scene,have && !offer.open && !offer.installed);
 return 1;
}

static int visual_sync(FeGarage *g,GvScreen *s,float ms)
{
 int parts=g->page==FEG_VIS_PARTS;
 int n=list_count(g);
 int first=g->cursor>4?g->cursor-4:0;
 int capacity=g->view.nslots;
 if(first+capacity>n)first=n>capacity?n-capacity:0;
 int visible=n-first;
 if(visible>capacity)visible=capacity;
 for(int i=0;i<visible;i++) {
  int at=first+i;
  const CrVisualMenu *row=parts?&g->selected:&g->visual[at];
  const CrVisualOffer *offer=parts?&g->offers[at]:NULL;
  const char *label=visual_label(s->assets,row);
  uint32_t icon=row->icon?row->icon:g->parent_label.icon;
  if(offer) {
   int decal=g->selected.id>=97 && g->selected.id<=152;
   const char *stock=decal?"NO_DECAL":g->selected.id==153?"WINDOW_TINT_STOCK":
                     g->selected.id==163?"CUSTOM_HUD_STOCK":"STOCK";
   label=offer->part?offer->part->name:gv_text(s->assets,ug_hash_upper(stock),decal?"No Decal":"Stock");
   if(offer->part && offer->part->texture && gv_texture(s->assets,offer->part->texture))
    icon=offer->part->texture;
  } else if(g->group==CR_VIS_COMPONENTS) {
   snprintf(g->labels[i],sizeof g->labels[i],"%s %d",label,at+1);
   label=g->labels[i];
  }
  g->entry[i]=(GvEntry){gv_texture(s->assets,icon),label};
 }
 for(int i=visible;i<g->view.nslots;i++)s->scene.nodes[g->view.slot[i]].app_hidden=1;
 gc_set_entries(&g->carousel,visible,NULL);
 gc_snap_to(&g->carousel,g->cursor-first);
 gc_update(&g->carousel,ms/1000);
 const char *heading=shop_heading(g,s,g->depth||parts?&g->selected:NULL);
 const CrVisualOffer *offer=parts&&n?&g->offers[g->cursor]:NULL;
 heading=visual_heading(g,s,offer,heading);
 lock_sync(g,&s->scene,offer?!offer->open && !offer->installed:!parts && n && g->locked[g->cursor]);
 gv_carousel_apply(&g->view,&g->carousel,g->entry,visible,heading,0,0);
 visual_invoice(g,s,offer);
 if(offer) {
  visual_text(s,0xd28b9316u,NULL);
  visual_text(s,0x0380b632u,g->selected.id==31?g->price:NULL);
 }
 return 1;
}

/* The size panel has a list price of its own. The confirmation still uses
 * the actual amount due, including a free refit (0x5469ad, 0x567d50). */
static void rim_panel(FeGarage *g,GvScreen *s,const CrVisualOffer *offer) {
 int style=rim_style(g),first=g->rim_start[style],end=g->rim_start[style+1];
 if(g->rim_panel!=g->rim_size_mode) {
  g->rim_panel=g->rim_size_mode;
  if(s->handler>=0)
   ug_scene_start_script(&s->scene,s->handler,ug_hash_upper(g->rim_size_mode?"ASSLESS":"ASS"));
 }
 const CdVisualPart *p=offer->part;
 if(p)snprintf(g->rim_label,sizeof g->rim_label,"%s %u\"",p->name,(unsigned)p->inner_radius);
 else snprintf(g->rim_label,sizeof g->rim_label,"%s",gv_text(s->assets,ug_hash_upper("STOCK"),"Stock"));
 snprintf(g->rim_price,sizeof g->rim_price,"%d",cr_rim_price(g->data,p));
 visual_text(s,0xd28b9316u,g->rim_label);
 visual_text(s,0x0380b632u,g->rim_price);
 gv_side_list(s,g->cursor-first,end-first);
 const uint32_t arrows[]={0x640f0f22u,0x640f0f23u,0x444969fdu,0x444969feu};
 int show[]={g->rim_size_mode && g->cursor>first,
             g->rim_size_mode && g->cursor+1<end,
             !g->rim_size_mode && style>0,
             !g->rim_size_mode && style+1<g->rim_styles};
 for(int i=0;i<4;i++) {
  int node=ug_scene_find_name(&s->scene,arrows[i]);
  if(node>=0)s->scene.nodes[node].app_hidden=!show[i];
 }
}

int feg_sync(FeGarage *g,GvScreen *s,float ms) {
 if(!g||!s->loaded)return 0;
 if(feg_browser(g))return browser_sync(g,s,ms);
 if(g->page==FEG_VIS_MENU||g->page==FEG_VIS_PARTS)return visual_sync(g,s,ms);
 int mapped=g->exact_rims && g->page==FEG_RIMS;
 int selected=mapped?rim_style(g):g->cursor;
 int n=mapped?g->rim_styles:list_count(g);
 g->count=n;g->first=selected>4?selected-4:0;
 if(g->first+GC_MAX>n)g->first=n>GC_MAX?n-GC_MAX:0;
 int visible=n-g->first;if(visible>GC_MAX)visible=GC_MAX;
 int disabled[GC_MAX]={0};
 const char *hub[]={"CUST_CATEGORY_BODY","CUST_CATEGORY_PERFORMANCE","CUST_CATEGORY_PAINT_VINYL","CUST_CATEGORY_INTERIORS"};
 const uint32_t hub_icons[]={0xb802f10eu,0xc56d3032u,0xdc99aafeu,0x3f40e75fu};
 const uint32_t slot_icons[GARAGE_SLOTS]={0x739c4a1bu,0x015c767cu,0x4e6c2af9u,0x028f7092u,
  0xf69ac384u,0x2cbb2d1cu,0xc15c94e6u,0xe803e1cdu,0xbb034ea6u,0xa434a006u,0x79165861u,0x028c24f6u};
 for(int i=0;i<visible;i++) {
  int at=g->first+i;
  if(mapped)at=at==selected?g->cursor:g->rim_start[at];
  const char *label=NULL;
  if(g->page==FEG_EMPTY){label="No installable parts available";disabled[i]=1;}
  else if(g->page==FEG_HUB){label=gv_text(s->assets,ug_hash_upper(hub[at]),NULL);disabled[i]=at!=0||!g->nslots;}
  else if(g->page==FEG_SLOTS)label=g->slots[at]==GARAGE_RIM?gv_text(s->assets,0xe4504d8du,NULL):g->slots[at]==GARAGE_KIT?"Body kit presets":gv_text(s->assets,ug_hash_upper(slot_keys[g->slots[at]]),NULL);
  else if(g->page==FEG_BRANDS) {
   const char *brand=g->exact_rims?g->rim_brands.name[at]:g->rims.options[g->brands[at]].brand;
   if(g->exact_rims && g->brands[at]>=(at+1<g->nbrands?g->brands[at+1]:g->rims.count))disabled[i]=1;
   snprintf(g->labels[i],48,"RIMS_BRAND_%s",brand);label=gv_text(s->assets,ug_hash_upper(g->labels[i]),brand);
  } else if(g->page==FEG_RIMS) {
   snprintf(g->labels[i],48,"STYLE%02d",g->rims.options[g->brands[g->brand]+at].style);label=g->labels[i];
  } else label=g->catalog.menu[g->model.slot].options[at].label;
  CrVisualOffer row;
  if(body_offer(g,at,&row)) { /* retail lists the parts under the names of its parts table */
   if(row.part)label=row.part->name;
   else if(g->page==FEG_RIMS && g->exact_rims)label=gv_text(s->assets,ug_hash_upper("STOCK"),"Stock");
   else if(g->page==FEG_PARTS && g->catalog.menu[g->model.slot].options[at].value<2)
    label=gv_text(s->assets,ug_hash_upper("STOCK"),"Stock");
  }
  /* Only genuine retail art. Missing identities are reported, never painted natively. */
  int slot=g->page==FEG_SLOTS?g->slots[at]:g->model.slot;
  uint32_t icon=g->page==FEG_EMPTY?hub_icons[g->shop_type==1?2:1]:g->page==FEG_HUB?hub_icons[at]:slot==GARAGE_RIM?0x0294d2a3u:slot_icons[slot];
  if(mapped && spinner_page(g))icon=0x0dc9c33au;
  else if(g->page==FEG_BRANDS||g->page==FEG_RIMS) {
   char key[64];int which=g->page==FEG_BRANDS?at:g->brand;
   const char *brand=g->exact_rims?g->rim_brands.name[which]:g->rims.options[g->brands[which]].brand;
   snprintf(key,sizeof key,"VISUAL_RIMS_BRAND_%s",brand);
   uint32_t hash=ug_hash_upper(key);if(gv_texture(s->assets,hash))icon=hash;
  }
  g->entry[i]=(GvEntry){gv_texture(s->assets,icon),label};
  if(!label||!g->entry[i].tex){snprintf(g->status,sizeof g->status,"Garage caption or icon unavailable");return 0;}
 }
 for(int i=visible;i<g->view.nslots;i++)s->scene.nodes[g->view.slot[i]].app_hidden=1;
 gc_set_entries(&g->carousel,visible,disabled);gc_snap_to(&g->carousel,selected-g->first);
 gc_update(&g->carousel,ms/1000);
 const char *shop_key=g->shop_type==1?"MINIMAP_GRAPHICS":g->shop_type==3?"MINIMAP_PERFORMANCE":g->shop_type==5?"CUST_CATEGORY_INTERIORS":"CUST_CATEGORY_BODY";
 const char *heading=(g->shop_type>=0&&(g->page==FEG_SLOTS||g->page==FEG_EMPTY))?gv_text(s->assets,ug_hash_upper(shop_key),"Shop"):g->page==FEG_BRANDS?gv_text(s->assets,0x94c5e7bfu,NULL):g->page==FEG_RIMS?gv_text(s->assets,0xe4504d8du,NULL):g->page==FEG_PARTS?(g->model.slot==GARAGE_KIT?"Body kit presets":gv_text(s->assets,ug_hash_upper(slot_keys[g->model.slot]),NULL)):
  g->page==FEG_SLOTS?gv_text(s->assets,ug_hash_upper("CUST_CATEGORY_BODY"),NULL):gv_text(s->assets,0x1da8562fu,"Car Shop");
 if(mapped && spinner_page(g))heading=gv_text(s->assets,0x094a635eu,"Spinners");
 CrVisualOffer offer;
 int priced=body_offer(g,g->cursor,&offer);
 if(priced)heading=visual_heading(g,s,&offer,heading);
 const char *title=g->recovery || (g->notice[0] && !strcmp(g->notice,"Save Failed")) ?
  gv_text(s->assets,0xa959b6beu,"Save Failed") : g->model.status[0] && !wide_blocks(g)?g->model.status:g->notice[0] && !(g->career && (notice_key(g->notice) || feg_locked(g)))?garage_notice(g,s):heading;
 if(!title){snprintf(g->status,sizeof g->status,"Garage caption unavailable");return 0;}
 gv_carousel_apply(&g->view,&g->carousel,g->entry,visible,title,0,0);
 if((g->page==FEG_PARTS||g->page==FEG_RIMS) && !mapped) {
  int at=ug_scene_find_name(&s->scene,ug_hash_upper("PART_NAME"));
  if(at>=0&&selected>=g->first&&selected<g->first+visible)s->scene.nodes[at].text_override=g->entry[selected-g->first].label;
 }
 if(g->career)visual_invoice(g,s,priced && (!mapped || g->rim_size_mode)?&offer:NULL);
 if(mapped && priced)rim_panel(g,s,&offer);
 lock_sync(g,&s->scene,priced && !offer.open && !offer.installed);
 return 1;
}
int feg_take(FeGarage *g,GarageRequest *r){return g&&garage_take(&g->model,r);}
int feg_ack(FeGarage *g,uint32_t serial,int ok,const char *error) {
 if(!g||!g->model.inflight||serial!=g->model.flight.serial)return 0;
 if(ok && g->exact_rims && g->model.flight.slot==GARAGE_RIM)
  g->rim_preview=g->model.flight.action!=GAR_RESTORE;
 if(ok&&g->model.flight.action==GAR_KEEP&&g->save) {
  int rc=g->save(g->save_user,g->car,&g->model.flight);
  if(rc!=ST_OK) {
   GarageConfig physical=g->model.flight.config;
   snprintf(g->notice,sizeof g->notice,"Save Failed");
   garage_ack(&g->model,serial,0,"Save Failed");
   g->model.displayed=physical;g->model.pending=g->model.baseline;
   g->model.action=GAR_RESTORE;g->model.quiet=GARAGE_PREVIEW_SECONDS;
   g->recovery=1;g->back_page=FEG_SLOTS;return 0;
  }
 }
 if(!ok&&g->recovery) {
  garage_ack(&g->model,serial,0,"Save Failed");return 0;
 }
 garage_ack(&g->model,serial,ok,error);
 return !!ok;
}
const char *feg_status(const FeGarage *g){return !g?"Garage unavailable":g->model.status[0]?g->model.status:g->notice[0]?g->notice:g->status;}

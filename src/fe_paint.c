#include "fe_paint.h"
#include "fe_binding.h"
#include "fe_screen.h"
#include <stdio.h>
#include <string.h>

/* Body finishes each fit the retail 60-swatch palette. */
enum { PAINT_TARGETS, PAINT_SWATCHES, PAINT_ROOT };
enum { VISUAL_TARGET = CD_PAINT_GROUPS };

static const char *const names[] = {"Body: Gloss", "Body: Metallic", "Body: Pearl", "Rims", "Calipers", "Muffler", "Hoses", "Vinyl colours"};
static int clamp(int v,int n) { return v < 0 || n <= 0 ? 0 : v >= n ? n-1 : v; }
static int group_at(const FePaint *p) {
 int group=p->cats[p->cat_sel];
 return p->shop.visual && group<=CD_PAINT_PEARL ? p->body_finish : group;
}
static int has_group(const FePaint *p,int group) {
 for(int i=0;i<p->shop.n;i++)if(p->shop.color[i].paint.group==group)return 1;
 return 0;
}
static void rows(FePaint *p) {
 p->nrows=0;
 if(!p->ncats)return;
 /* 0x548750 only appends colours accepted by 0x5306e0. Keep the finish
  * itself available even when no colours survive the career check. */
 int group=group_at(p);
 for(int i=0;i<p->shop.n && p->nrows<60;i++) {
  const FePaintColor *c=&p->shop.color[i];
  if(c->paint.group==group && (!p->shop.visual || c->open))p->rows[p->nrows++]=i;
 }
 p->sel=clamp(p->sel,p->nrows);
}
void fpt_open(FePaint *p,const FePaintShop *shop) {
 if(!p)return;
 memset(p,0,sizeof *p);
 if(shop)p->shop=*shop;
 p->shop.n=clamp(p->shop.n,CD_MAX_PAINT+1);
 static const int career_order[]={
  CD_PAINT_GLOSS,VISUAL_TARGET+69,VISUAL_TARGET+75,VISUAL_TARGET+76,
  CD_PAINT_RIM,VISUAL_TARGET+74,CD_PAINT_CALIPER,CD_PAINT_HOSE,CD_PAINT_MUFFLER
 };
 int count=p->shop.visual?(int)(sizeof career_order/sizeof career_order[0]):CD_PAINT_GROUPS;
 for(int j=0;j<count;j++) {
  int group=p->shop.visual?career_order[j]:j;
  if(p->shop.visual && group==CD_PAINT_GLOSS) {
   for(int g=CD_PAINT_GLOSS;g<=CD_PAINT_PEARL;g++)if(has_group(p,g)) {
    p->cats[p->ncats++]=CD_PAINT_GLOSS;
    p->body_finish=g;
    break;
   }
  } else if(group>=VISUAL_TARGET || has_group(p,group))p->cats[p->ncats++]=group;
 }
 if(p->shop.visual)p->page=PAINT_ROOT;
 rows(p);
}
void fpt_refresh(FePaint *p,const FePaintShop *shop,FptMsg msg) {
 int page=p->page, root=p->root_sel, cat=p->cat_sel, sel=p->sel, finish=p->body_finish;
 int target=p->ncats?p->cats[cat]:-1;
 fpt_open(p,shop);
 p->page=page;p->root_sel=root;p->cat_sel=clamp(cat,p->ncats);p->sel=sel;
 if(p->shop.visual) {
  if(has_group(p,finish))p->body_finish=finish;
  for(int i=0;i<p->ncats;i++)if(p->cats[i]==target)p->cat_sel=i;
  if(page==PAINT_SWATCHES && (!p->ncats || p->cats[p->cat_sel]!=target))p->page=PAINT_TARGETS;
 }
 rows(p);p->msg=msg;
}
const FePaintColor *fpt_selected(const FePaint *p) {
 return p && p->page==PAINT_SWATCHES && p->nrows ? &p->shop.color[p->rows[p->sel]] : NULL;
}
/* Gloss, metallic and pearl of the body share the palette page; its small arrows and the shoulders switch (0x55d0d0). */
static int finishes(const FePaint *p) {
 int n=0;
 if(p->page!=PAINT_SWATCHES || !p->ncats || p->cats[p->cat_sel]>CD_PAINT_PEARL)return 0;
 if(p->shop.visual) {
  for(int g=CD_PAINT_GLOSS;g<=CD_PAINT_PEARL;g++)n+=has_group(p,g);
 } else for(int i=0;i<p->ncats;i++)n+=p->cats[i]<=CD_PAINT_PEARL;
 return n;
}
FptEvent fpt_input(FePaint *p,int in) {
 if(!p)return FPT_EV_NONE;
 if(in==FES_IN_BACK){
  if(p->confirm){p->confirm=0;p->msg=FPT_MSG_NONE;return FPT_EV_NONE;}
  if(p->page==PAINT_ROOT || (!p->shop.visual && p->page==PAINT_TARGETS))return FPT_EV_LEAVE;
  p->page=p->page==PAINT_SWATCHES?PAINT_TARGETS:PAINT_ROOT;
  p->msg=FPT_MSG_NONE;return FPT_EV_PAGE;
 }
 if(in==FES_IN_LEFT || in==FES_IN_RIGHT || in==5 || in==6){
  int d=in==FES_IN_LEFT?-1:in==FES_IN_RIGHT?1:in==5?-20:20;
  p->confirm=0;p->msg=FPT_MSG_NONE;
  if(p->page==PAINT_ROOT && in<5)p->root_sel=clamp(p->root_sel+d,3);
  else if(p->page==PAINT_SWATCHES)p->sel=clamp(p->sel+d,p->nrows);
  else if(in<5){p->cat_sel=clamp(p->cat_sel+d,p->ncats);p->sel=0;rows(p);}
  return FPT_EV_NONE;
 }
 if((in==FPT_IN_PREV_FINISH || in==FPT_IN_NEXT_FINISH) && finishes(p)>1) {
  int d=in==FPT_IN_PREV_FINISH?-1:1;
  if(p->shop.visual) {
   do p->body_finish=(p->body_finish+d+3)%3; while(!has_group(p,p->body_finish));
  } else do p->cat_sel=(p->cat_sel+d+p->ncats)%p->ncats; while(p->cats[p->cat_sel]>CD_PAINT_PEARL);
  p->confirm=0;p->msg=FPT_MSG_NONE;rows(p);return FPT_EV_NONE;
 }
 if(in!=FES_IN_ACCEPT)return FPT_EV_NONE;
 if(p->page==PAINT_ROOT) {
  if(p->root_sel==1)return FPT_EV_VINYL;
  if(p->root_sel==2)return FPT_EV_VISUAL;
  p->page=PAINT_TARGETS;return FPT_EV_PAGE;
 }
 if(!p->ncats)return FPT_EV_NONE;
 if(p->page==PAINT_TARGETS && p->cats[p->cat_sel]>=VISUAL_TARGET)return FPT_EV_VISUAL;
 if(p->page==PAINT_TARGETS){p->page=PAINT_SWATCHES;rows(p);return FPT_EV_PAGE;}
 const FePaintColor *c=fpt_selected(p);
 if(!c)return FPT_EV_NONE;
 FptMsg m=!c->open?FPT_MSG_LOCKED:c->installed?FPT_MSG_OWNED:c->price>p->shop.bank?FPT_MSG_NO_FUNDS:FPT_MSG_NONE;
 if(m){p->msg=m;p->confirm=0;return FPT_EV_NONE;}
 if(!p->confirm){p->confirm=1;p->msg=FPT_MSG_CONFIRM;return FPT_EV_NONE;}
 p->confirm=0;p->msg=FPT_MSG_NONE;p->buy_index=c->index;return FPT_EV_BUY;
}
int fpt_pick(FePaint *p,int swatch) {
 if(!p || p->page!=PAINT_SWATCHES || swatch<0 || swatch>=p->nrows)return 0;
 if(swatch==p->sel)return 1;
 p->sel=swatch;p->confirm=0;p->msg=FPT_MSG_NONE;return 2;
}
int fpt_visual_target(const FePaint *p) {
 return p->page==PAINT_ROOT?-1:p->cats[p->cat_sel]-VISUAL_TARGET;
}
int fpt_view_slot(const FePaint *p) {
 if(!p || p->page!=PAINT_SWATCHES || !p->ncats)return -1;
 switch(group_at(p)) {
 case CD_PAINT_GLOSS: case CD_PAINT_METAL: case CD_PAINT_PEARL:return 63;
 case CD_PAINT_RIM:return 73;
 case CD_PAINT_CALIPER:return 70;
 case CD_PAINT_MUFFLER:return 71;
 case CD_PAINT_HOSE:return 68;
 }
 return -1;
}
const char *fpt_package(const FePaint *p) { return p && p->page==PAINT_SWATCHES ? "UI_Paint.fng" : "UI_ChoosePaintCategory.fng"; }
static int node(GvScreen *s,uint32_t hash) {
 for(int i=0;i<s->scene.n;i++)if(s->scene.nodes[i].obj->name_hash==hash)return i;
 return -1;
}
static void text(GvScreen *s,uint32_t hash,const char *v) {
 int i=node(s,hash);if(i>=0){s->scene.nodes[i].text_override=v;s->scene.nodes[i].app_hidden=!v;}
}
static void hide(GvScreen *s,uint32_t hash,int v) {
 int i=node(s,hash);
 if(i>=0) {
  s->scene.nodes[i].app_hidden=v;
  if(!v){float alpha=s->scene.nodes[i].obj->color.a;ug_scene_app_write(&s->scene,i,UG_P_COLOR+3,1,&alpha);}
 }
}
int fpt_bind(FePaint *p,GvScreen *s,const UgAssets *a) {
 if(!p || !s || !gv_screen_load(s,a,fpt_package(p)))return 0;
 for(unsigned k=0;k<sizeof fe_binding_sets/sizeof fe_binding_sets[0];k++)if(!strcmp(fe_binding_sets[k].package,fpt_package(p)))
  for(int i=0;i<fe_binding_sets[k].count;i++)if(fe_identity_find(s->pk,&fe_binding_sets[k].identity[i])<0){
   snprintf(s->status,sizeof s->status,"paint shop identity mismatch");return 0;
  }
 return 1;
}
int fpt_palette(GvScreen *s,const FePaintSwatch *swatch,int count,int sel,char *status,int cap) {
 /* [data] The palette root's idle script starts transparent. The host owns its
  * visibility while this page is active, as the shared carousel owns its rail. */
 int palette=node(s,0xdb285767u);
 if(palette>=0){float alpha=255;ug_scene_app_write(&s->scene,palette,UG_P_COLOR+3,1,&alpha);}
 /* Retail palette: 60 mini icons; index order is spatially reversed in its middle row. */
 int slots[60],n=0;
 for(int i=0;i<s->scene.n && n<60;i++) {
  const UgFngObject *o=s->scene.nodes[i].obj;
  if(o->type==UG_OBJ_IMAGE && o->size[0]==16 && o->size[1]==16 && o->parent_guid==0x000df227u)slots[n++]=i;
 }
 /* GUID parent is verified by the identity set. Order by authored position. */
 for(int i=0;i<n;i++)for(int j=i+1;j<n;j++){
  const UgFngObject *a=s->scene.nodes[slots[i]].obj,*b=s->scene.nodes[slots[j]].obj;
  if(b->pos[1]<a->pos[1] || (b->pos[1]==a->pos[1] && b->pos[0]<a->pos[0])){int t=slots[i];slots[i]=slots[j];slots[j]=t;}
 }
 if(n!=60){snprintf(status,(size_t)cap,"paint palette has %d of 60 swatches",n);return 0;}
 for(int i=0;i<n;i++){
  UgNode *v=&s->scene.nodes[slots[i]];v->app_hidden=i>=count;
  if(i>=count)continue;
  float rgba[4]={swatch[i].rgb[0],swatch[i].rgb[1],swatch[i].rgb[2],swatch[i].open?255:100};
  ug_scene_app_write(&s->scene,slots[i],UG_P_COLOR,4,rgba);
 }
 int hi=node(s,0x9ba6d658u);
 if(hi>=0)s->scene.nodes[hi].app_hidden=sel<0 || sel>=count || sel>=n;
 if(hi>=0 && !s->scene.nodes[hi].app_hidden){
  /* Convert palette-local coordinates through its parent into the root highlight. */
  UgNode *v=&s->scene.nodes[slots[sel]];
  ug_scene_relayout(&s->scene);
  float pos[3]={v->we,v->wf,0},alpha=255;
  ug_scene_app_write(&s->scene,hi,UG_P_POS,3,pos);
  ug_scene_app_write(&s->scene,hi,UG_P_COLOR+3,1,&alpha);
 }
 ug_scene_relayout(&s->scene);return 1;
}
int fpt_sync(FePaint *p,GvScreen *s,float ms) {
 (void)ms;
 if(!p || !s || !s->loaded)return 0;
 const FePaintColor *c=fpt_selected(p);
 int group=p->ncats?group_at(p):0;
 const char *cat=p->ncats && group<VISUAL_TARGET?names[group]:"Paint";
 uint32_t target_icon=0;
 if(group>=VISUAL_TARGET) {
  CrVisualMenu list[CR_VIS_MAX_MENU];
  int n=cr_visual_menu(CR_VIS_COLOURS,list);
  for(int i=0;i<n;i++)if(list[i].id==group-VISUAL_TARGET) {
   cat=gv_text(s->assets,list[i].label,list[i].fallback);
   target_icon=list[i].icon;
   break;
  }
 }
 /* The body has one target and one icon. Finishes change only the palette. */
 static const struct { const char *key,*fallback;uint32_t icon; } targets[CD_PAINT_GROUPS]={
  [CD_PAINT_GLOSS]={"PAINT_BASE","Base Paint",0xa3b76154u},
  [CD_PAINT_RIM]={"PAINT_RIM","Rims",0xd223f84au},
  [CD_PAINT_CALIPER]={"PAINT_BRAKE","Brakes",0x7eb55a26u},
  [CD_PAINT_MUFFLER]={"PAINT_EXHAUST","Muffler Tip",0xa6343aecu},
  [CD_PAINT_HOSE]={"PAINT_ENGINE","Engine Accents",0x4e875a92u}
 };
 int target=p->ncats?p->cats[p->cat_sel]:-1;
 if(p->shop.visual && target>=0 && target<CD_PAINT_GROUPS && targets[target].key) {
  cat=gv_text(s->assets,ug_hash_upper(targets[target].key),targets[target].fallback);
  target_icon=targets[target].icon;
 }
 static const uint32_t root_labels[]={0x6a4c46a6u,0x78deea1cu,0x4e933e83u};
 static const uint32_t root_icons[]={0x550681a4u,0x55778e5au,0xda1dae54u};
 static const char *const root_names[]={"Paint","Vinyls","Decals"};
 if(p->page==PAINT_ROOT)cat=gv_text(s->assets,root_labels[p->root_sel],root_names[p->root_sel]);
 uint32_t key=p->msg==FPT_MSG_NO_FUNDS?0xd1ac60beu:p->msg==FPT_MSG_LOCKED?0xc9f7f7e5u:p->msg==FPT_MSG_OWNED?0xda15d7e5u:p->msg==FPT_MSG_CONFIRM?0x44b7167fu:0;
 if(p->asked)key=0;
 const char *title="Paint Shop";
 if(p->shop.visual) {
  /* Each shop package supplies its own header. The garage uses a different label. */
  int h=node(s,0x42adb44cu);
  if(h>=0 && s->scene.nodes[h].obj->has_label_hash)
   title=gv_text(s->assets,s->scene.nodes[h].obj->label_hash,title);
 }
 snprintf(p->caption,sizeof p->caption,"%s",p->msg==FPT_MSG_SAVE?"Could not save paint purchase":key?gv_text(s->assets,key,""):title);
 snprintf(p->cash,sizeof p->cash,"%s $%lld",gv_text(s->assets,0x3298ccdbu,"Bank:"),p->shop.bank);
 snprintf(p->total,sizeof p->total,"$%d",c?c->price:0);
 snprintf(p->label,sizeof p->label,"%s",cat);
 snprintf(p->mark,sizeof p->mark,"%s",c && c->installed?gv_text(s->assets,0xed56be1fu,"Installed"):"");
 text(s,0x42adb44cu,p->caption);text(s,0xeb406fecu,NULL);text(s,0xeb3a688au,p->cash);
 text(s,0x2f5e7da3u,p->total);text(s,0x5e7b09c9u,p->label);
 /* [data] PAINT_ICON_1..6 are numbered paint-drop icons, inspected from FrontB.
  * [inferred] Outside the career targets, fall back to the numbered drops. */
 int icon=node(s,0xb04669e3u);
 if(icon>=0 && p->ncats) {
  char name[24];
  snprintf(name,sizeof name,"PAINT_ICON_%d",group<3||group>=CD_PAINT_GROUPS?1:group-1);
  s->scene.nodes[icon].tex_override=p->page==PAINT_ROOT?gv_texture(s->assets,root_icons[p->root_sel]):
   target_icon?gv_texture(s->assets,target_icon):ug_assets_texture_by_name(s->assets,name)+1;
  s->scene.nodes[icon].app_hidden=s->scene.nodes[icon].tex_override<=0;
 }
 int category_locked=group<CD_PAINT_GROUPS;
 for(int i=0;i<p->nrows;i++)if(p->shop.color[p->rows[i]].open)category_locked=0;
 if(p->shop.visual && p->page==PAINT_TARGETS && group<=CD_PAINT_PEARL)
  for(int i=0;i<p->shop.n;i++)if(p->shop.color[i].paint.group<=CD_PAINT_PEARL && p->shop.color[i].open)category_locked=0;
 int locked = c ? !c->open : p->shop.visual && category_locked;
 int show_lock = p->page==PAINT_SWATCHES ? locked : category_locked;
 hide(s,0xa2f11b13u,p->page==PAINT_ROOT || !show_lock);
 if(p->page!=PAINT_SWATCHES){hide(s,0x9ff84a88u,1);ug_scene_relayout(&s->scene);return 1;}
 int arrows=finishes(p)>1 && p->msg!=FPT_MSG_CONFIRM;
 hide(s,0xcf6f0439u,!arrows);hide(s,0xaba93d3fu,!arrows);
 const char *finish=p->label;
 if(p->shop.visual && group>=0 && group<CD_PAINT_GROUPS) {
  /* 0x548581 appends _PAINT to the finish group, independently of the part name. */
  static const struct { const char *key,*fallback; } finishes_by_group[CD_PAINT_GROUPS]={
   [CD_PAINT_GLOSS]={"GLOSS_PAINT","Gloss"},
   [CD_PAINT_METAL]={"METAL_PAINT","Metallic"},
   [CD_PAINT_PEARL]={"PEARL_PAINT","Pearlescent"},
   [CD_PAINT_RIM]={"RIM_PAINT","Powder Coat"},
   [CD_PAINT_CALIPER]={"CALIPER_PAINT","High Heat"},
   [CD_PAINT_MUFFLER]={"MUFFLER_PAINT","High Heat"},
   [CD_PAINT_HOSE]={"HOSE_PAINT","Powder Coat"}
  };
  if(finishes_by_group[group].key)
   finish=gv_text(s->assets,ug_hash_upper(finishes_by_group[group].key),finishes_by_group[group].fallback);
 }
 text(s,0xef653affu,finish);
 text(s,0x0013c45eu,c?p->total:NULL);   /* CASH: the colour's price, 0x55d21d */
 hide(s,0x23a43844u,!locked);   /* 0x55d27f also shows this lock on an empty finish. */
 FePaintSwatch swatch[60];
 for(int i=0;i<p->nrows;i++) {
  const FePaintColor *col=&p->shop.color[p->rows[i]];
  memcpy(swatch[i].rgb,col->paint.rgb,sizeof swatch[i].rgb);swatch[i].open=col->open!=0;
 }
 return fpt_palette(s,swatch,p->nrows,p->sel,p->status,sizeof p->status);
}

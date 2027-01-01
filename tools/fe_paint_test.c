/* Synthetic paint navigation, transaction request and preview lifetime checks. */
#include "fe_paint.h"
#include "fe_menu.h"
#include "fe_screen.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static int checks, fails;
#define CK(v) do { checks++; if(!(v)){fails++;fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#v);} } while(0)
static FemRequest key(FeMenu *m,SDL_Keycode k) {
 SDL_Event e;memset(&e,0,sizeof e);e.type=SDL_KEYDOWN;e.key.keysym.sym=k;fem_event(m,&e,NULL);return fem_update(m,1.0f/30);
}
static UgNode *paint_node(GvScreen *s,uint32_t hash) {
 for(int i=0;i<s->scene.n;i++)if(s->scene.nodes[i].obj->name_hash==hash)return &s->scene.nodes[i];
 return NULL;
}
static int package_title(GvScreen *s) {
 UgNode *h=paint_node(s,0x42adb44cu);
 if(!h || !h->obj->has_label_hash || !h->text_override)return 0;
 const char *name=gv_text(s->assets,h->obj->label_hash,NULL);
 return name && *name && !strcmp(h->text_override,name);
}
static void locked_middle_finish(void) {
 static FePaintShop shop; static FePaint p;
 shop.visual=1;shop.bank=1000;
 shop.n=3;
 shop.color[0]=(FePaintColor){.paint={.key=101,.group=CD_PAINT_GLOSS},.index=4,.open=1,.price=200};
 shop.color[1]=(FePaintColor){.paint={.key=102,.group=CD_PAINT_METAL},.index=9,.open=0,.price=400};
 shop.color[2]=(FePaintColor){.paint={.key=103,.group=CD_PAINT_PEARL},.index=15,.open=1,.price=800};
 fpt_open(&p,&shop);CK(p.ncats>0);
 CK(fpt_input(&p,FES_IN_ACCEPT)==FPT_EV_PAGE);
 CK(fpt_input(&p,FES_IN_ACCEPT)==FPT_EV_PAGE && p.nrows==1);
 CK(fpt_selected(&p) && fpt_selected(&p)->paint.group==CD_PAINT_GLOSS);
 fpt_input(&p,FPT_IN_NEXT_FINISH);
 CK(p.body_finish==CD_PAINT_METAL && p.nrows==0);
 CK(fpt_selected(&p)==NULL && p.sel==0 && !p.confirm && p.msg==FPT_MSG_NONE);
 CK(fpt_input(&p,FES_IN_ACCEPT)!=FPT_EV_BUY && !p.confirm);
 CK(fpt_input(&p,FPT_IN_NEXT_FINISH)==FPT_EV_NONE && p.body_finish==CD_PAINT_PEARL);
 CK(fpt_selected(&p) && fpt_selected(&p)->index==15 && !p.confirm && p.msg==FPT_MSG_NONE);
 fpt_input(&p,FPT_IN_PREV_FINISH);
 CK(p.body_finish==CD_PAINT_METAL && !fpt_selected(&p));
 shop.color[1].open=1;fpt_refresh(&p,&shop,FPT_MSG_NONE);
 CK(p.body_finish==CD_PAINT_METAL && p.nrows==1 && fpt_selected(&p) && fpt_selected(&p)->index==9);
 CK(fpt_input(&p,FES_IN_ACCEPT)==FPT_EV_NONE && p.confirm && p.msg==FPT_MSG_CONFIRM);
 fpt_input(&p,FPT_IN_NEXT_FINISH);
 CK(p.body_finish==CD_PAINT_PEARL && !p.confirm && p.msg==FPT_MSG_NONE && fpt_selected(&p) && fpt_selected(&p)->index==15);

 /* The list can omit a locked colour between two available colours.
  * The receipt must still refer to the index in the full shop. */
 shop.n=4;shop.color[1]=(FePaintColor){.paint={.key=201,.group=CD_PAINT_RIM},.index=11,.open=1};
 shop.color[2]=(FePaintColor){.paint={.key=202,.group=CD_PAINT_RIM},.index=12,.open=0};
 shop.color[3]=(FePaintColor){.paint={.key=203,.group=CD_PAINT_RIM},.index=19,.open=1};
 fpt_open(&p,&shop);fpt_input(&p,FES_IN_ACCEPT);
 for(int i=0;i<4;i++)fpt_input(&p,FES_IN_RIGHT);
 CK(fpt_input(&p,FES_IN_ACCEPT)==FPT_EV_PAGE && p.nrows==2);
 CK(fpt_selected(&p) && fpt_selected(&p)->index==11);
 fpt_input(&p,FES_IN_RIGHT);
 CK(fpt_selected(&p) && fpt_selected(&p)->index==19);
 CK(fpt_input(&p,FES_IN_ACCEPT)==FPT_EV_NONE && p.confirm);
 CK(fpt_input(&p,FES_IN_ACCEPT)==FPT_EV_BUY && p.buy_index==19);
}
int main(void) {
 locked_middle_finish();
 {
  static FePaintShop finish;static FePaint fp;
  for(int g=0;g<4;g++)for(int i=0;i<3;i++) {
   FePaintColor *c=&finish.color[finish.n++];
   c->paint.group=g;c->paint.key=(unsigned)(g*10+i+1);c->index=finish.n-1;c->open=1;
  }
  fpt_open(&fp,&finish);fpt_input(&fp,FES_IN_ACCEPT);
  fpt_input(&fp,FPT_IN_NEXT_FINISH);CK(fpt_selected(&fp)->paint.group==CD_PAINT_METAL);
  fpt_input(&fp,FPT_IN_NEXT_FINISH);fpt_input(&fp,FPT_IN_NEXT_FINISH);CK(fpt_selected(&fp)->paint.group==CD_PAINT_GLOSS);
  fpt_input(&fp,FPT_IN_PREV_FINISH);CK(fpt_selected(&fp)->paint.group==CD_PAINT_PEARL);
  CK(fpt_pick(&fp,2)==2 && fpt_pick(&fp,2)==1 && !fpt_pick(&fp,3) && fpt_selected(&fp)->paint.key==23);
 }

 static FePaintShop shop;static FePaint p;
 shop.n=63;shop.bank=1000;
 for(int i=0;i<shop.n;i++) {
  FePaintColor *c=&shop.color[i];c->index=i;c->paint.key=i+1;c->paint.group=i<60?0:i==60?1:i==61?3:4;
  c->open=i!=2;c->price=i==3?2000:100;c->installed=i==0;
 }
 fpt_open(&p,&shop);CK(p.ncats==4 && !p.page);CK(!fpt_selected(&p));
 CK(fpt_input(&p,FES_IN_LEFT)==FPT_EV_NONE && p.cat_sel==0);
 CK(fpt_input(&p,FES_IN_ACCEPT)==FPT_EV_PAGE && p.nrows==60);
 CK(fpt_selected(&p)->index==0);
 fpt_input(&p,FES_IN_ACCEPT);CK(p.msg==FPT_MSG_OWNED);
 fpt_input(&p,FES_IN_RIGHT);CK(p.msg==FPT_MSG_NONE);
 fpt_input(&p,FES_IN_ACCEPT);CK(p.confirm && p.msg==FPT_MSG_CONFIRM);
 CK(fpt_input(&p,FES_IN_BACK)==FPT_EV_NONE && !p.confirm && p.page);
 fpt_input(&p,FES_IN_ACCEPT);CK(fpt_input(&p,FES_IN_ACCEPT)==FPT_EV_BUY && p.buy_index==1);
 shop.color[1].installed=1;shop.color[0].installed=0;shop.bank-=100;
 fpt_refresh(&p,&shop,FPT_MSG_NONE);CK(p.sel==1 && p.shop.bank==900 && fpt_selected(&p)->installed);
 fpt_input(&p,FES_IN_RIGHT);fpt_input(&p,FES_IN_ACCEPT);CK(p.msg==FPT_MSG_LOCKED && !p.confirm);
 fpt_input(&p,FES_IN_RIGHT);fpt_input(&p,FES_IN_ACCEPT);CK(p.msg==FPT_MSG_NO_FUNDS && !p.confirm);
 fpt_input(&p,6);CK(p.sel==23);fpt_input(&p,5);CK(p.sel==3);
 CK(fpt_input(&p,FES_IN_BACK)==FPT_EV_PAGE && !fpt_selected(&p));
 fpt_input(&p,FES_IN_RIGHT);fpt_input(&p,FES_IN_ACCEPT);CK(p.nrows==1 && fpt_selected(&p)->index==60);
 fpt_input(&p,FES_IN_BACK);CK(fpt_input(&p,FES_IN_BACK)==FPT_EV_LEAVE);
 fpt_open(&p,NULL);CK(fpt_input(&p,FES_IN_ACCEPT)==FPT_EV_NONE);
 FeMenu *m=fem_create("/nonexistent",NULL,1);CK(m!=NULL);
 fem_open_paint(m,&shop);CK(fem_screen(m)==FEM_SCR_CAREER_PAINT && !fem_paint_preview(m,0));
 key(m,SDLK_RETURN);CK(fem_paint_preview(m,0)!=NULL && !fem_paint_preview(m,1));
 key(m,SDLK_RIGHT);key(m,SDLK_RIGHT);key(m,SDLK_RIGHT);key(m,SDLK_RIGHT);
 CK(fem_paint_preview(m,0)->key==5);key(m,SDLK_RETURN);
 FemRequest r=key(m,SDLK_RETURN);CK(r.kind==FEM_REQ_PAINT_BUY && r.paint_index==4);
 CK(key(m,SDLK_ESCAPE).kind==FEM_REQ_NONE);
 fem_paint_refresh(m,&shop,FPT_MSG_SAVE);key(m,SDLK_ESCAPE);CK(!fem_paint_preview(m,0));
 CK(key(m,SDLK_ESCAPE).kind==FEM_REQ_CAREER_ROAM);
 fem_close(m);CK(!fem_paint_preview(m,0));fem_destroy(m);
 shop.visual=1;
 fpt_open(&p,&shop);
 for(int i=0;i<p.ncats;i++) CK(p.cats[i]!=CD_PAINT_GROUPS+72);
 CrVisualMenu colours[CR_VIS_MAX_MENU];
 int ncolours=cr_visual_menu(CR_VIS_COLOURS,colours);
 CK(ncolours==4);
 for(int i=0;i<ncolours;i++) CK(colours[i].id!=72);
 CK(fpt_input(&p,FES_IN_ACCEPT)==FPT_EV_PAGE && !fpt_selected(&p));
 fpt_input(&p,FES_IN_RIGHT);
 CK(fpt_input(&p,FES_IN_ACCEPT)==FPT_EV_VISUAL && fpt_visual_target(&p)==69);
 CK(fpt_input(&p,FES_IN_BACK)==FPT_EV_PAGE);
 fpt_input(&p,FES_IN_RIGHT);
 CK(fpt_input(&p,FES_IN_ACCEPT)==FPT_EV_VINYL);
 fpt_input(&p,FES_IN_RIGHT);
 CK(fpt_input(&p,FES_IN_ACCEPT)==FPT_EV_VISUAL && fpt_visual_target(&p)==-1);
 CK(fpt_input(&p,FES_IN_BACK)==FPT_EV_LEAVE);
 {
  static FePaintShop missing;static FePaint body;
  missing.visual=1;missing.bank=1000;
  for(int g=CD_PAINT_METAL;g<=CD_PAINT_PEARL;g++) {
   FePaintColor *c=&missing.color[missing.n++];
   c->paint.group=g;c->paint.key=(unsigned)(g+1);c->index=g;c->open=1;c->price=10;
  }
  fpt_open(&body,&missing);fpt_input(&body,FES_IN_ACCEPT);
  CK(body.ncats==5 && body.cats[0]==CD_PAINT_GLOSS);
  fpt_input(&body,FES_IN_ACCEPT);CK(fpt_selected(&body)->paint.group==CD_PAINT_METAL);
  fpt_input(&body,FPT_IN_PREV_FINISH);CK(fpt_selected(&body)->paint.group==CD_PAINT_PEARL);
  fpt_input(&body,FES_IN_ACCEPT);CK(body.confirm);
  fpt_input(&body,FPT_IN_NEXT_FINISH);CK(!body.confirm && body.msg==FPT_MSG_NONE && fpt_selected(&body)->paint.group==CD_PAINT_METAL);
  fpt_input(&body,FPT_IN_NEXT_FINISH);CK(fpt_selected(&body)->paint.group==CD_PAINT_PEARL);
  fpt_refresh(&body,&missing,FPT_MSG_NONE);CK(fpt_selected(&body)->paint.group==CD_PAINT_PEARL);
  fpt_input(&body,FES_IN_BACK);fpt_input(&body,FES_IN_ACCEPT);
  CK(fpt_selected(&body)->paint.group==CD_PAINT_PEARL);
  fpt_input(&body,FPT_IN_NEXT_FINISH);CK(fpt_selected(&body)->paint.group==CD_PAINT_METAL);
  fpt_input(&body,FES_IN_BACK);fpt_input(&body,FES_IN_RIGHT);
  CK(fpt_input(&body,FES_IN_ACCEPT)==FPT_EV_VISUAL && fpt_visual_target(&body)==69);
 }
 {
  static FePaintShop no_body,empty;static FePaint targets;
  static const int ids[]={69,75,76,74};
  no_body.visual=1;no_body.n=1;no_body.color[0].paint.group=CD_PAINT_RIM;no_body.color[0].open=1;
  fpt_open(&targets,&no_body);fpt_input(&targets,FES_IN_ACCEPT);
  CK(targets.ncats==5);
  for(int i=0;i<4;i++) {
   CK(fpt_input(&targets,FES_IN_ACCEPT)==FPT_EV_VISUAL && fpt_visual_target(&targets)==ids[i]);
   fpt_input(&targets,FES_IN_RIGHT);
   if(i==2) {
    CK(fpt_input(&targets,FES_IN_ACCEPT)==FPT_EV_PAGE && fpt_selected(&targets) && fpt_view_slot(&targets)==73);
    fpt_input(&targets,FES_IN_BACK);fpt_input(&targets,FES_IN_RIGHT);
   }
  }
  empty.visual=1;fpt_open(&targets,&empty);fpt_input(&targets,FES_IN_ACCEPT);
  CK(targets.ncats==4);
  for(int i=0;i<4;i++) {
   CK(fpt_input(&targets,FES_IN_ACCEPT)==FPT_EV_VISUAL && fpt_visual_target(&targets)==ids[i]);
   fpt_input(&targets,FES_IN_RIGHT);
  }
  fpt_open(&targets,&shop);fpt_input(&targets,FES_IN_ACCEPT);fpt_input(&targets,FES_IN_ACCEPT);
  CK(fpt_selected(&targets)!=NULL);
  fpt_refresh(&targets,&empty,FPT_MSG_NONE);
  CK(!fpt_selected(&targets) && fpt_input(&targets,FES_IN_ACCEPT)==FPT_EV_VISUAL && fpt_visual_target(&targets)==69);
 }
 shop.visual=0;
 const char *data=getenv("OPENUG2_DATA");
 if(data) {
  static UgAssets assets;GvScreen screen={0};char error[256];
  CK(ug_assets_open(&assets,data,"English",error,sizeof error));
  fpt_open(&p,&shop);fpt_input(&p,FES_IN_ACCEPT);
  CK(fpt_bind(&p,&screen,&assets));CK(fpt_sync(&p,&screen,0));
  int swatches=0,visible=0;
  for(int i=0;i<screen.scene.n;i++) {
   UgNode *v=&screen.scene.nodes[i];
   if(v->obj->parent_guid==0xdf227u && v->obj->type==UG_OBJ_IMAGE) {
    swatches++;if(v->visible && v->wcolor.a)visible++;
   }
   if(v->obj->name_hash==0xb04669e3u) {
    CK(v->tex_override==gv_texture(&assets,ug_hash_upper("PAINT_ICON_1")));
   }
  }
  CK(swatches==60 && visible==60);
  gv_screen_update(&screen,1000);CK(fpt_sync(&p,&screen,1000));
  for(int i=0;i<screen.scene.n;i++)if(screen.scene.nodes[i].obj->guid==0xe00fbu)CK(screen.scene.nodes[i].wcolor.a==255);
  p.sel=2;CK(fpt_sync(&p,&screen,0));
  for(int i=0;i<screen.scene.n;i++)if(screen.scene.nodes[i].obj->name_hash==0x23a43844u) {
   CK(screen.scene.nodes[i].visible && screen.scene.nodes[i].wcolor.a>0);
  }
  gv_screen_free(&screen);
  {
   static FePaintShop visual;static FePaint vp;
   static const int groups[]={CD_PAINT_GLOSS,CD_PAINT_METAL,CD_PAINT_PEARL,CD_PAINT_RIM,CD_PAINT_CALIPER,CD_PAINT_MUFFLER,CD_PAINT_HOSE};
   static const int order[]={CD_PAINT_GLOSS,CD_PAINT_GROUPS+69,CD_PAINT_GROUPS+75,CD_PAINT_GROUPS+76,CD_PAINT_RIM,CD_PAINT_GROUPS+74,CD_PAINT_CALIPER,CD_PAINT_HOSE,CD_PAINT_MUFFLER};
   static const char *finish_keys[]={"GLOSS_PAINT","METAL_PAINT","PEARL_PAINT"};
   static const char *finish_fallback[]={"Gloss","Metallic","Pearlescent"};
   visual.visual=1;
   for(int i=0;i<7;i++){visual.color[i].paint.group=groups[i];visual.color[i].open=1;visual.n++;}
   fpt_open(&vp,&visual);
   CK(vp.ncats==9);
   for(int i=0;i<9 && i<vp.ncats;i++)CK(vp.cats[i]==order[i]);
   CK(fpt_bind(&vp,&screen,&assets));CK(fpt_sync(&vp,&screen,0));
   UgNode *title=paint_node(&screen,0x5e7b09c9u);
   CK(title && title->text_override && !strcmp(title->text_override,gv_text(&assets,0x6a4c46a6u,"Paint")));
   CK(package_title(&screen));
   fpt_input(&vp,FES_IN_ACCEPT);CK(fpt_sync(&vp,&screen,0));
   title=paint_node(&screen,0x5e7b09c9u);
   UgNode *icon=paint_node(&screen,0xb04669e3u);
   CK(title && title->text_override && !strcmp(title->text_override,gv_text(&assets,ug_hash_upper("PAINT_BASE"),"Base Paint")));
   CK(icon && icon->tex_override==gv_texture(&assets,0xa3b76154u));
   int have_strings=assets.have_strings;assets.have_strings=0;
   CK(fpt_sync(&vp,&screen,0));CK(!strcmp(vp.label,"Base Paint") && !strcmp(vp.caption,"Paint Shop"));
   assets.have_strings=have_strings;
   fpt_input(&vp,FES_IN_ACCEPT);gv_screen_free(&screen);
   CK(fpt_bind(&vp,&screen,&assets));
   for(int i=0;i<3;i++) {
    CK(fpt_sync(&vp,&screen,0));
    CK(package_title(&screen));
    UgNode *finish=paint_node(&screen,0xef653affu);
    CK(finish && finish->text_override && !strcmp(finish->text_override,gv_text(&assets,ug_hash_upper(finish_keys[i]),finish_fallback[i])));
    fpt_input(&vp,FPT_IN_NEXT_FINISH);
   }
   gv_screen_free(&screen);
   /* The selected part and the finish above its palette are different labels. */
   static const struct { int pos,slot; const char *part,*finish; } checks_by_part[]={
    {4,73,"PAINT_RIM","RIM_PAINT"},{6,70,"PAINT_BRAKE","CALIPER_PAINT"},
    {7,68,"PAINT_ENGINE","HOSE_PAINT"},{8,71,"PAINT_EXHAUST","MUFFLER_PAINT"}
   };
   for(unsigned i=0;i<sizeof checks_by_part/sizeof checks_by_part[0];i++) {
    CK(fpt_input(&vp,FES_IN_BACK)==FPT_EV_PAGE);
    for(int j=vp.cat_sel;j<checks_by_part[i].pos;j++)fpt_input(&vp,FES_IN_RIGHT);
    CK(fpt_input(&vp,FES_IN_ACCEPT)==FPT_EV_PAGE && fpt_view_slot(&vp)==checks_by_part[i].slot);
    CK(fpt_bind(&vp,&screen,&assets));CK(fpt_sync(&vp,&screen,0));
    CK(package_title(&screen));
    UgNode *finish=paint_node(&screen,0xef653affu);
    const char *part_name=gv_text(&assets,ug_hash_upper(checks_by_part[i].part),NULL);
    const char *finish_name=gv_text(&assets,ug_hash_upper(checks_by_part[i].finish),NULL);
    CK(part_name && !strcmp(vp.label,part_name));
    CK(finish && finish->text_override && finish_name && !strcmp(finish->text_override,finish_name));
    gv_screen_free(&screen);
   }
  }
  static const char *packages[]={
   "UI_ChooseCustomizeCategory.fng","UI_ICEMAIN.fng","UI_CustomNeonMain.fng",
   "UI_DecalMain.fng","UI_ChooseSpinner.fng","UI_GenericParts_Browser.fng"
  };
  for(unsigned i=0;i<sizeof packages/sizeof packages[0];i++) {
   GuiCarousel carousel;
   GvCarousel view;
   gc_init(&carousel,GC_RAIL_PAUSE);
   CK(gv_screen_load(&screen,&assets,packages[i]));
   CK(i==5?gv_carousel_bind_parts(&view,&screen,&carousel):gv_carousel_bind(&view,&screen,&carousel));
   if(i==3) CK(view.nslots==8);
   gv_screen_free(&screen);
  }
  {
   static FePaintShop empty;static FePaint ep;
   empty.visual=1;empty.n=3;
   empty.color[0]=(FePaintColor){.paint={.key=201,.group=CD_PAINT_GLOSS},.index=0,.open=1};
   empty.color[1]=(FePaintColor){.paint={.key=202,.group=CD_PAINT_METAL},.index=1,.open=0,.price=400};
   empty.color[2]=(FePaintColor){.paint={.key=203,.group=CD_PAINT_PEARL},.index=2,.open=1};
   fpt_open(&ep,&empty);fpt_input(&ep,FES_IN_ACCEPT);fpt_input(&ep,FES_IN_ACCEPT);
   CK(fpt_bind(&ep,&screen,&assets));CK(fpt_sync(&ep,&screen,0));
   /* The highlight pulses and starts transparent. Sample during its visible phase. */
   gv_screen_update(&screen,200);CK(fpt_sync(&ep,&screen,200));
   UgNode *hi=paint_node(&screen,0x9ba6d658u);
   CK(hi && hi->visible && hi->wcolor.a>0);
   fpt_input(&ep,FPT_IN_NEXT_FINISH);CK(ep.nrows==0 && !fpt_selected(&ep));
   CK(fpt_input(&ep,FES_IN_ACCEPT)!=FPT_EV_BUY && !ep.confirm);CK(fpt_sync(&ep,&screen,0));
   UgNode *cash=paint_node(&screen,0x0013c45eu),*lock=paint_node(&screen,0x23a43844u);
   CK(hi && (!hi->visible || hi->wcolor.a==0));
   CK(cash && (!cash->visible || cash->wcolor.a==0));
   CK(lock && lock->visible && lock->wcolor.a>0);
   CK(ep.label[0] && package_title(&screen));
   UgNode *finish_title=paint_node(&screen,0xef653affu);
   CK(finish_title && finish_title->text_override &&
      !strcmp(finish_title->text_override,gv_text(&assets,ug_hash_upper("METAL_PAINT"),"Metallic")));
   int palette=0,visible=0;
   for(int i=0;i<screen.scene.n;i++)if(screen.scene.nodes[i].obj->type==UG_OBJ_IMAGE &&
      screen.scene.nodes[i].obj->size[0]==16 && screen.scene.nodes[i].obj->size[1]==16 &&
      screen.scene.nodes[i].obj->parent_guid==0x000df227u) {
       palette++;if(screen.scene.nodes[i].visible && screen.scene.nodes[i].wcolor.a)visible++;
   }
   CK(palette==60 && visible==0);
   fpt_input(&ep,FPT_IN_NEXT_FINISH);CK(ep.body_finish==CD_PAINT_PEARL && fpt_sync(&ep,&screen,0));
   CK(ep.body_finish==CD_PAINT_PEARL && fpt_selected(&ep)!=NULL);
   hi=paint_node(&screen,0x9ba6d658u);cash=paint_node(&screen,0x0013c45eu);lock=paint_node(&screen,0x23a43844u);
   CK(hi && hi->visible && hi->wcolor.a>0);
   CK(cash && cash->visible && cash->wcolor.a>0);
   CK(lock && (!lock->visible || lock->wcolor.a==0));
   gv_screen_free(&screen);
  }
  ug_assets_close(&assets);
 }
 printf("fe_paint_test: %d checks, %d failures\n",checks,fails);return fails?1:0;
}

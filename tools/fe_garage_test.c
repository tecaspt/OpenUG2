#include "fe_garage.h"
#include "fe_screen.h"
#include "fe_profile.h"
#include "career.h"
#include <unistd.h>
#include <sys/stat.h>
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
static void test_parts_binding(void) {
 UgFngObject objects[18]={0};UgNode nodes[18]={0};GvScreen s={0};GuiCarousel car;GvCarousel v;
 s.loaded=1;s.scene.n=18;s.scene.nodes=nodes;
 const uint32_t hashes[]={0xef8bb088,0x6c9e933e,0x42adb44c,0x688a1551,0x3fbb7a4e,0x444969fd,0x444969fe};
 for(int i=0;i<7;i++){objects[i].guid=100+i;objects[i].name_hash=hashes[i];objects[i].type=UG_OBJ_IMAGE;}
 objects[0].guid=0xe2958;objects[0].pos[0]=12;objects[0].pos[1]=34;
 const uint32_t ids[GC_MAX]={0xe2a4f,0xe534f,0xe534a,0xe5345,0xe5340,0xe533b,0xe5336,0xe5331,0xe532c,0xe5327};
 for(int i=0;i<GC_MAX;i++){objects[7+i].guid=ids[i];objects[7+i].name_hash=0x87257585;objects[7+i].type=UG_OBJ_IMAGE;}
 for(int i=0;i<18;i++)nodes[i].obj=&objects[i];
 gc_init(&car,GC_RAIL_PAUSE);assert(gv_carousel_bind_parts(&v,&s,&car)&&v.nslots==10);
 objects[0].guid=1;assert(!gv_carousel_bind_parts(&v,&s,&car));objects[0].guid=0xe2958;
 objects[7].res_index=1;assert(!gv_carousel_bind_parts(&v,&s,&car));objects[7].res_index=0;
 objects[8].guid=objects[7].guid;assert(!gv_carousel_bind_parts(&v,&s,&car));
}
static void test_rims(void) {
 GarageCatalog *cat=calloc(1,sizeof *cat);GarageRims *rims=calloc(1,sizeof *rims);assert(cat&&rims);
 strcpy(cat->car,"SYNTH");rims->count=3;
 strcpy(rims->options[0].brand,"ALPHA");rims->options[0].style=1;
 strcpy(rims->options[1].brand,"BETA");rims->options[1].style=2;
 strcpy(rims->options[2].brand,"BETA");rims->options[2].style=3;
 GarageConfig cfg={0};strcpy(cfg.rim_brand,"BETA");cfg.rim_style=3;
 FeGarage *g=feg_create("");assert(g&&feg_use_catalog(g,cat,&cfg)&&feg_use_rims(g,rims));
 rims->options[2].style=2;assert(!feg_use_rims(g,rims));rims->options[2].style=3;
 assert(feg_input(g,FES_IN_ACCEPT)==1&&feg_page(g)==FEG_SLOTS);
 assert(feg_input(g,FES_IN_ACCEPT)==1&&feg_page(g)==FEG_BRANDS);
 assert(feg_input(g,FES_IN_ACCEPT)==1&&feg_page(g)==FEG_RIMS);
 feg_advance(g,1);GarageRequest r;assert(feg_take(g,&r)&&!strcmp(r.config.rim_brand,"BETA")&&r.config.rim_style==3);
 feg_ack(g,r.serial,1,NULL);assert(feg_input(g,FES_IN_LEFT)==0);feg_advance(g,1);
 assert(feg_take(g,&r)&&r.config.rim_style==2);feg_ack(g,r.serial,1,NULL);
 assert(feg_input(g,FES_IN_BACK)==0);assert(feg_take(g,&r)&&r.action==GAR_RESTORE&&r.config.rim_style==3);
 feg_ack(g,r.serial,1,NULL);assert(feg_advance(g,0)&&feg_page(g)==FEG_BRANDS);
 assert(feg_input(g,FES_IN_LEFT)==0);assert(feg_input(g,FES_IN_ACCEPT)==1&&feg_page(g)==FEG_RIMS);
 feg_advance(g,1);assert(feg_take(g,&r)&&!strcmp(r.config.rim_brand,"ALPHA"));feg_ack(g,r.serial,1,NULL);
 assert(feg_input(g,FES_IN_ACCEPT)==0);assert(feg_take(g,&r)&&r.action==GAR_KEEP);feg_ack(g,r.serial,1,NULL);
 assert(feg_advance(g,0)&&feg_page(g)==FEG_SLOTS);
 assert(feg_input(g,FES_IN_ACCEPT)==1&&feg_page(g)==FEG_BRANDS);
 assert(feg_input(g,FES_IN_ACCEPT)==1&&feg_page(g)==FEG_RIMS);feg_advance(g,1);
 assert(feg_take(g,&r)&&!strcmp(r.config.rim_brand,"ALPHA"));feg_ack(g,r.serial,1,NULL);
 assert(feg_input(g,FES_IN_BACK)==0);assert(feg_take(g,&r)&&r.action==GAR_RESTORE);feg_ack(g,r.serial,1,NULL);
 assert(feg_advance(g,0)&&feg_page(g)==FEG_BRANDS);assert(feg_input(g,FES_IN_BACK)==0);
 assert(feg_take(g,&r)&&r.action==GAR_RESTORE&&!strcmp(r.config.rim_brand,"ALPHA"));feg_ack(g,r.serial,1,NULL);
 assert(feg_advance(g,0)&&feg_page(g)==FEG_SLOTS);
 feg_destroy(g);free(rims);free(cat);
}
static size_t read_fixture(const char *path,unsigned char *bytes,size_t cap) {
 FILE *f=fopen(path,"rb");assert(f);size_t n=fread(bytes,1,cap,f);assert(!ferror(f)&&feof(f));assert(!fclose(f));return n;
}
static void test_rename_carry(void) {
 char root[256]; snprintf(root,sizeof root,"%.200s/openug2-garage-profile-XXXXXX",getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");assert(mkdtemp(root));
 StRegStore reg;assert(st_reg_open_memory(&reg)==ST_OK);FeProfile *p=fep_create(root,&reg);assert(p);
 /* Another menu can create this profile after FE opened: retain its opaque bytes/bindings. */
 StProfile *external=malloc(sizeof *external);assert(external);st_profile_defaults(external,0);
 snprintf(external->name,sizeof external->name,"%s",p->value.name);external->raw[40000]=0x71;external->audio.master=.42f;
 assert(!p->persisted&&st_profile_save(root,external)==ST_OK&&fep_persist(p)==ST_OK);
 assert(p->persisted&&p->value.raw[40000]==0x71&&p->value.audio.master==.42f);
 assert(st_profile_delete(root,p->value.name)==ST_OK);free(external);
 assert(fep_new(p,"Original")==ST_OK);GarageConfig cfg={0},out={0};cfg.car.body_kit=1;
 strcpy(cfg.rim_brand,"NFSU");cfg.rim_style=2;
 assert(garage_save(root,"Original","SYNTH",&cfg)==ST_OK);
 cfg.car.body_kit=2;assert(garage_save(root,"Original","OTHER",&cfg)==ST_OK);
 char before[1200],after[1200],career[1200];unsigned char bytes[512],copy[512];
 snprintf(before,sizeof before,"%s/Original/%s",root,GARAGE_FILE_NAME);
 size_t n=read_fixture(before,bytes,sizeof bytes);
 snprintf(career,sizeof career,"%s/Original/%s",root,CR_FILE_NAME);
 FILE *f=fopen(career,"wb");assert(f&&fwrite("old",1,3,f)==3&&!fclose(f));
 char opaque[1200];snprintf(opaque,sizeof opaque,"%s/Original/future.dat",root);
 f=fopen(opaque,"wb");assert(f&&fwrite("opaque",1,6,f)==6&&!fclose(f));
 char subdir[1200];snprintf(subdir,sizeof subdir,"%s/Original/nonempty",root);assert(!mkdir(subdir,0700));
 assert(fep_rename(p,"Blocked")==ST_E_IO&&!strcmp(p->value.name,"Original"));
 assert(st_profile_status(root,"Original")==ST_OK&&st_profile_status(root,"Blocked")==ST_E_NOTFOUND);
 assert(!rmdir(subdir));assert(fep_rename(p,"Renamed")==ST_OK);
 snprintf(opaque,sizeof opaque,"%s/Renamed/future.dat",root);
 assert(read_fixture(opaque,copy,sizeof copy)==6&&!memcmp(copy,"opaque",6));
 snprintf(after,sizeof after,"%s/Renamed/%s",root,GARAGE_FILE_NAME);
 assert(read_fixture(after,copy,sizeof copy)==n&&!memcmp(bytes,copy,n));
 assert(garage_load(root,"Renamed","SYNTH",&out)==ST_OK&&out.car.body_kit==1&&out.rim_style==2);
 assert(garage_load(root,"Renamed","OTHER",&out)==ST_OK&&out.car.body_kit==2);
 snprintf(career,sizeof career,"%s/Renamed/%s",root,CR_FILE_NAME);
 assert(read_fixture(career,copy,sizeof copy)==3&&!memcmp(copy,"old",3));
 /* Rename is opaque: even corrupt/future saves must travel unchanged. */
 f=fopen(after,"wb");assert(f&&fwrite("future",1,6,f)==6&&!fclose(f));
 assert(fep_rename(p,"Opaque")==ST_OK);
 snprintf(after,sizeof after,"%s/Opaque/%s",root,GARAGE_FILE_NAME);
 assert(read_fixture(after,copy,sizeof copy)==6&&!memcmp(copy,"future",6));
 assert(garage_load(root,"Opaque","SYNTH",&out)!=ST_OK);
 /* Refuse an auxiliary symlink and preserve the old profile on failed copy. */
 assert(!unlink(after)&&!symlink("missing",after));
 assert(fep_rename(p,"Rejected")==ST_E_IO&&!strcmp(p->value.name,"Opaque"));
 assert(st_profile_status(root,"Opaque")==ST_OK&&st_profile_status(root,"Rejected")==ST_E_NOTFOUND);
 assert(!unlink(after));assert(st_profile_delete(root,"Opaque")==ST_OK);
 fep_destroy(p);st_reg_close(&reg);assert(!rmdir(root));
}
typedef struct SaveProbe {int calls,result;} SaveProbe;
static int probe_save(void *user,const char *car,const GarageRequest *request) {
 assert(request->slot==GARAGE_KIT && request->action==GAR_KEEP);
 SaveProbe *p=user;assert(!strcmp(car,"SYNTH")&&request->config.car.body_kit==1);p->calls++;return p->result;
}
static void test_save_recovery(void) {
 GarageCatalog *cat=calloc(1,sizeof *cat);assert(cat);strcpy(cat->car,"SYNTH");
 cat->menu[GARAGE_KIT].count=2;cat->menu[GARAGE_KIT].options[1].value=1;
 GarageConfig cfg={0};FeGarage *g=feg_create("");SaveProbe p={0,-2};GarageRequest r;
 assert(g&&feg_use_catalog(g,cat,&cfg)&&feg_set_save(g,probe_save,&p));
 assert(feg_input(g,FES_IN_ACCEPT)==1&&feg_input(g,FES_IN_ACCEPT)==1&&feg_busy(g));
 assert(!feg_set_save(g,NULL,NULL));feg_input(g,FES_IN_RIGHT);feg_advance(g,1);
 assert(feg_take(g,&r));feg_ack(g,r.serial,1,NULL);assert(!p.calls);
 feg_input(g,FES_IN_ACCEPT);assert(feg_take(g,&r)&&r.action==GAR_KEEP);
 uint32_t old=r.serial;assert(!feg_ack(g,r.serial+1,1,NULL));assert(!p.calls);
 assert(!feg_ack(g,r.serial,1,NULL));assert(p.calls==1&&feg_busy(g));
 assert(feg_take(g,&r)&&r.action==GAR_RESTORE&&!r.config.car.body_kit);
 assert(!feg_ack(g,r.serial,0,"synthetic GPU failure"));assert(strstr(feg_status(g),"Save Failed"));
 feg_input(g,FES_IN_BACK);assert(feg_take(g,&r)&&r.action==GAR_RESTORE);
 assert(feg_ack(g,r.serial,1,NULL));assert(feg_advance(g,0)&&feg_page(g)==FEG_SLOTS&&!feg_busy(g));
 assert(strstr(feg_status(g),"Save Failed"));
 /* A reset/new edit must not reuse a serial that can write another Keep. */
 assert(feg_use_catalog(g,cat,&cfg));p.result=0;
 assert(feg_input(g,FES_IN_ACCEPT)==1&&feg_input(g,FES_IN_ACCEPT)==1);
 feg_input(g,FES_IN_RIGHT);feg_input(g,FES_IN_ACCEPT);assert(feg_take(g,&r)&&r.serial!=old);
 assert(!feg_ack(g,old,1,NULL));assert(p.calls==1&&feg_busy(g));
 assert(feg_ack(g,r.serial,1,NULL));assert(p.calls==2&&feg_advance(g,0)&&!feg_busy(g));
 feg_destroy(g);free(cat);
}
static void test_shop_filter(void) {
 GarageCatalog *cat=calloc(1,sizeof *cat);assert(cat);strcpy(cat->car,"SYNTH");
 for(int i=0;i<GARAGE_SLOTS;i++){cat->menu[i].count=2;cat->menu[i].options[1].value=1;}
 GarageConfig cfg={0};FeGarage *g=feg_create("");GarageRequest r;
 assert(g&&feg_use_catalog(g,cat,&cfg));
 assert(feg_shop(g,5,(1u<<N2_PART_ENGINE)|(1u<<N2_PART_AUDIO)));
 assert(feg_page(g)==FEG_SLOTS&&feg_input(g,FES_IN_ACCEPT)==1);
 assert(!feg_shop(g,2,~0u)); /* filters cannot change during an edit */
 feg_input(g,FES_IN_RIGHT);feg_advance(g,1);assert(feg_take(g,&r));
 assert(r.config.car.parts[N2_PART_ENGINE]==1&&r.config.car.body_kit==0);
 feg_ack(g,r.serial,1,NULL);feg_input(g,FES_IN_ACCEPT);assert(feg_take(g,&r));
 feg_ack(g,r.serial,1,NULL);assert(feg_advance(g,0));
 assert(feg_input(g,FES_IN_BACK)==2); /* direct return to roam */
 assert(feg_shop(g,1,0)&&feg_page(g)==FEG_EMPTY);
 assert(feg_input(g,FES_IN_ACCEPT)==0&&feg_input(g,FES_IN_BACK)==2);
 assert(feg_shop(g,-1,0)&&feg_page(g)==FEG_HUB);
 feg_destroy(g);free(cat);
}
typedef struct VisualPurchase {
 CareerState *state;
 const CareerData *data;
 int fail, calls;
} VisualPurchase;

static int visual_buy(void *user,int group,unsigned slot,uint32_t key)
{
 VisualPurchase *purchase=user;
 purchase->calls++;
 return purchase->fail?CR_VIS_E_SAVE:cr_visual_buy(purchase->state,purchase->data,0,group,slot,key);
}

static void test_visual_navigation(void)
{
 static CareerData data;
 CareerState state;
 cr_new(&state,&data,"SYNTH");
 state.stage=1;
 state.bank=250;
 data.nshop=1;
 data.shop[0]=(CdShop){.type=CD_SHOP_SPECIALTY,.open_stage=1};
 data.nvisual_part=1;
 data.visual_part[0]=(CdVisualPart){.key=123,.slot=54,.level=1,.name="Red"};
 data.nulk=1;
 data.ulk[0]=(CdUnlock){.id=25,.l={{.type=CD_ULK_START,.b=200}}};
 VisualPurchase purchase={.state=&state,.data=&data};
 FeGarage *g=feg_create("");
 assert(g && feg_shop(g,CD_SHOP_SPECIALTY,0));
 feg_visual_shop(g,&state,&data,CR_VIS_SPECIALTY,visual_buy,&purchase);
 unsigned slot;
 uint32_t key;
 assert(feg_page(g)==FEG_VIS_MENU && !feg_visual_preview(g,&slot,&key));
 feg_input(g,FES_IN_RIGHT);
 assert(feg_input(g,FES_IN_ACCEPT)==1 && feg_page(g)==FEG_VIS_MENU);
 assert(feg_input(g,FES_IN_ACCEPT)==1 && feg_page(g)==FEG_VIS_PARTS);
 assert(feg_visual_preview(g,&slot,&key) && slot==154 && key==0);
 float fitted=-1,shown=-1;
 assert(feg_browser(g) && feg_rating(g,&fitted,&shown) && fitted==0 && shown==0);
 feg_input(g,6);
 assert(feg_visual_preview(g,&slot,&key) && slot==154 && key==123);
 assert(feg_rating(g,&fitted,&shown) && fitted==0 && !state.extra_visual[0][154]);
 feg_input(g,FES_IN_ACCEPT);
 feg_input(g,FES_IN_BACK);
 assert(purchase.calls==0 && state.bank==250);
 feg_input(g,FES_IN_ACCEPT);
 purchase.fail=1;
 feg_input(g,FES_IN_ACCEPT);
 assert(purchase.calls==1 && state.bank==250 && !state.extra_visual[0][154]);
 purchase.fail=0;
 feg_input(g,6);
 feg_input(g,FES_IN_ACCEPT);
 feg_input(g,FES_IN_ACCEPT);
 assert(purchase.calls==2 && state.bank==50 && state.extra_visual[0][154]==123);
 assert(feg_input(g,FES_IN_BACK)==1 && feg_page(g)==FEG_VIS_MENU);
 assert(feg_input(g,FES_IN_BACK)==1 && feg_page(g)==FEG_VIS_MENU);
 assert(feg_input(g,FES_IN_BACK)==2);
 feg_destroy(g);
}

static void test_career_stock_confirmation(int slot)
{
 static CareerData data;
 CareerState state;
 cr_new(&state,&data,"SYNTH");
 int hood=slot==N2_PART_HOOD;
 if(hood)state.extra_visual[0][CR_DECAL_FIRST]=123;
 state.bank=300;
 state.config[0].car.parts[slot]=3;
 data.nvisual_part=1;
 data.visual_part[0]=(CdVisualPart){.key=cd_hash(hood?"SYNTH_KIT01_HOOD":"SYNTH_KIT01_FRONT_BUMPER"),.level=1,.order=1};
 data.nulk=1;
 data.ulk[0]=(CdUnlock){.id=hood?11:18,.l={{.type=CD_ULK_START,.b=300}}};
 GarageCatalog *cat=calloc(1,sizeof *cat);assert(cat);
 strcpy(cat->car,"SYNTH");
 N2PartMenu *menu=&cat->menu[slot];
 menu->count=3;menu->options[0].value=0;menu->options[1].value=2;menu->options[2].value=3;
 FeGarage *g=feg_create("");GarageRequest r;int notice;
 assert(g && feg_use_catalog(g,cat,&state.config[0]));
 assert(feg_shop(g,CD_SHOP_BODY,1u<<slot));
 VisualPurchase purchase={.state=&state,.data=&data};
 feg_visual_shop(g,&state,&data,CR_VIS_BODY,visual_buy,&purchase);
 assert(feg_page(g)==FEG_VIS_MENU && feg_input(g,FES_IN_ACCEPT)==1 && feg_page(g)==FEG_PARTS);
 if(hood){assert(feg_question(g,&notice)==0x903854f0u && notice);feg_seen(g);}
 assert(feg_input(g,FES_IN_ACCEPT)==0);
 assert(feg_question(g,&notice)==0xda15d7e5u && notice);
 feg_seen(g);
 /* A new bumper asks to purchase. Returning to stock asks to install. */
 feg_input(g,5);feg_advance(g,1);
 assert(feg_take(g,&r) && r.action==GAR_PREVIEW && r.config.car.parts[slot]==2);
 feg_ack(g,r.serial,1,NULL);
 assert(feg_input(g,FES_IN_ACCEPT)==0);
 assert(feg_question(g,&notice)==0x44b7167fu && !notice);
 assert(feg_input(g,FES_IN_BACK)==0 && !feg_question(g,&notice) && !feg_take(g,&r));
 feg_input(g,5);feg_advance(g,1);
 assert(feg_take(g,&r) && r.action==GAR_PREVIEW && r.config.car.parts[slot]==0);
 feg_ack(g,r.serial,1,NULL);
 assert(feg_input(g,FES_IN_ACCEPT)==0);
 assert(feg_question(g,&notice)==0xf5ac2b2au && !notice && !feg_take(g,&r));
 assert(feg_input(g,FES_IN_BACK)==0 && !feg_question(g,&notice) && !feg_take(g,&r));
 assert(feg_input(g,FES_IN_ACCEPT)==0);
 assert(feg_question(g,&notice)==0xf5ac2b2au && !notice && !feg_take(g,&r));
 assert(feg_input(g,FES_IN_ACCEPT)==0);
 assert(feg_take(g,&r) && r.action==GAR_KEEP && r.config.car.parts[slot]==0);
 feg_ack(g,r.serial,1,NULL);
 feg_destroy(g);free(cat);
}

static void test_carbon_hood_entry(void)
{
 static CareerData data;
 memset(&data,0,sizeof data);
 CdVisualPart parts[]={
  {.key=cd_hash("SYNTH_STYLE01_HOOD_CF"),.slot=9,.level=1,.carbon=1,.order=1},
  {.key=cd_hash("SYNTH_STYLE02_HOOD_CF"),.slot=9,.level=1,.carbon=1,.order=2},
  {.key=cd_hash("SYNTH_STYLE03_HOOD"),.slot=9,.level=1,.variant=5,.order=3},
  {.key=cd_hash("HOOD_SYNTH_001"),.slot=50,.level=1,.variant=20,.texture_length=14},
  {.key=cd_hash("FLAME_005"),.slot=50,.level=1,.variant=8,.texture_length=9}
 };
 for(int i=0;i<5;i++) {int j=data.nvisual_part++;while(j && data.visual_part[j-1].key>parts[i].key){data.visual_part[j]=data.visual_part[j-1];j--;}data.visual_part[j]=parts[i];}
 data.nshop=1;data.shop[0]=(CdShop){.type=CD_SHOP_BODY,.open_stage=1};
 data.nulk=2;data.ulk[0]=(CdUnlock){.id=75,.l={{.type=CD_ULK_START,.b=100}}};
 data.ulk[1]=(CdUnlock){.id=34,.l={{.type=CD_ULK_START,.b=100}}};
 for(int mode=0;mode<6;mode++) {
  CareerState state;cr_new(&state,&data,"SYNTH");state.bank=500;
  if(mode==1)state.vinyl[0][0].design=cd_hash("FLAME_005");
  if(mode>=2 && mode!=3)state.vinyl[0][0].design=cd_hash("HOOD_SYNTH_001");
  if(mode==3 || mode==4)state.extra_visual[0][CR_DECAL_FIRST]=123;
  uint32_t vinyl=state.vinyl[0][0].design;int notice;
  VisualPurchase purchase={.state=&state,.data=&data};FeGarage *g=feg_create("");
  assert(g && feg_shop(g,CD_SHOP_BODY,0));
  feg_visual_shop(g,&state,&data,mode==5?CR_VIS_SPECIALTY:CR_VIS_CARBON,visual_buy,&purchase);
  if(mode==5)assert(feg_visual_target(g,9));
  else assert(feg_input(g,FES_IN_ACCEPT)==1 && feg_page(g)==FEG_VIS_PARTS);
  uint32_t warning=mode==2?0xb3bbb11du:mode==3?0x903854f0u:mode==4?0x9796dfb4u:0;
  assert(feg_question(g,&notice)==warning && (!warning || notice));
  if(warning)feg_seen(g);
  assert(feg_input(g,FES_IN_BACK)==(mode==5?2:1));
  assert(!purchase.calls && state.bank==500 && state.vinyl[0][0].design==vinyl);
  if(mode!=5) {
   assert(feg_input(g,FES_IN_ACCEPT)==1);
   assert(feg_question(g,&notice)==warning && (!warning || notice));
   if(warning)feg_seen(g);
   assert(feg_input(g,FES_IN_ACCEPT)==0 && feg_question(g,&notice) && !notice);
   assert(feg_input(g,FES_IN_BACK)==0 && !feg_question(g,&notice));
   feg_input(g,6);
   assert(feg_input(g,FES_IN_ACCEPT)==0 && feg_question(g,&notice) && !notice);
   assert(feg_input(g,FES_IN_BACK)==0 && !purchase.calls && state.bank==500 && state.vinyl[0][0].design==vinyl);
  }
  feg_destroy(g);
 }
}

static void test_spinner_modes(void)
{
 static CareerData data;memset(&data,0,sizeof data);CareerState state;cr_new(&state,&data,"CIVIC");state.bank=1000;
 data.nstock_paint=1;data.stock_paint[0].car=cd_hash("CIVIC");data.stock_paint[0].outer_radius=24;
 data.nshop=1;data.shop[0]=(CdShop){.type=CD_SHOP_SPECIALTY,.open_stage=1};
 data.nulk=1;data.ulk[0]=(CdUnlock){.id=33,.l={{.type=CD_ULK_START,.b=200}}};
 CdRimIdentity identity[3];
 for(int i=0;i<3;i++) {
  assert(cd_rim_for_index(24,960+i,&identity[i]));
  CdVisualPart p={.key=identity[i].key,.group=cd_hash("SPINNER"),.slot=28,.level=1,
   .inner_radius=identity[i].inner,.outer_radius=24,.order=(uint16_t)i,.spinner=1,
   .model_a={1,2},.texture=3,.spinner_texture=4};
  snprintf(p.name,sizeof p.name,"Spinner");
  int j=data.nvisual_part++;while(j && data.visual_part[j-1].key>p.key){data.visual_part[j]=data.visual_part[j-1];j--;}data.visual_part[j]=p;
 }
 GarageRims *rows=calloc(1,sizeof *rows);CrRimBrands brands={0};assert(rows && cr_spinner_catalogue(&state,&data,rows,&brands) && rows->count==3);
 GarageCatalog *cat=calloc(1,sizeof *cat);assert(cat);strcpy(cat->car,"CIVIC");
 FeGarage *g=feg_create("");VisualPurchase purchase={.state=&state,.data=&data};GarageRequest req;int notice;unsigned slot;uint32_t key;
 assert(g && feg_use_catalog(g,cat,&state.config[0]) && feg_shop(g,CD_SHOP_SPECIALTY,1u<<GARAGE_RIM));
 feg_visual_shop(g,&state,&data,CR_VIS_SPECIALTY,visual_buy,&purchase);
 for(int i=0;i<7;i++)feg_input(g,FES_IN_RIGHT);
 assert(feg_input(g,FES_IN_ACCEPT)==1 && feg_page(g)==FEG_RIMS);
 feg_advance(g,1);assert(feg_take(g,&req) && req.action==GAR_PREVIEW && req.slot==GARAGE_RIM && req.config.rim_id==rows->options[0].rim_id);
 feg_ack(g,req.serial,1,NULL);
 assert(feg_visual_preview(g,&slot,&key) && slot==31 && key==identity[0].key);
 assert(feg_input(g,FES_IN_BACK)==0 && feg_take(g,&req) && req.action==GAR_RESTORE && req.slot==GARAGE_RIM);
 feg_ack(g,req.serial,1,NULL);assert(feg_advance(g,0) && feg_page(g)==FEG_VIS_MENU);
 assert(feg_input(g,FES_IN_ACCEPT)==1 && feg_page(g)==FEG_RIMS);
 feg_advance(g,1);assert(feg_take(g,&req) && req.action==GAR_PREVIEW);feg_ack(g,req.serial,1,NULL);
 feg_input(g,6);feg_advance(g,1);assert(!feg_take(g,&req));
 assert(feg_input(g,FES_IN_ACCEPT)==0 && !feg_question(g,&notice));
 feg_input(g,6);feg_advance(g,1);assert(feg_take(g,&req) && req.config.rim_id==rows->options[1].rim_id);
 assert(feg_visual_preview(g,&slot,&key) && slot==31 && key==identity[0].key);
 feg_ack(g,req.serial,0,"Missing wheel texture");
 assert(feg_visual_preview(g,&slot,&key) && slot==31 && key==identity[0].key);
 feg_input(g,5);feg_input(g,6);feg_advance(g,1);
 assert(feg_take(g,&req) && req.config.rim_id==rows->options[1].rim_id);feg_ack(g,req.serial,1,NULL);
 assert(feg_visual_preview(g,&slot,&key) && slot==31 && key==identity[1].key);
 assert(feg_side_list(g) && !feg_browser(g));
 assert(feg_input(g,FES_IN_ACCEPT)==0 && feg_question(g,&notice) && !notice);
 assert(feg_input(g,FES_IN_BACK)==0 && !purchase.calls && state.bank==1000);
 assert(feg_input(g,FES_IN_ACCEPT)==0 && feg_question(g,&notice) && !notice);
 assert(feg_input(g,FES_IN_ACCEPT)==0 && feg_take(g,&req) && req.action==GAR_KEEP && req.slot==GARAGE_RIM && req.config.rim_id==rows->options[1].rim_id);
 feg_ack(g,req.serial,0,"refused");assert(state.bank==1000 && !purchase.calls);
 feg_destroy(g);free(cat);free(rows);
}

static void test_career_rim_modes(void)
{
 static CareerData data;memset(&data,0,sizeof data);CareerState state;cr_new(&state,&data,"CIVIC");state.bank=1000;
 data.nstock_paint=1;data.stock_paint[0].car=cd_hash("CIVIC");data.stock_paint[0].outer_radius=24;
 data.nshop=1;data.shop[0]=(CdShop){.type=CD_SHOP_BODY,.open_stage=1};
 data.nulk=1;data.ulk[0]=(CdUnlock){.id=13,.l={{.type=CD_ULK_START,.b=100}}};
 const char *names[]={"BBS_STYLE01_16_24","BBS_STYLE01_17_24","BBS_STYLE02_16_24"};
 for(int i=0;i<3;i++) {
  CdVisualPart p={.key=cd_hash(names[i]),.group=cd_hash("BBS"),.slot=28,.level=1,
   .inner_radius=i==1?17:16,.outer_radius=24,.order=(uint16_t)i,.model_a={1,0}};
  snprintf(p.name,sizeof p.name,"%s",i==2?"Second":i==1?"FIRST":"First");
  int j=data.nvisual_part++;while(j && data.visual_part[j-1].key>p.key){data.visual_part[j]=data.visual_part[j-1];j--;}data.visual_part[j]=p;
 }
 GarageRims *rims=calloc(1,sizeof *rims);CrRimBrands brands={0};assert(rims && cr_rim_catalogue(&state,&data,rims,&brands));
 int bbs=-1,empty=-1;for(int i=0;i<brands.count;i++) {
  int end=i+1<brands.count?brands.start[i+1]:rims->count;
  if(!strcmp(brands.name[i],"BBS"))bbs=i;
  if(end==brands.start[i] && empty<0)empty=i;
 }
 assert(bbs>=0 && empty>=0 && rims->count>=4);unsigned first=rims->options[brands.start[bbs]].rim_id;
 GarageCatalog *cat=calloc(1,sizeof *cat);assert(cat);strcpy(cat->car,"CIVIC");
 FeGarage *g=feg_create("");VisualPurchase purchase={.state=&state,.data=&data};GarageRequest req;int notice;
 assert(g && feg_use_catalog(g,cat,&state.config[0]) && feg_shop(g,CD_SHOP_BODY,1u<<GARAGE_RIM));
 feg_visual_shop(g,&state,&data,CR_VIS_BODY,visual_buy,&purchase);
 feg_input(g,FES_IN_RIGHT);assert(feg_input(g,FES_IN_ACCEPT)==1 && feg_page(g)==FEG_BRANDS);
 /* Stock is fitted initially; reach an empty brand and verify it cannot open. */
 for(int i=brands.count-1;i>empty;i--)feg_input(g,FES_IN_LEFT);
 assert(feg_input(g,FES_IN_ACCEPT)==0 && feg_page(g)==FEG_BRANDS);
 for(int i=empty;i<bbs;i++)feg_input(g,FES_IN_RIGHT);
 for(int i=empty;i>bbs;i--)feg_input(g,FES_IN_LEFT);
 assert(feg_input(g,FES_IN_ACCEPT)==1 && feg_page(g)==FEG_RIMS);
 unsigned slot=0;uint32_t key=9;
 state.extra_visual[0][31]=cd_hash("SPINNER_STYLE01_16_24");
 assert(!feg_visual_preview(g,&slot,&key));
 feg_advance(g,1);assert(feg_take(g,&req) && req.config.rim_id==first);
 assert(!feg_ack(g,req.serial+1,1,NULL));
 assert(!feg_visual_preview(g,&slot,&key));
 assert(!feg_ack(g,req.serial,0,"Missing wheel texture"));
 assert(!feg_visual_preview(g,&slot,&key));
 assert(feg_input(g,FES_IN_BACK)==0 && feg_take(g,&req) && req.action==GAR_RESTORE);
 assert(feg_ack(g,req.serial,1,NULL));
 assert(feg_advance(g,0)==1 && feg_page(g)==FEG_BRANDS && state.extra_visual[0][31]);
 assert(feg_input(g,FES_IN_ACCEPT)==1 && feg_page(g)==FEG_RIMS);
 feg_advance(g,1);assert(feg_take(g,&req) && req.config.rim_id==first);feg_ack(g,req.serial,1,NULL);
 assert(feg_visual_preview(g,&slot,&key) && slot==CR_VIS_LEGACY+GARAGE_RIM && !key);
 assert(!feg_side_list(g));
 feg_input(g,FES_IN_LEFT);feg_advance(g,1);assert(!feg_take(g,&req)); /* first style clamps */
 feg_input(g,6);feg_advance(g,1);assert(!feg_take(g,&req)); /* style mode ignores size input */
 assert(feg_input(g,FES_IN_ACCEPT)==0 && !feg_question(g,&notice));
 assert(feg_side_list(g) && !feg_browser(g));
 feg_input(g,6);feg_advance(g,1);assert(feg_take(g,&req) && req.config.rim_id!=first);feg_ack(g,req.serial,1,NULL);
 feg_input(g,FES_IN_RIGHT);feg_advance(g,1);assert(!feg_take(g,&req));
 assert(feg_input(g,FES_IN_BACK)==0);feg_advance(g,1);assert(feg_take(g,&req) && req.config.rim_id==first);feg_ack(g,req.serial,1,NULL);
 assert(!feg_side_list(g));
 feg_input(g,FES_IN_RIGHT);feg_advance(g,1);assert(feg_take(g,&req) && req.config.rim_id!=first);feg_ack(g,req.serial,1,NULL);
 assert(feg_input(g,FES_IN_ACCEPT)==0 && !feg_question(g,&notice));
 assert(feg_input(g,FES_IN_ACCEPT)==0 && feg_question(g,&notice) && !notice);
 assert(feg_input(g,FES_IN_BACK)==0 && !purchase.calls && state.bank==1000);
 assert(feg_input(g,FES_IN_ACCEPT)==0 && feg_question(g,&notice) && !notice);
 assert(feg_input(g,FES_IN_BACK)==0 && !purchase.calls && state.bank==1000);
 assert(feg_input(g,FES_IN_ACCEPT)==0 && feg_question(g,&notice) && !notice);
 assert(feg_input(g,FES_IN_ACCEPT)==0 && feg_take(g,&req) && req.action==GAR_KEEP);
 assert(req.config.rim_id==rims->options[brands.start[bbs]+2].rim_id);
 assert(cr_shop_install_part(&state,&data,0,&req.config,req.slot)==ST_OK && state.bank==900);
 assert(!state.extra_visual[0][31]);
 feg_ack(g,req.serial,1,NULL);
 assert(feg_advance(g,0)==1 && feg_page(g)==FEG_RIMS);
 assert(feg_input(g,FES_IN_BACK)==0 && feg_take(g,&req) && req.action==GAR_RESTORE);
 assert(req.config.rim_id==state.config[0].rim_id);
 feg_ack(g,req.serial,1,NULL);
 assert(feg_advance(g,0)==1 && feg_page(g)==FEG_BRANDS);
 assert(!feg_visual_preview(g,&slot,&key));
 assert(feg_input(g,FES_IN_ACCEPT)==1 && feg_page(g)==FEG_RIMS);
 feg_advance(g,1);
 assert(feg_take(g,&req) && req.config.rim_id==state.config[0].rim_id);
 feg_ack(g,req.serial,1,NULL);
 feg_destroy(g);free(cat);free(rims);
}

static void test_kit_preset_stock(int slot,const char *model)
{
 static CareerData data;
 CareerState state;
 cr_new(&state,&data,"SYNTH");
 state.config[0].car.body_kit=3;
 data.nvisual_part=1;
 data.visual_part[0]=(CdVisualPart){.key=cd_hash(model),.level=1,.order=1};
 GarageCatalog *cat=calloc(1,sizeof *cat);assert(cat);
 strcpy(cat->car,"SYNTH");
 cat->menu[slot].count=3;
 cat->menu[slot].options[1].value=1;
 cat->menu[slot].options[2].value=4;
 FeGarage *g=feg_create("");GarageRequest r;int notice;
 assert(g && feg_use_catalog(g,cat,&state.config[0]) && feg_shop(g,CD_SHOP_BODY,1u<<slot));
 VisualPurchase purchase={.state=&state,.data=&data};
 feg_visual_shop(g,&state,&data,CR_VIS_BODY,visual_buy,&purchase);
 assert(feg_input(g,FES_IN_ACCEPT)==1 && feg_page(g)==FEG_PARTS);
 assert(feg_input(g,FES_IN_ACCEPT)==0 && feg_question(g,&notice)==0xda15d7e5u && notice);
 feg_seen(g);
 feg_input(g,5);feg_advance(g,1);
 assert(feg_take(g,&r) && r.action==GAR_PREVIEW && r.config.car.parts[slot]==1 && r.config.car.body_kit==3);
 feg_ack(g,r.serial,1,NULL);
 assert(feg_input(g,FES_IN_ACCEPT)==0 && feg_question(g,&notice)==0xf5ac2b2au && !notice);
 assert(feg_input(g,FES_IN_ACCEPT)==0 && feg_take(g,&r) && r.action==GAR_KEEP);
 assert(r.slot==slot && r.config.car.parts[slot]==1 && r.config.car.body_kit==3);
 feg_ack(g,r.serial,1,NULL);
 feg_destroy(g);free(cat);
}

static void test_covered_hood_preview(void)
{
 static CareerData data;
 CareerState state;
 cr_new(&state,&data,"SYNTH");
 uint32_t carbon=cd_hash("SYNTH_STYLE02_HOOD_CF");
 data.nvisual_part=1;
 data.visual_part[0]=(CdVisualPart){.key=carbon,.slot=9,.level=1,.carbon=1};
 assert(cr_install_visual_part(&state,&data,9,carbon)==ST_OK);
 GarageCatalog *cat=calloc(1,sizeof *cat);assert(cat);
 strcpy(cat->car,"SYNTH");
 state.config[0].car.hood_style=2;
 cat->menu[N2_PART_HOOD].count=3;
 cat->menu[N2_PART_HOOD].options[1].value=1;
 cat->menu[N2_PART_HOOD].options[2].value=102;
 FeGarage *g=feg_create("");GarageRequest r;
 assert(g && feg_use_catalog(g,cat,&state.config[0]) && feg_shop(g,CD_SHOP_BODY,1u<<N2_PART_HOOD));
 VisualPurchase purchase={.state=&state,.data=&data};
 feg_visual_shop(g,&state,&data,CR_VIS_BODY,visual_buy,&purchase);
 assert(feg_input(g,FES_IN_ACCEPT)==1 && feg_page(g)==FEG_PARTS);
 unsigned slot;uint32_t key;int notice;
 assert(feg_visual_preview(g,&slot,&key) && slot==CR_VIS_LEGACY+N2_PART_HOOD && !key);
 feg_advance(g,1);
 assert(feg_take(g,&r) && r.action==GAR_PREVIEW && r.slot==N2_PART_HOOD);
 assert(r.config.car.parts[N2_PART_HOOD]==1 && r.config.car.hood_style==2);
 feg_ack(g,r.serial,1,NULL);
 assert(feg_input(g,FES_IN_ACCEPT)==0 && feg_question(g,&notice)==0xf5ac2b2au && !notice);
 assert(feg_input(g,FES_IN_BACK)==0 && !feg_take(g,&r));
 /* A refused preview must never install the preceding row on confirmation. */
 feg_input(g,6);feg_advance(g,1);
 assert(feg_take(g,&r) && r.action==GAR_PREVIEW && r.config.car.parts[N2_PART_HOOD]==102);
 feg_ack(g,r.serial,0,"preview refused");
 assert(feg_input(g,FES_IN_ACCEPT)==0 && feg_question(g,&notice)==0xf5ac2b2au && !notice);
 assert(feg_input(g,FES_IN_ACCEPT)==0 && feg_take(g,&r) && r.action==GAR_KEEP);
 assert(r.slot==N2_PART_HOOD && r.config.car.parts[N2_PART_HOOD]==102);
 feg_ack(g,r.serial,0,"part refused");
 assert(feg_input(g,FES_IN_BACK)==0 && feg_take(g,&r) && r.action==GAR_RESTORE && r.slot==N2_PART_HOOD);
 assert(r.config.car.parts[N2_PART_HOOD]==0 && r.config.car.hood_style==2);
 feg_ack(g,r.serial,1,NULL);
 assert(feg_advance(g,0) && !purchase.calls && state.extra_visual[0][9]==carbon);
 feg_destroy(g);free(cat);
}

static void test_split_hood_filter(void)
{
 static CareerData data;
 uint32_t split=cd_hash("SYNTH_STYLE01_HOOD"),ordinary=cd_hash("SYNTH_STYLE02_HOOD");
 data.nvisual_part=2;
 data.visual_part[split>ordinary]=(CdVisualPart){.key=split,.slot=9,.variant=5,.level=1,.order=1};
 data.visual_part[ordinary>split]=(CdVisualPart){.key=ordinary,.level=1,.order=2};
 data.nulk=1;data.ulk[0]=(CdUnlock){.id=11,.l={{.type=CD_ULK_START,.b=100}}};
 GarageCatalog *cat=calloc(1,sizeof *cat);assert(cat);strcpy(cat->car,"SYNTH");
 N2PartMenu *menu=&cat->menu[N2_PART_HOOD];
 menu->count=3;menu->options[0].value=1;menu->options[1].value=102;menu->options[2].value=103;
 for(int legacy=0;legacy<2;legacy++) {
  CareerState state;cr_new(&state,&data,"SYNTH");state.bank=200;
  state.config[0].car.parts[N2_PART_HOOD]=legacy?102:1;
  FeGarage *g=feg_create("");GarageRequest r;
  assert(g && feg_use_catalog(g,cat,&state.config[0]) && feg_shop(g,CD_SHOP_BODY,1u<<N2_PART_HOOD));
  VisualPurchase purchase={.state=&state,.data=&data};
  feg_visual_shop(g,&state,&data,CR_VIS_BODY,visual_buy,&purchase);
  assert(feg_input(g,FES_IN_ACCEPT)==1 && feg_page(g)==FEG_PARTS);
  if(legacy) {
   feg_advance(g,1);
   assert(feg_take(g,&r) && r.action==GAR_PREVIEW && r.config.car.parts[N2_PART_HOOD]==1);
   feg_ack(g,r.serial,1,NULL);
  }
  feg_input(g,6);feg_advance(g,1);
  assert(feg_take(g,&r) && r.action==GAR_PREVIEW && r.config.car.parts[N2_PART_HOOD]==103);
  feg_ack(g,r.serial,1,NULL);
  feg_input(g,6);feg_advance(g,1);assert(!feg_take(g,&r));
  assert(feg_input(g,FES_IN_BACK)==0 && feg_take(g,&r) && r.action==GAR_RESTORE);
  assert(r.config.car.parts[N2_PART_HOOD]==(legacy?102:1));
  feg_ack(g,r.serial,1,NULL);feg_destroy(g);
 }
 free(cat);
}

int main(void){
 test_spinner_modes();
 test_career_rim_modes();
 test_carbon_hood_entry();
 test_split_hood_filter();
 test_covered_hood_preview();
 test_career_stock_confirmation(N2_PART_FRONT);
 test_career_stock_confirmation(N2_PART_HOOD);
 test_kit_preset_stock(N2_PART_FRONT,"SYNTH_KIT03_FRONT_BUMPER");
 test_kit_preset_stock(N2_PART_REAR,"SYNTH_KIT03_REAR_BUMPER");
 test_kit_preset_stock(N2_PART_SKIRT,"SYNTH_KIT03_SKIRT");
 test_visual_navigation();
 test_save_recovery();
 test_rename_carry();
 test_rims();
 test_shop_filter();
 test_parts_binding();
 GarageCatalog *cat=calloc(1,sizeof *cat);assert(cat);strcpy(cat->car,"SYNTH");
 cat->menu[GARAGE_KIT].count=20;for(int i=0;i<20;i++){cat->menu[GARAGE_KIT].options[i].value=i;snprintf(cat->menu[GARAGE_KIT].options[i].label,48,"Synthetic %d",i);}
 GarageConfig cfg={0};FeGarage *g=feg_create("");assert(g&&feg_use_catalog(g,cat,&cfg));
 assert(feg_page(g)==FEG_HUB);assert(feg_input(g,FES_IN_RIGHT)==0);
 assert(feg_input(g,FES_IN_ACCEPT)==1&&feg_page(g)==FEG_SLOTS);
 assert(feg_input(g,FES_IN_ACCEPT)==1&&feg_page(g)==FEG_PARTS);
 for(int i=0;i<18;i++)feg_input(g,FES_IN_RIGHT);
 feg_advance(g,1);GarageRequest r;assert(feg_take(g,&r)&&r.config.car.body_kit==18);
 assert(feg_input(g,FES_IN_BACK)==0);feg_ack(g,r.serial,1,NULL);assert(feg_take(g,&r)&&r.action==GAR_RESTORE&&!r.config.car.body_kit);
 feg_ack(g,r.serial,1,NULL);assert(feg_advance(g,0)==1&&feg_page(g)==FEG_SLOTS);
 assert(feg_input(g,FES_IN_BACK)==1&&feg_page(g)==FEG_HUB);assert(feg_input(g,FES_IN_BACK)==2);
 cat->menu[0].count=257;assert(!feg_use_catalog(g,cat,&cfg));
 feg_destroy(g);free(cat);puts("fe_garage_test: PASS (navigation/large catalogue/debounce/host ack/restore/bounds)");return 0;
}

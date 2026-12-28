#include "fe_worldmap.h"
#include "fe_screen.h"
#include "fe_binding.h"
#include "gui_view.h"
#include "hud_minimap.h"
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <float.h>

static int valid_projection(const FeMapProjection *p) {
 return p && isfinite(p->origin_x) && isfinite(p->origin_y) && isfinite(p->extent) && p->extent>0 &&
  isfinite(p->cx)&&isfinite(p->cy)&&isfinite(p->a)&&isfinite(p->b)&&isfinite(p->c)&&isfinite(p->d)&&
  isfinite((double)p->a*p->d-(double)p->b*p->c) && fabs((double)p->a*p->d-(double)p->b*p->c)>1e-12;
}
int fwm_project(const FeMapProjection *p,double x,double y,float *ox,float *oy) {
 if(!valid_projection(p)||!ox||!oy||!isfinite(x)||!isfinite(y))return 0;
 double u=(x-p->origin_x)/p->extent-.5,v=(p->origin_y-y)/p->extent-.5;
 double xx=p->cx+p->a*u+p->c*v,yy=p->cy+p->b*u+p->d*v;
 if(!isfinite(xx)||!isfinite(yy)||fabs(xx)>FLT_MAX||fabs(yy)>FLT_MAX)return 0;
 *ox=(float)xx;*oy=(float)yy;return 1;
}
int fwm_unproject(const FeMapProjection *p,float x,float y,double *ox,double *oy) {
 if(!valid_projection(p)||!ox||!oy||!isfinite(x)||!isfinite(y))return 0;
 double det=(double)p->a*p->d-(double)p->b*p->c,dx=x-p->cx,dy=y-p->cy;
 double u=(p->d*dx-p->c*dy)/det+.5,v=(-p->b*dx+p->a*dy)/det+.5;
 double xx=p->origin_x+u*p->extent,yy=p->origin_y-v*p->extent;
 if(!isfinite(xx)||!isfinite(yy))return 0;
 *ox=xx;*oy=yy;return 1;
}
int fwm_zone_contains(const float p[4][2],float x,float y) {
 if(!p || !isfinite(x) || !isfinite(y))return 0;
 for(int i=0;i<4;i++)if(!isfinite(p[i][0]) || !isfinite(p[i][1]))return 0;
 int inside=0;
 for(int i=0,j=3;i<4;j=i++) {
  float xi=p[i][0],yi=p[i][1],xj=p[j][0],yj=p[j][1];
  if((yi>y)!=(yj>y) && x<(xj-xi)*(y-yi)/(yj-yi)+xi)inside=!inside;
 }
 return inside;
}
static int visible(const FeMapProjection *p,double x,double y) {
 double u=(x-p->origin_x)/p->extent,v=(p->origin_y-y)/p->extent;
 return valid_projection(p)&&isfinite(u)&&isfinite(v)&&u>=0&&u<=1&&v>=0&&v<=1;
}
void fwm_open(FeWorldMap *m,const FeMapIcon *in,int n,float x,float y,float heading) {
 if(!m)return;
 struct FeWorldMapView *view=m->view;FeMapProjection p=m->projection;
 memset(m,0,sizeof *m);m->view=view;m->projection=p;m->selected=-1;
 m->player_x=x;m->player_y=y;m->heading=heading;
 if(!in||n<0)n=0;
 if(n>FWM_MAX_ICONS)n=FWM_MAX_ICONS;
 double best=HUGE_VAL;
 for(int i=0;i<n && m->n<FWM_MAX_ICONS;i++) {
  FeMapIcon q=in[i];if(!isfinite(q.x)||!isfinite(q.y)||(q.kind!=FWM_ICON_EVENT&&q.kind!=FWM_ICON_SHOP))continue;
  int j=m->n++;m->icon[j]=q;double dx=(double)q.x-x,dy=(double)q.y-y,dist=dx*dx+dy*dy;
  if(m->selected<0||dist<best){m->selected=j;best=dist;}
 }
}
int fwm_hit(const FeWorldMap *m,float x,float y,float radius) {
 if(!m||!isfinite(x)||!isfinite(y)||!isfinite(radius)||radius<0)return -1;
 double wx,wy;if(!fwm_unproject(&m->projection,x,y,&wx,&wy)||!visible(&m->projection,wx,wy))return -1;
 int best=-1;double bd=(double)radius*radius;
 for(int i=0;i<m->n;i++){float xx,yy;if(!visible(&m->projection,m->icon[i].x,m->icon[i].y)||!fwm_project(&m->projection,m->icon[i].x,m->icon[i].y,&xx,&yy))continue;
  double dx=(double)xx-x,dy=(double)yy-y,d=dx*dx+dy*dy;if(d<=bd&&(best<0||d<bd)){best=i;bd=d;}}
 return best;
}
int fwm_select(FeWorldMap *m,int i){if(!m||i<0||i>=m->n)return 0;m->selected=i;return 1;}
int fwm_touch_select(FeWorldMap *m,float x,float y,float radius) {
 int hit=fwm_hit(m,x,y,radius);
 if(hit<0)return -1;
 int start=hit;
 if(m->selected>=0 && m->selected<m->n &&
    m->icon[m->selected].x==m->icon[hit].x && m->icon[m->selected].y==m->icon[hit].y)
  start=(m->selected+1)%m->n;
 for(int j=0;j<m->n;j++) {
  int i=(start+j)%m->n;
  if(m->icon[i].x==m->icon[hit].x && m->icon[i].y==m->icon[hit].y) {
   m->selected=i;return i;
  }
 }
 return -1;
}
int fwm_input(FeWorldMap *m,int in,FeMapDestination *out) {
 if(in==FES_IN_BACK)return FWM_EV_LEAVE;
 if(!m)return FWM_EV_NONE;
 if(in==FWM_IN_NEXT || in==FWM_IN_PREVIOUS) {
  int step=in==FWM_IN_NEXT?1:-1;
  for(int j=1;j<=m->n;j++) {
   int base=m->selected>=0?m->selected:(step>0?-1:0);
   int i=(base+step*j+m->n)%m->n;
   if(visible(&m->projection,m->icon[i].x,m->icon[i].y)){m->selected=i;break;}
  }
  return FWM_EV_NONE;
 }
 if(in==FES_IN_ACCEPT){if(m->selected<0||m->selected>=m->n||!out)return FWM_EV_NONE;FeMapIcon *q=&m->icon[m->selected];if(!visible(&m->projection,q->x,q->y))return FWM_EV_NONE;*out=(FeMapDestination){q->x,q->y,q->kind,q->id};return FWM_EV_CONFIRM;}
 if(in!=FES_IN_LEFT&&in!=FES_IN_RIGHT&&in!=5&&in!=6)return FWM_EV_NONE;
 if(m->selected<0||m->selected>=m->n)return FWM_EV_NONE;
 float sx,sy;if(!fwm_project(&m->projection,m->icon[m->selected].x,m->icon[m->selected].y,&sx,&sy))return FWM_EV_NONE;
 int best=-1;double bd=HUGE_VAL;
 for(int i=0;i<m->n;i++){float x,y;if(i==m->selected||!visible(&m->projection,m->icon[i].x,m->icon[i].y)||!fwm_project(&m->projection,m->icon[i].x,m->icon[i].y,&x,&y))continue;
  double dx=x-sx,dy=y-sy,forward=in==FES_IN_LEFT?-dx:in==FES_IN_RIGHT?dx:in==5?-dy:dy;
  if(forward<=0)continue;
  double d=dx*dx+dy*dy, perpendicular=(in==FES_IN_LEFT||in==FES_IN_RIGHT)?dy:dx;
  double score=d*(1+4*perpendicular*perpendicular/(forward*forward));
  if(score<bd){best=i;bd=score;}}
 if(best>=0)m->selected=best;
 return FWM_EV_NONE;
}

struct FeWorldMapView { UgBuf buffers[2]; int nbuf; int map,mini,highlight,car,mini_node,highlight_node,pulse_node,accept_node; };
typedef struct MapRead { int count,bad; double x,y,extent; } MapRead;
static uint32_t rd32(const unsigned char *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static float rdf(const unsigned char *p){uint32_t v=rd32(p);float f;memcpy(&f,&v,4);return f;}
static int metadata(void *u,const UgChunkRef *c){
 MapRead *r=u;if(c->id!=0x34201u)return 0;if(c->size%296){r->bad=1;return 1;}
 for(size_t i=0;i<c->size;i+=296){const unsigned char *p=c->payload+i;if(rd32(p+140)==4000){r->count++;r->x=rdf(p+172);r->y=rdf(p+176);r->extent=rdf(p+180);}}
 return 1;
}
typedef struct PackRead {UgTexLib lib;int failed;} PackRead;
static int pack_chunk(void *u,const UgChunkRef *c){PackRead *p=u;if(c->id!=0xb3300000u)return 0;char err[160];if(!ug_texpack_parse(&p->lib,c,err,sizeof err))p->failed=1;return 1;}
static int add_pack(FeWorldMap *m,UgAssets *a,const char *name){
 struct FeWorldMapView *v=m->view;if(v->nbuf>=2)return 0;
 char path[768],err[160];snprintf(path,sizeof path,"%s/%s",a->dir,name);UgBuf data={0};
 if(!ug_bundle_read(path,&data,err,sizeof err))return 0;
 PackRead p={0};ug_texlib_init(&p.lib);int ok=ug_chunks_walk(data.data,data.len,pack_chunk,&p,err,sizeof err);
 if(ok&&!p.failed&&p.lib.n){int total=a->tex.n+p.lib.n;UgTexture *t=realloc(a->tex.t,(size_t)total*sizeof *t);
  if(t){a->tex.t=t;a->tex.cap=total;for(int i=0;i<p.lib.n;i++){a->tex.t[a->tex.n++]=p.lib.t[i];snprintf(a->tex.t[a->tex.n-1].source,sizeof a->tex.t[0].source,"%.639s",path);}p.lib.n=0;v->buffers[v->nbuf++]=data;data=(UgBuf){0};ug_texlib_index(&a->tex);}else ok=0;
 }else ok=0;ug_texlib_free(&p.lib);ug_buf_free(&data);return ok;
}
/* UI_InGame_WorldMap.fng object names (fng_dump). */
#define WM_MAP 0x90fe80f3u      /* Track4000_map.tga, 352.75 square at (116,6) */
#define WM_ICON 0x2c225880u     /* Minimap_Icon_Circuit.tga 10x10 template */
#define WM_SELECTOR 0x4f649313u /* Minimap_GPS_Selector.tga 50x50 */
#define WM_SELECTOR_2 0x4f649314u
static int find_name(GvScreen *s,uint32_t h){for(int i=0;i<s->scene.n;i++)if(s->scene.nodes[i].obj->name_hash==h)return i;return -1;}
static int fail(FeWorldMap *m,GvScreen *s,const char *msg){snprintf(m->status,sizeof m->status,"%s",msg);if(s)snprintf(s->status,sizeof s->status,"%s",msg);return 0;}
int fwm_bind(FeWorldMap *m,GvScreen *s,UgAssets *a){
 if(!m||!s||!a)return 0;
 if(!isfinite(m->player_x)||!isfinite(m->player_y)||!isfinite(m->heading))return fail(m,s,"world map player pose invalid");
 if(!m->view){m->view=calloc(1,sizeof *m->view);if(!m->view)return fail(m,s,"world map allocation failed");}
 /* Retail opens the driving map as UI_InGame_WorldMap.fng (GlobalB): the in-game
  * action handler at 0x606895 pushes the package string at 0x799ea4 through 0x555e80.
  * UI_CareerWorldMap.fng (0x790d4c, pushed at 0x4af720) is the front-end career menu map. */
 if(!gv_screen_load(s,a,"UI_InGame_WorldMap.fng")){snprintf(m->status,sizeof m->status,"%s",s->status);return 0;}
 char path[768],err[160];UgBuf data={0};MapRead r={0};snprintf(path,sizeof path,"%s/GLOBAL/GLOBALB.BUN",a->dir);
 if(!ug_bundle_read(path,&data,err,sizeof err))return fail(m,s,"world map TrackInfo GLOBALB unavailable");
 int ok=ug_chunks_walk(data.data,data.len,metadata,&r,err,sizeof err);ug_buf_free(&data);
 if(!ok||r.bad||r.count!=1||!isfinite(r.x)||!isfinite(r.y)||!isfinite(r.extent)||r.extent<=0)return fail(m,s,"world map TrackInfo 4000 invalid or ambiguous");
 m->projection.origin_x=r.x;m->projection.origin_y=r.y;m->projection.extent=r.extent;
 struct FeWorldMapView *v=m->view;
 v->map=gv_texture(a,ug_hash_upper("TRACKMAP4000"));if(!v->map){if(!add_pack(m,a,"TRACKS/TRACKMAP4000.BIN"))return fail(m,s,"world map TRACKMAP4000 pack unavailable");v->map=gv_texture(a,ug_hash_upper("TRACKMAP4000"));}
 v->mini=ug_assets_texture_for(a,"U2_mini_icon.tga")+1;v->highlight=ug_assets_texture_for(a,"U2_mini_icon_highlight.tga")+1;
 v->car=ug_assets_texture_for(a,"Minimap_Icon_Car.tga")+1;
 if(!v->car){
  if(!add_pack(m,a,"GLOBAL/InGameCommon.lzc") && !add_pack(m,a,"GLOBAL/InGameCommon.bun"))
   return fail(m,s,"world map player art GLOBAL/InGameCommon unavailable");
  v->car=ug_assets_texture_for(a,"Minimap_Icon_Car.tga")+1;
 }
 if(!v->map||!v->mini||!v->highlight||!v->car) {
  fprintf(stderr,"world map retail texture unavailable (map=%d mini=%d highlight=%d player=%d)\n",v->map,v->mini,v->highlight,v->car);
  return fail(m,s,gv_text(a,0xc1ed97cfu,"Load Failed"));
 }
 int ids[]={v->map,v->mini,v->highlight,v->car};for(unsigned i=0;i<4;i++)if(!ug_texlib_pixels(&a->tex,ids[i]-1))return fail(m,s,"world map required retail texture undecodable");
 UgTexture *map=&a->tex.t[v->map-1];if(map->fmt==UG_PF_DXT3){int zero=1;size_t count=(size_t)map->w*map->h;for(size_t i=0;i<count;i++)if(map->rgba[4*i+3]){zero=0;break;}if(zero){for(size_t i=0;i<count;i++)map->rgba[4*i+3]=255;map->opaque_mips=1;}}
 int node=find_name(s,WM_MAP);if(node<0)return fail(m,s,"world map node missing");s->scene.nodes[node].tex_override=v->map;
 v->mini_node=find_name(s,WM_ICON);v->highlight_node=find_name(s,WM_SELECTOR);v->pulse_node=find_name(s,WM_SELECTOR_2);v->accept_node=-1;
 if(v->mini_node<0||v->highlight_node<0)return fail(m,s,"world map icon templates missing");
 /* The in-game package draws InGameCommon minimap art (selector, car, icons). */
 int sel=ug_assets_texture_for(a,"Minimap_GPS_Selector.tga")+1,icon=ug_assets_texture_for(a,"Minimap_Icon_Circuit.tga")+1;
 if(!sel||!icon)return fail(m,s,"world map InGameCommon minimap art unavailable");
 v->mini=icon;v->highlight=sel;
 for(int i=0;i<s->scene.n;i++){UgNode *q=&s->scene.nodes[i];if(q->tex)continue;
  if(q->obj->name_hash==0x4f649313u||q->obj->name_hash==0x4f649314u)q->tex_override=sel;
  else if(q->obj->name_hash==0x7e34c30fu||q->obj->name_hash==0x83f0594bu)q->tex_override=v->car;}
 /* Both rings follow the selection; their parking place is beside the 4:3 frame, which a wide screen shows. */
 s->scene.nodes[v->highlight_node].app_hidden=1;if(v->pulse_node>=0)s->scene.nodes[v->pulse_node].app_hidden=1;
 m->status[0]=0;return fwm_sync(m,s);
}
/* Category rows (retail 0x4ee46f-0x4ee5b6): all 14 authored slots are hidden (0x4ee480), then
 * one row is bound per category that has an entry, in first-occurrence order (dedup 0x4ee4e0,
 * slot advance 0x4ee585). DATA_A_n = filter tick (MINIMAP_ICON_TICK 0x62bc0dfc, 0x4969c3),
 * DATA_B_n = the category's indicator template texture+RGBA (0x4b0d53-0x4b0e5c),
 * DATA_C_n = the category name. The filter toggle itself is not ported (all enabled). */
static uint32_t category_template(uint32_t label){
 static const struct {const char *key;uint32_t tmpl;} t[]={
  {"QR_CIRCUIT",0x2c225881u},{"QR_SPRINT",0xf7ec30aeu},{"QR_DRAG",0x6e8333acu},{"QR_DRIFT",0xe24c8387u},
  {"QR_STREET_CROSS",0x19ef4e85u},{"QR_URL",0x79498f01u},{"MINIMAP_CARLOT",0x62451571u},{"MINIMAP_GARAGE",0x409c6eecu},
  {"MINIMAP_BODY",0x84c55e10u},{"MINIMAP_GRAPHICS",0xc11804c2u},{"MINIMAP_PERFORMANCE",0xb65634b8u}};
 for(unsigned i=0;i<sizeof t/sizeof t[0];i++)if(ug_hash_upper(t[i].key)==label)return t[i].tmpl;
 return label==0xa4e5ee6cu?0xa71e35f7u:0;
}
static void rows(FeWorldMap *m,GvScreen *s){
 char name[24];uint32_t seen[14];int nrow=0;
 for(int r=1;r<=14;r++)for(int c=0;c<4;c++){snprintf(name,sizeof name,"DATA_%c_%d","ABCD"[c],r);int i=find_name(s,ug_hash_upper(name));if(i>=0)s->scene.nodes[i].app_hidden=1;}
 /* Row bars are the top-level groups at the DATA_C_n heights; row 1 sits at y -113.
  * 0x4b0e70 runs Button_UnHighlight (0x78f70c) / Button_Highlight (0x78f720) on the list, the
  * first row highlighted (0x4ee5cc-0x4ee5d2). Every object that authors the script gets it. */
 uint32_t on=ug_hash_upper("Button_Highlight"),off=ug_hash_upper("Button_UnHighlight");
 for(int i=0;i<s->scene.n;i++){UgNode *q=&s->scene.nodes[i];int has=0;
  for(int k=0;k<q->obj->nscripts;k++)if(q->obj->scripts[k].id==on||q->obj->scripts[k].id==off)has=1;
  if(!has)continue;
  int top=i;while(s->scene.nodes[top].parent>=0)top=s->scene.nodes[top].parent;
  const UgFngObject *g=s->scene.nodes[top].obj;
  int first=g->type==UG_OBJ_GROUP&&g->pos[0]==-224.f&&g->pos[1]==-113.f;
  ug_scene_start_script(&s->scene,i,first?on:off);}
 int tick=gv_texture(s->assets,0x62bc0dfcu);
 for(int k=0;k<m->n&&nrow<14;k++){uint32_t key=m->icon[k].label_key;int dup=0;
  for(int j=0;j<nrow;j++)if(seen[j]==key)dup=1;
  if(dup||!key)continue;
  const char *label=ug_strtab_get(&s->assets->strings,key);int tmpl=find_name(s,category_template(key));
  if(!label||tmpl<0)continue;
  seen[nrow++]=key;
  snprintf(name,sizeof name,"DATA_C_%d",nrow);int t=find_name(s,ug_hash_upper(name));
  snprintf(name,sizeof name,"DATA_B_%d",nrow);int b=find_name(s,ug_hash_upper(name));
  snprintf(name,sizeof name,"DATA_A_%d",nrow);int a=find_name(s,ug_hash_upper(name));
  if(t>=0){s->scene.nodes[t].app_hidden=0;s->scene.nodes[t].text_override=label;}
  if(b>=0){UgNode *q=&s->scene.nodes[b];q->app_hidden=0;q->tex_override=s->scene.nodes[tmpl].tex>0?s->scene.nodes[tmpl].tex:ug_assets_texture_for(s->assets,m->icon[k].kind==FWM_ICON_SHOP?"Minimap_Icon_Safe_House.tga":"Minimap_Icon_Circuit.tga")+1;UgColor c0=s->scene.nodes[tmpl].obj->color;float c[4]={c0.r,c0.g,c0.b,c0.a};ug_scene_app_write(&s->scene,b,UG_P_COLOR,4,c);}
  if(a>=0&&tick>0){s->scene.nodes[a].app_hidden=0;s->scene.nodes[a].tex_override=tick;}
 }
}
int fwm_sync(FeWorldMap *m,GvScreen *s){
 if(!m||!m->view||!s||!s->loaded)return 0;
 int index=find_name(s,WM_MAP);if(index<0)return fail(m,s,"world map node missing");
 UgNode *n=&s->scene.nodes[index];float w=n->props.w[UG_P_SIZE],h=n->props.w[UG_P_SIZE+1];
 m->projection.cx=n->we;m->projection.cy=n->wf;m->projection.a=n->wa*w;m->projection.b=n->wb*w;m->projection.c=n->wc*h;m->projection.d=n->wd*h;
 if(!valid_projection(&m->projection))return fail(m,s,"world map node transform invalid");
 /* Authored template pools sit below the 480-line frame (y >= 270); the code-driven
  * "Event Handler" marker is never shown. */
 for(int i=0;i<s->scene.n;i++){UgNode *q=&s->scene.nodes[i];
  if((q->parent<0&&q->obj->pos[1]>=270.f)||q->obj->name_hash==0x47ff4e7cu)q->app_hidden=1;}
 rows(m,s);
 ug_scene_relayout(&s->scene);
 return 1;
}
/* Clip textured triangles to the map's affine frame. Original art/UVs are
 * interpolated at the border; no replacement geometry or icon art is introduced. */
static double clip_axis(const FeMapProjection *p, const UgVertex *v, int axis) {
 double det=(double)p->a*p->d-(double)p->b*p->c;
 double x=v->x-p->cx,y=v->y-p->cy;
 return axis ? (-p->b*x+p->a*y)/det : (p->d*x-p->c*y)/det;
}
static int clip_images(UgCanvas *cv,int first,const FeMapProjection *p) {
 if(cv->n==first)return ug_cv_visual_status(cv)==UG_VIS_OK;
 UgVertex result[64]; int written=0;
 for(int at=first;at+2<cv->n;at+=3) {
  UgVertex poly[12],next[12]; int count=3;
  memcpy(poly,cv->v+at,3*sizeof poly[0]);
  for(int edge=0;edge<4 && count;edge++) {
   int n=0,axis=edge/2; double bound=(edge&1)?.5:-.5;
   for(int i=0;i<count;i++) {
    UgVertex a=poly[i],b=poly[(i+1)%count];
    double av=clip_axis(p,&a,axis),bv=clip_axis(p,&b,axis);
    int ai=(edge&1)?av<=bound:av>=bound,bi=(edge&1)?bv<=bound:bv>=bound;
    if(ai)next[n++]=a;
    if(ai!=bi) {
     float t=(float)((bound-av)/(bv-av)); UgVertex v=a;
     v.x=a.x+t*(b.x-a.x);v.y=a.y+t*(b.y-a.y);
     v.lx=a.lx+t*(b.lx-a.lx);v.ly=a.ly+t*(b.ly-a.ly);
     next[n++]=v;
    }
   }
   count=n;memcpy(poly,next,(size_t)n*sizeof poly[0]);
  }
  for(int i=1;i+1<count;i++) {
   if(written+3>(int)(sizeof result/sizeof result[0]))return 0;
   result[written++]=poly[0];result[written++]=poly[i];result[written++]=poly[i+1];
  }
 }
 if(first+written>cv->cap) {
  int cap=first+written; UgVertex *grown=realloc(cv->v,(size_t)cap*sizeof *grown);
  if(!grown)return 0;
  cv->v=grown;cv->cap=cap;
 }
 memcpy(cv->v+first,result,(size_t)written*sizeof result[0]);cv->n=first+written;
 return 1;
}
static void selector_ring(const struct FeWorldMapView *v,const GvScreen *s,UgCanvas *cv,int node,float x,float y){
 if(node<0)return;
 const float *w=s->scene.nodes[node].props.w; /* current values of the ring's own animation */
 ug_cv_image_rect(cv,UG_RECT_C(x,y,w[UG_P_SIZE],w[UG_P_SIZE+1]),v->highlight,
  UG_RGBA(ug_clamp8(w[0]),ug_clamp8(w[1]),ug_clamp8(w[2]),ug_clamp8(w[3])));
}
int fwm_draw(FeWorldMap *m,GvScreen *s,UgCanvas *cv){
 if(!m||!m->view||!s||!cv||m->status[0]||!valid_projection(&m->projection))return 0;
 struct FeWorldMapView *v=m->view;
 const UgFngObject *mini=s->scene.nodes[v->mini_node].obj;
 for(int i=0;i<m->n;i++){FeMapIcon *q=&m->icon[i];float x,y;if(!visible(&m->projection,q->x,q->y)||!fwm_project(&m->projection,q->x,q->y,&x,&y))continue;
  unsigned char rgb[3];int type=q->kind==FWM_ICON_EVENT?HMI_EVENT:HMI_SHOP;if(!hud_minimap_tint(type,q->variant,rgb))hud_minimap_tint(type,0,rgb);
  int first=cv->n;
  if(i==m->selected){selector_ring(v,s,cv,v->highlight_node,x,y);selector_ring(v,s,cv,v->pulse_node,x,y);}
  ug_cv_image_rect(cv,UG_RECT_C(x,y,mini->size[0],mini->size[1]),v->mini,UG_RGBA(rgb[0],rgb[1],rgb[2],mini->color.a));
  if(!clip_images(cv,first,&m->projection))return fail(m,s,"world map icon clipping allocation failed");
 }
 float x,y;if(isfinite(m->heading)&&visible(&m->projection,m->player_x,m->player_y)&&fwm_project(&m->projection,m->player_x,m->player_y,&x,&y)){
  float dx=m->projection.a*cosf(m->heading)-m->projection.c*sinf(m->heading);
  float dy=m->projection.b*cosf(m->heading)-m->projection.d*sinf(m->heading);
  int first=cv->n;
  ug_cv_push(cv);ug_cv_translate(cv,x,y);ug_cv_rotate(cv,atan2f(dx,-dy));ug_cv_image_rect(cv,UG_RECT_C(0,0,16,16),v->car,UG_RGBA(48,207,48,255));ug_cv_pop(cv);
  if(!clip_images(cv,first,&m->projection))return fail(m,s,"world map player clipping allocation failed");
 }
 /* The shared PC view suppresses the console hint strip. Reuse its authored
  * Select Event text alone so the touch Accept target remains visible. */
 if(v->accept_node<0)return 1;
 UgNode hint=s->scene.nodes[v->accept_node];
 UgScene one=s->scene; UgCtx ui; int order=0;
 ug_ctx_init(&ui); one.nodes=&hint;one.n=1;one.order=&order;
 hint.visible=1;hint.wcolor=hint.obj->color;hint.scene=&one;hint.index=0;hint.parent=-1;
 ug_scene_draw(&one,&ui,cv);
 return 1;
}
void fwm_destroy(FeWorldMap *m){if(!m||!m->view)return;for(int i=0;i<m->view->nbuf;i++)ug_buf_free(&m->view->buffers[i]);free(m->view);m->view=NULL;}

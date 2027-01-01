#include "data_path.h"
/* Independent native asset-driven HUD. All placement comes from package data. */
#include "hud.h"
#include "hud_asset.h"
#include "hud_host.h"
#include "hud_texture.h"
#include "hud_baseline.h"
#include "hud_race.h"
#include "hud_outcome.h"
#include "style_points.h"
#include "style_popup.h"
#include "hud_neighbourhood.h"
#include "ugui/ugui_codec.h"
#include "ugui/ugui_fng.h"
#include "ugui/ugui_assets.h"
#include "race.h"
#include "map_bake.h"
#include "tex_override.h"

enum { HUD_TEXT_BATCH = 64 };

/* One bake on the worker. event>0 is a race map, 0 the free-roam map. */
typedef struct {
 SDL_Thread *thread; SDL_atomic_t done; Uint32 begin;
 const MbLayers *layers;
 unsigned char *src,*rgb; int w,h,event,size,active,cached;
 float *route; int route_n,route_loop;   /* the racing line, copied: owned here */
 char cache[1100];    /* empty: no cache. cached: read this; otherwise write it */
} MapJob;
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "race_clock.h"
#include <strings.h>
#include <math.h>
#include <limits.h>
#include <float.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define PACK_COUNT 23
#define FONT_COUNT 64
typedef struct { const unsigned char *slots; uint32_t size; } Slots;
typedef struct { unsigned char *data; size_t len; N2Tpk tpk; Slots *slots; size_t slot_count; } Pack;
typedef struct { RhiTexture id; int w,h; unsigned char blend; } Texture;   /* blend: TPK record +0x56 */
/* atlas is the set 8 repacked glyph atlas (transparent one-texel gutter per
 * cell); cells[i] is glyph i's cell in it, inv_w/inv_h its texel size. With
 * cells NULL (repack failed) the original atlas and header sizes are used. */
typedef struct { HaFont metrics; UgFace pairs; Texture atlas; HaGlyphCell *cells; float inv_w,inv_h; } Font;
/* The HUD's own shader parameters (std140); samplers: art on unit 0, silhouette
 * on unit 1. Field names match the uniforms in init_shader's GLSL. */
typedef struct HudParams {
 float tint[4];      /* @0  */
 float dialClip[4];  /* @16 */
 float halfSize[2];  /* @32 */
 float roads;        /* @40 */
 int32_t art, silhouette;   /* @44, @48 (sampler units) */
} HudParams;
static const RhiParamField hud_param_fields[] = {
 {"tint",       RHI_PARAM_VEC4,  offsetof(HudParams, tint),       1},
 {"dialClip",   RHI_PARAM_VEC4,  offsetof(HudParams, dialClip),   1},
 {"halfSize",   RHI_PARAM_VEC2,  offsetof(HudParams, halfSize),   1},
 {"roads",      RHI_PARAM_FLOAT, offsetof(HudParams, roads),      1},
 {"art",        RHI_PARAM_INT,   offsetof(HudParams, art),        1},
 {"silhouette", RHI_PARAM_INT,   offsetof(HudParams, silhouette), 1},
};
static const RhiParamLayout hud_param_layout = {
 hud_param_fields, sizeof hud_param_fields / sizeof hud_param_fields[0],
 sizeof(HudParams), "HudParams"
};
typedef struct {
 UgPlayer player;
 UgProps props;
} HudAnimation;

struct Hud {
#ifdef HUD_TEST_HOOKS
 unsigned test_single_glyph,test_draws;
#endif
 HudBaseline *auxiliary;
 HaPackage package;
 UgFngPackage script_package;
 HudAnimation drag_pulse,drag_redline,drag_caption;
 HudAnimation drift_gain,drift_bank,drift_total_label;
 int drift_points;
 int split_node,lap_title,lap_text;   /* SplitTimeText, Lap_Time_Title, Lap_Time_Text */
 HudAnimation split_animation;
 HudAnimation neighbourhood;
 int neighbourhood_node;
 HudAnimation lead;                 /* Out_Run_Message */
 HudAnimation result;
 int result_visible;
 double result_clock;
 HudAnimation satellite_status, satellite_selector[3], satellite_dish_ring[3];
 int satellite_dish,satellite_heading,satellite_message,satellite_ring[3],satellite_back[3];
 double satellite_clock;
 int lead_node,lead_serial;
 double lead_clock;
 int neighbourhood_visible;
 uint32_t neighbourhood_shown;
 const char *neighbourhood_text;
 double neighbourhood_clock;
 unsigned drag_shift_seen;
 const char *drag_caption_text;
 int drag_overrev_caption;
 HudStyleScript style_scripts[2];
 double script_clock;
 int drag_overrev;
 HudStyleQueue style_queue;
 StylePopupQueue popup_queue;
 int popup_generic,generic_row;
 double generic_at;
 int popup_nodes[2], popup_active;
 HudPopupKind popup_kind;
 StyleConfig style_config;
 int popup_row;
 uint32_t popup_language;
 double popup_started;
 HudAccidentChain accident_chain;
 int popup_score, popup_multiplier;
 int popup_phase, popup_crash, popup_instant, popup_drawn; /* HudPopupPhase */
 double popup_phase_start, popup_last_update;
 HudAnimation popup_animation[2];
 /* hud_init fills own_packs and points `packs` at it; a split view points `packs` at
    the owner's array instead, because reading a bundle is const. Everything in a
    borrowed array belongs to the owner, which owns only its own_packs. */
 Pack own_packs[PACK_COUNT], *packs;
 Font fonts[FONT_COUNT]; size_t font_count;
 Texture *textures;
 RhiShader hud_shader; HudParams *hud_params;   /* the shader + its parameter block */
 RhiPipeline tri_pipe, line_pipe, add_pipe;               /* quads/markers; map route lines (width 2) */
 RhiBuffer vbo, ibo, line_ibo;                  /* streamed verts; quad + line-strip index sets */
 int speed,gear,needle,unit,mapnode,masknode,north,player,border,gauge_root;
 struct { int node,skin,scale; Texture texture; } skin_cache[256]; size_t skin_cache_count;
 HaMapFrame pick_frame; unsigned char *mask_alpha; int mask_width,mask_height;
 int layout_mode,layout_ready,race_nodes[HR_FIELD_COUNT];
 int leaderboard_root, leaderboard_data[4], leaderboard_rank[4], leaderboard_back[4];
 HudAnimation leaderboard_animation[4][2];
 HudRaceGaps leaderboard_gaps;
 int drift_angle_left,drift_angle_right,drift_angle_compact;
 int drift_turbo_fill,drift_turbo_lines,drift_turbo_dial,drift_turbo_red[2];
 char *data_root;
 int race_map_event;
 Texture race_map;
 const N2Scene *bake_scene; const float *bake_nav; const int *bake_start,*bake_list;
 int bake_nnav,bake_size,map_sync,want_city,cache_off;
 MbLayers layers;
 MapJob job,pending,city_pending;  /* job runs on the worker; the others wait, src owned */
 int job_busy;
 Texture city_map;   /* baked, optional; replaces TRACKMAP4000 */
 double race_map_origin[3];
 double origin[3], city_map_scale, race_map_scale; int track_ok,preview,skin; char missing[1024]; unsigned reported,resolved,drawn;
 /* M11 split screen: -1 keeps every 1P path. See hud_split_package / hud_set_split /
    hud_init_view. `borrows` marks a view whose resources belong to `borrowed_from`. */
 int split_slot,split_outrun;
 int player2,split_map;
 Hud *borrowed_from; unsigned char borrows;
 UgStrTab language; int localized,korean;
 /* Capture-amendment targets resolved by the C3-8 key rule, and settings. */
 HudSettings settings;
 int bank_value,bank_label,bank_backing,bank_ok;
 int widget_backing,widget_dpad,widget_highlight,widget_up,widget_icon,widget_centre,widget_mail,widget_ok;
 Texture engage_icons[14]; unsigned engage_attempted;
 int nos_backing,nos_alpha,shift_icon,glow_node; HaShiftPhase shift_phase;
 Texture centre_texture;
 /* M9: pooled minimap icon nodes per HMI_* kind (first node using the art), and the
    data-backed nodes drawn on host state. -1 = not in this package. */
 int icon_node[HMI_GPS+1],wrongway,box_laps,getaway_backing,getaway_lines,getaway_bar,getaway_meters,getaway_value,tach_nos,drag_nos_reserve,nos_mask;
 float text_offset[2];
 int tint_on; unsigned char tint_rgba[4]; float clip[4];
 /* Project widescreen policy: per node, the classification centre (logical x) of its
    top-level group, computed once at load; NaN = the group is never moved. */
 double *group_cx;
};
static void diagnostic(Hud*h,const char*s){if(!h)return;if(!strstr(h->missing,s)){size_t n=strlen(h->missing);if(n+strlen(s)+2<sizeof h->missing)snprintf(h->missing+n,sizeof h->missing-n,"%s%s",n?"; ":"",s);fprintf(stderr,"HUD: %s\n",s);}}
static unsigned char *readfile(const char*root,const char*relative,size_t*n){char path[4096];if(snprintf(path,sizeof path,"%s/%s",root,relative)>=(int)sizeof path)return NULL;FILE*f=n2_data_fopen(path, "rb");if(!f)return NULL;if(fseek(f,0,SEEK_END)){fclose(f);return NULL;}long z=ftell(f);if(z<0||z>256*1024*1024||fseek(f,0,SEEK_SET)){fclose(f);return NULL;}unsigned char*d=malloc(z?(size_t)z:1);if(!d){fclose(f);return NULL;}if(fread(d,1,(size_t)z,f)!=(size_t)z){free(d);fclose(f);return NULL;}fclose(f);*n=(size_t)z;return d;}
static RhiTexture upload(N2Tex*t){RhiTexture id=upload_tex(t);render_texture_clamp_linear(id);return id;}
static void catalog(Pack*p,const unsigned char*d,size_t n,unsigned depth){
 if(depth>HA_DEPTH)return;
 for(size_t at=0;at<n;){if(n-at<8)return;uint32_t type=n2_u32(d+at);size_t z=n2_u32(d+at+4);if(z>n-at-8)return;
 if(type==0x33310003u){if(z%24==0&&p->slot_count<HA_LIMIT){Slots*next=realloc(p->slots,(p->slot_count+1)*sizeof *next);if(next){p->slots=next;p->slots[p->slot_count++]=(Slots){d+at+8,(uint32_t)z};}}}
 else if((type&0x80000000u)&&type!=0xb3320000u)catalog(p,d+at+8,z,depth+1);
 at+=8+z;}
}
static int slot_present(const Slots*s,uint32_t key){for(size_t i=0;i<s->size;i+=24)if(n2_u32(s->slots+i)==key)return 1;return 0;}
static void retain_mask(Hud*h,uint32_t key,const N2Tex*t){if(key!=ha_texture_hash("Minimap_Mask.tga"))return;size_t n=(size_t)t->w*t->h;unsigned char*a=malloc(n);if(!a)return;if(t->alpha)memcpy(a,t->alpha,n);else memset(a,255,n);free(h->mask_alpha);h->mask_alpha=a;h->mask_width=t->w;h->mask_height=t->h;}
/* Decoded pixels for `key` from packs [first,last): 1 with t->rgb (and
 * t->alpha, NULL meaning opaque) owned by the caller. */
static int decode_key(Hud*h,uint32_t key,int first,int last,N2Tex*t){
 int present=0;
 for(int i=first;i<last;i++){Pack*p=h->packs+i;if(!p->data)continue;HaPixels pixels;
  int decoded=ha_texture_find(p->data,p->len,key,&pixels);
  if(decoded==1){memset(t,0,sizeof *t);t->w=(int)pixels.width;t->h=(int)pixels.height;size_t count=(size_t)t->w*t->h;t->rgb=malloc(count*3);t->alpha=malloc(count);if(t->rgb&&t->alpha){for(size_t j=0;j<count;j++){memcpy(t->rgb+j*3,pixels.rgba+j*4,3);t->alpha[j]=pixels.rgba[j*4+3];}free(pixels.rgba);return 1;}free(t->rgb);free(t->alpha);free(pixels.rgba);}
  else if(decoded<0){present=1;if(decoded==-2)continue;}
  for(size_t j=0;j<p->slot_count;j++)if(slot_present(p->slots+j,key)){
   present=1;
   if(n2_load_car_tex_from_slots(p->data,(long)p->len,p->slots[j].slots,p->slots[j].size,key,t)){free(t->dxt);t->dxt=NULL;return 1;}
  }
  if(n2_tpk_decode(p->data,(long)p->len,p->tpk,key,t)){free(t->dxt);t->dxt=NULL;return 1;}
 }
 if(present)diagnostic(h,"texture catalog entry present but decode unsupported or failed");
 return 0;
}
static Texture lookup(Hud*h,uint32_t key,int first,int last){
 Texture out={0};N2Tex t;if(!decode_key(h,key,first,last,&t))return out;
 out.id=upload(&t);out.w=t.w;out.h=t.h;out.blend=t.blend;if(out.id.id)retain_mask(h,key,&t);else out.w=out.h=0;free(t.rgb);free(t.alpha);return out;
}
/* Set 8 G6 item 2: the font atlas is repacked so every glyph cell has a
 * transparent one-texel gutter; sampled GL_LINEAR with GL_CLAMP_TO_EDGE, the
 * texels just outside a cell then read alpha 0 whatever the original atlas
 * neighbours or edge hold. On failure the original atlas is used as is. */
static void font_atlas(Hud*h,Font*f){
 N2Tex t;f->inv_w=f->metrics.inv_w;f->inv_h=f->metrics.inv_h;
 if(!decode_key(h,ha_hash(f->metrics.texture),0,7,&t)){diagnostic(h,"original font atlas missing");return;}
 size_t count=(size_t)t.w*t.h;unsigned char*rgba=malloc(count*4);HaGlyphAtlas a={0};
 if(rgba){for(size_t j=0;j<count;j++){memcpy(rgba+j*4,t.rgb+j*3,3);rgba[j*4+3]=t.alpha?t.alpha[j]:255;}}
 if(rgba&&ha_glyph_atlas(rgba,(unsigned)t.w,(unsigned)t.h,f->metrics.glyphs,f->metrics.count,&a)){
  N2Tex p;memset(&p,0,sizeof p);p.w=(int)a.width;p.h=(int)a.height;size_t n=(size_t)p.w*p.h;p.rgb=malloc(n*3);p.alpha=malloc(n);
  if(p.rgb&&p.alpha){for(size_t j=0;j<n;j++){memcpy(p.rgb+j*3,a.rgba+j*4,3);p.alpha[j]=a.rgba[j*4+3];}f->atlas.id=upload(&p);}
  if(f->atlas.id.id){f->atlas.w=p.w;f->atlas.h=p.h;f->cells=a.cells;a.cells=NULL;f->inv_w=1.0f/p.w;f->inv_h=1.0f/p.h;}
  free(p.rgb);free(p.alpha);ha_glyph_atlas_free(&a);
 }
 if(!f->atlas.id.id){diagnostic(h,"glyph atlas repack failed; sampling the original atlas");f->atlas.id=upload(&t);if(f->atlas.id.id){f->atlas.w=t.w;f->atlas.h=t.h;}else diagnostic(h,"original font atlas missing");}
 free(rgba);free(t.rgb);free(t.alpha);
}
static Texture named(Hud*h,const char*s,int first,int last){return lookup(h,ha_hash(s),first,last);}
static Texture engage_texture(Hud *h,int id){
 static const char *const names[14]={NULL,"SHOP_ICON_CRIB","SHOP_ICON_GRAPHIC","SHOP_ICON_BODY","SHOP_ICON_PERFORMANCE","SHOP_ICON_CAR_LOT","SHOP_ICON_INTERIORS",NULL,"MODE_ICON_CIRCUIT","MODE_ICON_SPRINT","MODE_ICON_DRAG","MODE_ICON_DRIFT","MODE_ICON_STREET_CROSS","MODE_ICON_U_RACING_LEAGUE"};
 Texture empty={0};
 if(id<=0 || id>=14 || !names[id])return empty;
 if(!(h->engage_attempted&(1u<<id))){h->engage_attempted|=1u<<id;h->engage_icons[id]=named(h,names[id],5,6);}
 return h->engage_icons[id];
}
void hud_engage_world(Hud *h,const RProg *rp,GpuMesh *quad,RhiPipeline pipe,
                      const float vp[16],const float pos[3],const float look[3],int id,float distance){
 if(!h || !rp || !rp->p || !quad || !pipe.id)return;
 Texture t=engage_texture(h,id);if(!t.id.id)return;
 float len=hypotf(look[0],look[1]);if(len<1e-5f)return;
 float rx=look[1]/len,ry=-look[0]/len;
 /* Camera-facing sign, kept square (icon aspect) and at a roughly constant angular size:
  * 2 m close up, growing with distance so it stays readable across the 120 m draw range. */
 float height=distance*.06f;if(height<2.0f)height=2.0f;if(height>7.0f)height=7.0f;
 float width=t.h>0?height*(float)t.w/(float)t.h:height;
 /* The uploaded art keeps its authored row order (v = 0 is the TOP of the icon), so the
  * billboard's up basis is -world Z: that maps the quad's v = 0 edge to the top of the
  * screen and the v = 1 edge to the bottom. The half-extent offsets centre the quad on
  * pos (the glass pipeline is double-sided, so the reversed winding draws either way). */
 float m[16]={rx*width,ry*width,0,0, 0,0,-height,0, 0,0,1,0,
              pos[0]-rx*width*.5f,pos[1]-ry*width*.5f,pos[2]+height*.5f,1};
 float mv[16];mat_mul(vp,m,mv);UG2Params saved=*rp->p;RhiStateSnapshot state;rhi_cmd_save_state(&state);
 ug2_copy(rp->p->uMVP,mv,16);rp->p->uUnlit=1;rp->p->uUseTex=1;rp->p->uTextureAlpha=1;
 rp->p->uAlpha=1;rp->p->uSoft=0;rp->p->uTex=0;rp->p->uVColor=0;
 rp->p->uAlphaTest=0;rp->p->uFogDensity=0;rp->p->uDecal=0;rp->p->uEmissiveTex=1;ug2_vec3(rp->p->uColor,1.0f,.72f,.18f);   /* white-on-alpha art, tinted to the HUD's orange */
 rhi_cmd_bind_pipeline(pipe);rhi_cmd_bind_texture(0,t.id);render_draw_gpumesh(quad);
 *rp->p=saved;rhi_cmd_restore_state(&state);
}

static int equalfont(const char*a,const char*b){size_t n=strlen(a),m=strlen(b);if(n>4&&!strcmp(a+n-4,".ffn"))n-=4;if(m>4&&!strcmp(b+m-4,".ffn"))m-=4;if(n!=m)return 0;for(size_t i=0;i<n;i++){unsigned char x=a[i],y=b[i];if(x>='A'&&x<='Z')x+=32;if(y>='A'&&y<='Z')y+=32;if(x!=y)return 0;}return 1;}
/* The HUD metrics reader uses the fixed glyph-table offset. Only pair those
 * metrics with a face that reads the same records. Invalid pair data leaves
 * the original font and its unkerned advances available. */
static void font_pairs(Font *f,const unsigned char *data,size_t size){
 if(size>=640 && n2_u32(data+512+20)==128 &&
    !ug_face_parse(&f->pairs,data,size,NULL,0))ug_face_free(&f->pairs);
}
static void metadata(Hud*h,const unsigned char*d,size_t n,unsigned depth){if(depth>HA_DEPTH){diagnostic(h,"archive depth limit");return;}for(size_t at=0;at<n;){if(n-at<8){diagnostic(h,"truncated archive");return;}uint32_t type=n2_u32(d+at);size_t z=n2_u32(d+at+4);if(z>n-at-8){diagnostic(h,"archive extent exceeds container");return;}const unsigned char*b=d+at+8;if(type==0x30201&&h->font_count<FONT_COUNT){Font*f=h->fonts+h->font_count;if(ha_font(b,z,&f->metrics)){font_pairs(f,b,z);font_atlas(h,f);h->font_count++;}else diagnostic(h,"unsupported font header; fallback required");}else if(type&0x80000000u)metadata(h,b,z,depth+1);at+=8+z;}}
/* TrackInfo supplies the texture origin, square world extent and view scale. */
static int track_map_info(const Pack *global, int event, double origin[3], double *scale) {
 if(!global->data)return 0;
 N2Leaf leaves[8];int count=0;
 n2_find_leaves(global->data,0,(long)global->len,0x34201u,leaves,&count,8);
 for(int i=0;i<count;i++){
  if(leaves[i].size%296)continue;
  const unsigned char *data=global->data+leaves[i].off;
  for(size_t at=0;at<leaves[i].size;at+=296){
   if(n2_u32(data+at+140)!=(uint32_t)event)continue;
   for(int k=0;k<3;k++){
    uint32_t bits=n2_u32(data+at+172+4*k);float value;
    memcpy(&value,&bits,sizeof value);origin[k]=value;
   }
   uint32_t bits=n2_u32(data+at+0xc0);
   float value;
   memcpy(&value,&bits,sizeof value);
   *scale=isfinite(value)&&value>0?value:0;
   return isfinite(origin[0])&&isfinite(origin[1])&&isfinite(origin[2])&&origin[2]>0;
  }
 }
 return 0;
}

static Texture upload_baked(unsigned char *rgb,int size){
 N2Tex baked;memset(&baked,0,sizeof baked);
 baked.w=size;baked.h=size;baked.rgb=rgb;
 RhiTexture id=upload_tex(&baked);
 free(rgb);
 if(!id.id)return (Texture){0};
 render_texture_clamp_edges(id);
 return (Texture){id,size,size,0};
}

/* An imported map from the override folder wins over any bake. It follows the
 * same detail setting: below it the retail image stays. */
static Texture imported_map(const Hud*h,const char*name,const HaPixels*pixels){
 if(h->bake_size<=0)return (Texture){0};
 N2Tex original;memset(&original,0,sizeof original);
 original.w=(int)pixels->width;original.h=(int)pixels->height;
 RhiTexture id=tex_override_upload(ha_hash(name),NULL,&original);
 if(!id.id)return (Texture){0};
 render_texture_clamp_edges(id);
 printf("map texture: %s imported\n",name);
 return (Texture){id,original.w,original.h,original.blend};
}

static int map_job_run(void*data){
 MapJob*job=data;
 if(job->cached)job->rgb=map_cache_read(job->cache,job->size);
 else{
  job->rgb=map_bake_from_layers(job->layers,job->src,job->w,job->h,job->event>0,job->route,job->route_n,job->route_loop);
  if(job->rgb&&job->cache[0])map_cache_write(job->cache,job->rgb,job->size);
 }
 SDL_AtomicSet(&job->done,1);
 return 0;
}

static void map_job_start(Hud*h,const MapJob*request){
 h->job=*request;
 h->job.layers=&h->layers;h->job.rgb=NULL;h->job.begin=SDL_GetTicks();
 SDL_AtomicSet(&h->job.done,0);
 h->job.thread=SDL_CreateThread(map_job_run,"map-bake",&h->job);
 h->job_busy=1;
 if(!h->job.thread)map_job_run(&h->job);   /* no thread available: still correct, just blocking */
}

/* The texture upload stays here: GL belongs to the main thread. */
static void map_job_finish(Hud*h){
 MapJob*job=&h->job;
 if(job->thread)SDL_WaitThread(job->thread,NULL);
 free(job->src);free(job->route);
 Uint32 worked=SDL_GetTicks()-job->begin,start=SDL_GetTicks();
 const char*how=job->cached?"loaded":"baked";
 if(job->cached&&!job->rgb){
  /* Damaged: drop it so the next run bakes afresh. Retail image for this session. */
  remove(job->cache);
  diagnostic(h,"map cache file unreadable; removed");
 }
 int keep=job->rgb&&(job->event?job->event==h->race_map_event:h->want_city);
 Texture t=keep?upload_baked(job->rgb,job->size):(Texture){0};
 if(!keep)free(job->rgb);
 if(t.id.id&&job->event){
  rhi_texture_destroy(h->race_map.id);h->race_map=t;
  printf("race map: event %d %dx%d %s in %u ms, upload %u ms\n",job->event,t.w,t.h,how,worked,SDL_GetTicks()-start);
 }else if(t.id.id){
  h->city_map=t;h->want_city=0;
  printf("city map: %dx%d %s in %u ms, upload %u ms\n",t.w,t.h,how,worked,SDL_GetTicks()-start);
 }
 h->job_busy=0;
}

static void map_job_drop(MapJob*job){free(job->src);free(job->route);memset(job,0,sizeof *job);}

/* Finish a done job, then start whatever waits. A race goes first; the free-roam
 * map keeps waiting behind it. */
static void map_jobs_pump(Hud*h,int wait){
 for(;;){
  if(h->job_busy&&(wait||SDL_AtomicGet(&h->job.done)))map_job_finish(h);
  if(h->job_busy)return;
  if(h->pending.active){map_job_start(h,&h->pending);memset(&h->pending,0,sizeof h->pending);}
  else if(h->city_pending.active){map_job_start(h,&h->city_pending);memset(&h->city_pending,0,sizeof h->city_pending);}
  if(!h->job_busy||!wait)return;
 }
}

/* Fill in where this map lives. Returns 1 when a finished copy is there. */
static int map_job_locate(Hud*h,MapJob*job,const char*name,const HaPixels*pixels){
 uint32_t hash=map_cache_hash(pixels->rgba,(size_t)pixels->width*pixels->height*4);
 job->size=h->bake_size;job->active=1;
 if(h->cache_off||!map_cache_path(job->cache,sizeof job->cache,h->data_root,name,job->size,hash)){
  job->cache[0]=0;return 0;
 }
 job->cached=map_cache_exists(job->cache);
 return job->cached;
}

static int map_layers_ready(Hud*h,const double frame[3]){
 if(map_bake_layers_match(&h->layers,frame,h->bake_size))return 1;
 if(h->job_busy)map_job_finish(h);   /* the worker reads these layers */
 map_bake_layers_free(&h->layers);
 Uint32 begin=SDL_GetTicks();
 if(!map_bake_layers(&h->layers,h->bake_scene,h->bake_nav,h->bake_nnav,h->bake_start,h->bake_list,frame,h->bake_size))return 0;
 printf("map layers: %dx%d in %u ms\n",h->bake_size,h->bake_size,SDL_GetTicks()-begin);
 return 1;
}

/* Takes pixels when it returns 1. City-wide race maps spend about 10 m on a
 * texel; the small ones are already as sharp as a baked map. */
static int queue_race_bake(Hud*h,int event,const char*name,HaPixels*pixels,const HudState*s){
 if(h->bake_size<=0||!h->bake_scene||h->race_map_origin[2]<MB_RACE_MIN_EXTENT)return 0;
 MapJob job;memset(&job,0,sizeof job);
 job.event=event;
 if(map_job_locate(h,&job,name,pixels)){map_job_drop(&h->pending);h->pending=job;return 0;}
 if(!map_layers_ready(h,h->race_map_origin))return 0;
 job.src=pixels->rgba;job.w=(int)pixels->width;job.h=(int)pixels->height;
 if(s->route_xy&&s->route_n>1){
  size_t bytes=(size_t)s->route_n*2*sizeof(float);
  job.route=malloc(bytes);
  if(job.route){memcpy(job.route,s->route_xy,bytes);job.route_n=s->route_n;job.route_loop=s->route_loop;}
 }
 map_job_drop(&h->pending);
 h->pending=job;
 return 1;
}

static void load_race_map(Hud *h, int event, const HudState *s) {
 if(h->race_map_event==event)return;
 rhi_texture_destroy(h->race_map.id);
 h->race_map=(Texture){0};
 h->race_map_event=event;
 h->race_map_scale=0;
 if(event<=0 || !h->data_root)return;

 char name[32],path[64];
 snprintf(name,sizeof name,"TRACKMAP%d",event);
 snprintf(path,sizeof path,"TRACKS/%s.BIN",name);
 size_t len=0;
 unsigned char *data=readfile(h->data_root,path,&len);
 HaPixels pixels;
 int track_ok=track_map_info(&h->packs[5],event,h->race_map_origin,&h->race_map_scale);
 if(!track_ok)h->race_map_scale=0;
 if(track_ok && data &&
    ha_texture_find(data,len,ha_hash(name),&pixels)==1){
  h->race_map=imported_map(h,name,&pixels);
  if(h->race_map.id.id){free(pixels.rgba);free(data);return;}
  RhiTexture id=rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,
     RHI_FORMAT_RGBA8,(int)pixels.width,(int)pixels.height,RHI_TEXTURE_SAMPLED});
  if(id.id && rhi_texture_upload(id,0,0,pixels.rgba,0)==RHI_OK){
   render_texture_clamp_linear(id);
   h->race_map=(Texture){id,(int)pixels.width,(int)pixels.height,0};
  }else rhi_texture_destroy(id);
  if(!queue_race_bake(h,event,name,&pixels,s))free(pixels.rgba);
 }
 free(data);
 if(!h->race_map.id.id){
  char message[96];
  snprintf(message,sizeof message,"%s unavailable; using route overlay",name);
  diagnostic(h,message);
 }
}

static int node_named(Hud*h,const char*s){uint32_t key=ha_hash(s);for(size_t i=0;i<h->package.count;i++)if(h->package.nodes[i].valid&&h->package.nodes[i].name==key)return (int)i;return -1;}
static int node_key(Hud*h,uint32_t key,uint32_t kind){
 int found=-1;for(size_t i=0;i<h->package.count;i++)if(h->package.nodes[i].name==key){
  if(found>=0){return -1;}found=(int)i;}
 return found>=0&&h->package.nodes[found].valid&&h->package.nodes[found].kind==kind?found:-1;
}
static int descendant(Hud*h,int i,int root){for(unsigned d=0;i>=0&&d<HA_DEPTH;d++,i=h->package.nodes[i].parent)if(i==root)return 1;return 0;}
static const char *resource_name(Hud*h,HaNode*n){return n->resource<h->package.resource_count?h->package.resources[n->resource].name:NULL;}
static int node_resource(Hud*h,const char*s){for(size_t i=0;i<h->package.count;i++){const char*r=resource_name(h,h->package.nodes+i);if(r&&!strcmp(r,s))return (int)i;}return -1;}
static int skin_resource(const char*r);
static int race_image(Hud*h,int i){
 const char*r=resource_name(h,h->package.nodes+i);if(!r)return 0;
 return !strcmp(r,"3rdperson_BoxCorner.tga")||(!strcmp(r,"3rdperson_BoxTime.tga")&&(h->layout_mode!=3||h->split_slot<0))||
   !strncmp(r,"Drag_Position_Backing_",22);
}
static int drift_panel_image(Hud *h,int i){
 if(h->layout_mode!=3 || h->split_slot>=0)return 0;
 uint32_t key=h->package.nodes[i].name;
 return key==0x8a210955u || key==0x11eb99d7u || key==0xa92f77e9u;
}
static int drag_gauge(Hud*h,int i){
 const char*r=resource_name(h,h->package.nodes+i);
 return h->layout_mode==2&&descendant(h,i,h->gauge_root)&&r&&!strncmp(r,"Drag_RPM_",9);
}
/* Project policy: widescreen HUD fitment (not original behaviour). Logical translation of the
 * top-level group containing node i under the selected policy at this viewport. */
static double fit_shift(const Hud*h,int i,int w,int ht){
 if(!h->group_cx||i<0||(size_t)i>=h->package.count)return 0;
 return ha_fit_translation(h->settings.fit_policy,w,ht,h->group_cx[i]);
}
/* Static eligibility for classification: geometry the standard path can draw (gauge, map, amendment
 * elements, readout text). Authoring sample items and event widgets are excluded. */
static int fit_eligible(Hud*h,int i){
 const HaNode*n=h->package.nodes+i;if(!n->valid||!n->appearance)return 0;
 if(descendant(h,i,h->leaderboard_root) &&
    ((n->name>=0x4183e0a1u && n->name<0x4183e0a5u) ||
     (n->name>=0x2af89fd7u && n->name<0x2af89fdbu) ||
     (n->name>=0xfa3d7b71u && n->name<0xfa3d7b75u) ||
     (n->name>=0x4fddd64cu && n->name<0x4fddd650u)))return 1;
 if(n->kind==HA_KIND_TEXT){for(int k=0;k<HR_FIELD_COUNT;k++)if(i==h->race_nodes[k])return 1;return i==h->split_node||i==h->lap_title||i==h->lap_text||i==h->drift_points||i==h->getaway_meters||i==h->getaway_value||i==h->speed||i==h->gear||i==h->unit||i==h->bank_label||i==h->bank_value;}
 if(n->kind!=HA_KIND_IMAGE)return 0;
 if(race_image(h,i)||drag_gauge(h,i)||drift_panel_image(h,i))return 1;
 if(i==h->drift_angle_left||i==h->drift_angle_right||i==h->drift_angle_compact||
    i==h->drift_turbo_fill||i==h->drift_turbo_lines||i==h->drift_turbo_dial||
    i==h->drift_turbo_red[0]||i==h->drift_turbo_red[1])return 1;
 const char*r=resource_name(h,(HaNode*)n);
 if(i==h->needle||i==h->mapnode||i==h->masknode||i==h->north||i==h->player||descendant(h,i,h->border))return 1;
 if(i==h->wrongway||i==h->box_laps||i==h->getaway_backing||i==h->getaway_lines||i==h->getaway_bar||i==h->tach_nos)return 1;
 if(i==h->bank_backing||i==h->widget_backing||i==h->widget_dpad||i==h->widget_highlight||i==h->widget_up||i==h->widget_icon||i==h->widget_centre||i==h->widget_mail||i==h->nos_backing||i==h->nos_alpha||i==h->shift_icon||i==h->glow_node)return 1;
 return descendant(h,i,h->gauge_root)&&r&&(skin_resource(r)||!strcmp(r,"3rdperson_rpmdial.tga")||!strcmp(r,"3rdperson_redline.tga"));
}
static void fit_classify(Hud*h){
 size_t count=h->package.count;if(!count)return;
 h->group_cx=malloc(count*sizeof *h->group_cx);double *lo=malloc(count*sizeof *lo),*hi=malloc(count*sizeof *hi);int *top=malloc(count*sizeof *top);
 if(!h->group_cx||!lo||!hi||!top){free(h->group_cx);h->group_cx=NULL;free(lo);free(hi);free(top);diagnostic(h,"widescreen group classification unavailable; no group moved");return;}
 for(size_t i=0;i<count;i++){h->group_cx[i]=NAN;lo[i]=INFINITY;hi[i]=-INFINITY;int a=(int)i;unsigned d=0;while(h->package.nodes[a].parent>=0&&d++<HA_DEPTH)a=h->package.nodes[a].parent;top[i]=a;}
 for(size_t i=0;i<count;i++){
  if(!fit_eligible(h,(int)i))continue;
  const HaNode*n=h->package.nodes+i;float c[4][3],z[3]={0};int pts=0;
  if(n->kind==HA_KIND_IMAGE){float hw=n->size[0]/2,hh=n->size[1]/2;float l[4][3]={{-hw,-hh,0},{hw,-hh,0},{hw,hh,0},{-hw,hh,0}};for(int j=0;j<4;j++)ha_point(&h->package,i,l[j],c[j],0);pts=4;}
  else{ha_point(&h->package,i,z,c[0],0);pts=1;}   /* text: its anchor point; extent depends on the live string */
  for(int j=0;j<pts;j++){if(!isfinite(c[j][0]))continue;int t=top[i];if(c[j][0]<lo[t])lo[t]=c[j][0];if(c[j][0]>hi[t])hi[t]=c[j][0];}
 }
 for(size_t i=0;i<count;i++){int t=top[i];h->group_cx[i]=lo[t]<=hi[t]?(lo[t]+hi[t])/2:NAN;}

 free(lo);free(hi);free(top);
}
static void init_shader(Hud*h){
#ifdef N2_GLES
 const char*prefix="precision mediump float;\n";
#else
 const char*prefix="#version 120\n";
#endif
 const char*vertex="attribute vec2 position;attribute vec2 sampleUV;attribute vec2 clipUV;varying vec2 uv;varying vec2 muv;varying vec2 ndc;void main(){uv=sampleUV;muv=clipUV;ndc=position;gl_Position=vec4(position,0.0,1.0);}";
 /* dialClip: centre (NDC), limit (radians), mode 0 off / 1 keep <= / 2 keep >=,
    with dial angle 0 straight down increasing screen-clockwise (C1-4). */
 const char*fragment="varying vec2 uv;varying vec2 muv;varying vec2 ndc;uniform sampler2D art;uniform sampler2D silhouette;uniform vec4 tint;uniform float roads;uniform vec4 dialClip;uniform vec2 halfSize;void main(){if(dialClip.w>0.5){vec2 d=(ndc-dialClip.xy)*halfSize;float a=atan(-d.x,-d.y);if(a<0.0)a+=6.28318531;if(dialClip.w<1.5){if(a>dialClip.z)discard;}else if(a<dialClip.z)discard;}if(roads>1.5&&(muv.x<0.0||muv.x>1.0||muv.y<0.0||muv.y>1.0))discard;vec4 c=roads==2.0?vec4(1.0):texture2D(art,uv);if(roads>2.5)c.a*=texture2D(silhouette,muv).a;else if(roads>0.5)c.a=texture2D(silhouette,muv).a;gl_FragColor=c*tint;}";
 char vs[1024],fs[2048];snprintf(vs,sizeof vs,"%s%s",prefix,vertex);snprintf(fs,sizeof fs,"%s%s",prefix,fragment);
 static const char*const attributes[]={"position","sampleUV","clipUV"};
 static const RhiParamLayout*const blocks[]={&hud_param_layout};
 h->hud_shader=rhi_shader_create(&(RhiShaderDesc){vs,fs,attributes,3,"hud",blocks,1});
 h->hud_params=(HudParams*)rhi_shader_params(h->hud_shader,0);
 if(!h->hud_params){diagnostic(h,"HUD shader unavailable");return;}
 h->hud_params->art=0;h->hud_params->silhouette=1;
 /* Translucent 2D: no depth, source-over alpha, no culling. Lines drawn at
    width 2 (the map route); triangles ignore line width. */
 RhiPipelineDesc pd;rhi_pipeline_desc_init(&pd);pd.shader=h->hud_shader;
 pd.vertex.attribs[0]=(RhiVertexAttrib){0,0,0,RHI_VERTEX_FLOAT2};
 pd.vertex.attribs[1]=(RhiVertexAttrib){1,0,8,RHI_VERTEX_FLOAT2};
 pd.vertex.attribs[2]=(RhiVertexAttrib){2,0,16,RHI_VERTEX_FLOAT2};
 pd.vertex.attrib_count=3;pd.vertex.stride[0]=24;
 pd.depth_test=0;pd.depth_write=0;pd.cull=RHI_CULL_NONE;
 pd.blend=1;pd.src_rgb=pd.src_alpha=RHI_BLEND_SRC_ALPHA;pd.dst_rgb=pd.dst_alpha=RHI_BLEND_ONE_MINUS_SRC_ALPHA;
 pd.primitive=RHI_PRIMITIVE_TRIANGLES;pd.line_width=1.0f;h->tri_pipe=rhi_pipeline_create(&pd);
 /* Retail blend switch 0x5bccbc (TPK byte +0x56, table 0x5bcf80): 2 = SRCALPHA/ONE (0x5bccf3),
    6 = DESTALPHA/ONE (0x5bcd06). Framebuffer alpha is left alone. */
 pd.dst_rgb=RHI_BLEND_ONE;pd.src_alpha=RHI_BLEND_ZERO;pd.dst_alpha=RHI_BLEND_ONE;h->add_pipe=rhi_pipeline_create(&pd);
 pd.src_alpha=RHI_BLEND_SRC_ALPHA;pd.dst_rgb=pd.dst_alpha=RHI_BLEND_ONE_MINUS_SRC_ALPHA;
 pd.primitive=RHI_PRIMITIVE_LINES;pd.line_width=2.0f;h->line_pipe=rhi_pipeline_create(&pd);
 /* Vertices are streamed per draw; index sets are constant. A quad is two
    triangles [0,1,2,0,2,3] (TRIANGLE_FAN of 4). A line strip of n points is
    n-1 segments [0,1,1,2,...]: one index pair per segment over the streamed
    points, so the vertices need no duplicating. */
 h->vbo=rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_VERTEX,RHI_UPDATE_STREAM,(size_t)(HA_LIMIT+1)*6*sizeof(float),NULL});
 uint16_t quad_idx[HUD_TEXT_BATCH*6];
 static const uint16_t quad_pattern[6]={0,1,2,0,2,3};
 for(unsigned k=0;k<HUD_TEXT_BATCH;k++)
  for(unsigned j=0;j<6;j++)quad_idx[k*6+j]=(uint16_t)(k*4+quad_pattern[j]);
 h->ibo=rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_INDEX,RHI_UPDATE_STATIC,sizeof quad_idx,quad_idx});
 uint16_t*strip=malloc((size_t)HA_LIMIT*2*sizeof *strip);
 if(strip){for(int i=0;i<HA_LIMIT;i++){strip[2*i]=(uint16_t)i;strip[2*i+1]=(uint16_t)(i+1);}
  h->line_ibo=rhi_buffer_create(&(RhiBufferDesc){RHI_BUFFER_INDEX,RHI_UPDATE_STATIC,(size_t)HA_LIMIT*2*sizeof *strip,strip});free(strip);}
 if(!h->tri_pipe.id||!h->add_pipe.id||!h->line_pipe.id||!h->vbo.id||!h->ibo.id||!h->line_ibo.id)diagnostic(h,"HUD pipeline setup failed");}
 /* M11: a split view borrows every resource hud_init loaded (packs, fonts, atlases,
   shader, pipelines, buffers, the baseline renderer, the engage and centre art) and
   owns only its layout, so the bottom half re-reads no bundle and re-uploads no
   texture. `packs` is shared because reading a bundle is const; `borrowed_from` stands
   for everything else and is what hud_free keeps, freeing only the view's layout and
   handle. The owner must outlive the view, and shared GL objects are sound only because
   draws stay sequential on the GL thread. */
static void release_layout(Hud*h);
Hud *hud_init_view(Hud *owner){
 if(!owner)return NULL;
 Hud *v=malloc(sizeof *v);
 if(!v){diagnostic(owner,"split HUD view allocation failed");return NULL;}
 memset(v,0,sizeof *v);
 v->generic_row=-1;
 v->borrowed_from=owner;v->borrows=1;
 v->packs=owner->packs;
 v->style_config=owner->style_config;
 v->language=owner->language;v->localized=owner->localized;v->korean=owner->korean;
 v->settings=owner->settings;
 v->track_ok=owner->track_ok;
 memcpy(v->origin,owner->origin,sizeof v->origin);
 v->city_map_scale=owner->city_map_scale;
 v->split_slot=-1;v->split_outrun=0;
 memcpy(v->fonts,owner->fonts,sizeof v->fonts);v->font_count=owner->font_count;
 v->hud_shader=owner->hud_shader;v->hud_params=owner->hud_params;
 v->tri_pipe=owner->tri_pipe;v->line_pipe=owner->line_pipe;v->add_pipe=owner->add_pipe;
 v->vbo=owner->vbo;v->ibo=owner->ibo;v->line_ibo=owner->line_ibo;
 v->centre_texture=owner->centre_texture;v->skin=owner->skin;v->data_root=owner->data_root;
 release_layout(v);   /* every node index to "none" */
 v->layout_mode=-1;   /* the owner's layout, and its node indices, are not ours */
 return v;
}
/* C3-8 lookup keys (whitelisted capture set 3 data keys). Stored name ids are
 * opaque data values; lookup names use the case-folded name hash. */
static int amend_key(Hud*h,uint32_t name,uint32_t kind,int root,uint32_t parent,const char*alias){HaKey k={name,kind,root,parent,alias};return ha_lookup(&h->package,&k);}
static void resolve_amendment_targets(Hud*h){
 const uint32_t bank=0x3F8644CAu,backing=0x30D59B88u,widget=0x3345911Du,tach=0x5164D4EAu;
 int bank_group=amend_key(h,bank,HA_KIND_GROUP,1,0,NULL),backing_group=amend_key(h,backing,HA_KIND_GROUP,1,0,NULL);
 h->bank_value=amend_key(h,0x1930B057u,HA_KIND_TEXT,0,bank,NULL);
 h->bank_label=amend_key(h,0x31B0D166u,HA_KIND_TEXT,0,bank,NULL);
 h->bank_backing=amend_key(h,ha_hash("Show_case_backing"),HA_KIND_IMAGE,0,backing,"Show_case_backing.tga");
 h->bank_ok=bank_group>=0&&backing_group>=0&&h->bank_value>=0&&h->bank_label>=0&&h->bank_backing>=0;
 int widget_group=amend_key(h,widget,HA_KIND_GROUP,1,0,NULL);
 h->widget_backing=amend_key(h,ha_hash("Engage_Backing"),HA_KIND_IMAGE,0,widget,"Engage_Backing.tga");
 h->widget_dpad=amend_key(h,ha_hash("Engage_DPAD_Backing"),HA_KIND_IMAGE,0,widget,"Engage_DPAD_Backing.tga");
 h->widget_highlight=amend_key(h,0xA206A0B4u,HA_KIND_IMAGE,0,widget,"Engage_DPAD_Highlight.tga");
 h->widget_up=amend_key(h,0x0a729b1bu,HA_KIND_IMAGE,0,widget,"Engage_DPAD_Highlight.tga");
 h->widget_icon=amend_key(h,0x3b1b624au,HA_KIND_IMAGE,0,widget,"Mode_Icon_Circuit.tga");
 h->widget_centre=amend_key(h,0x50910822u,HA_KIND_IMAGE,0,widget,NULL);
 h->widget_mail=amend_key(h,ha_hash("Engage_SMS_mail"),HA_KIND_IMAGE,1,0,"Engage_SMS_mail.tga");
 h->widget_ok=widget_group>=0&&h->widget_backing>=0&&h->widget_dpad>=0&&h->widget_highlight>=0&&h->widget_centre>=0&&h->widget_mail>=0;
 int tach_group=amend_key(h,tach,HA_KIND_GROUP,1,0,NULL);
 h->nos_backing=tach_group<0?-1:amend_key(h,0x11461255u,HA_KIND_IMAGE,0,tach,"Tach_NOS_Backing.tga");
 h->nos_alpha=tach_group<0?-1:amend_key(h,0x11495CD6u,HA_KIND_IMAGE,0,tach,"Tach_NOS_Alpha.tga");
 h->shift_icon=tach_group<0?-1:amend_key(h,0x25CF2F74u,HA_KIND_IMAGE,0,tach,"Shift_Up_Icon.tga");
 /* E2: N2O glow label, a root-level image keyed by its stem hash. */
 h->glow_node=amend_key(h,0xFE2467E3u,HA_KIND_IMAGE,1,0,"Tach_NOS_Gamebreaker.tga");
 /* Centre figure: catalog texture id from the free-roam texture pack only;
    never the slot's referenced image or a generated imitation. */
 if(!h->centre_texture.id.id)h->centre_texture=lookup(h,0xEA570722u,0,1);
}
void hud_default_settings(HudSettings*o){if(!o)return;memset(o,0,sizeof *o);o->gear_colour[0]=255;o->gear_colour[1]=128;o->gear_colour[2]=64;o->highlight_colour[0]=255;o->highlight_colour[1]=190;o->highlight_colour[2]=50;o->highlight_colour[3]=255;memset(o->shift_colour,255,sizeof o->shift_colour);o->shift_indicator=1;o->shift_icon_automatic=1;o->nos_a0_degrees=91;o->nos_a1_degrees=239;o->gear_standstill_mps=HA_STANDSTILL_MPS;o->glow_ms_per_unit=HA_GLOW_MS_PER_UNIT;o->fit_policy=HA_FIT_WIDE;o->icon_ring=70;}
void hud_configure(Hud*h,const HudSettings*s){if(h&&s){h->settings=*s;if(h->settings.fit_policy!=HA_FIT_43)h->settings.fit_policy=HA_FIT_WIDE;hud_baseline_set_fit_policy(h->auxiliary,h->settings.fit_policy);}}
void hud_style_award(Hud *h,int points,double now_ms){
 if(!h)return;
 if(h->generic_at==now_ms && h->generic_row>=0){
  int i=style_popup_find(&h->popup_queue,h->generic_row);
  if(i>=0){h->popup_queue.entry[i].award=points;return;}
  if(h->popup_active && h->popup_generic && h->popup_row==h->generic_row){
   hud_race_style_enqueue(&h->style_queue,points,now_ms);return;
  }
 }
 hud_race_style_enqueue(&h->style_queue,points,now_ms);
}
/* Popup lifecycle (docs/parity/STYLE-POPUPS.md): explicit phase per popup. */
enum { PP_NONE, PP_ANIMATE, PP_HOLD, PP_FADEOUT };
void hud_style_popup(Hud *h,HudPopupKind kind,double now_ms){
 if(h && isfinite(now_ms)){h->popup_started=now_ms;h->popup_kind=kind;h->popup_active=1;
  h->popup_generic=0;
  h->popup_row=kind==HUD_POPUP_POWER_SLIDE?34:21;
  h->popup_language=kind==HUD_POPUP_POWER_SLIDE?0xd33186adu:0xe3fa9491u;
  h->popup_phase=PP_ANIMATE;h->popup_phase_start=now_ms;h->popup_last_update=now_ms;h->popup_crash=0;h->popup_drawn=0;
  h->popup_instant=kind==HUD_POPUP_NEAR_MISS;
  h->popup_score=kind==HUD_POPUP_NEAR_MISS?100:0;
  h->popup_multiplier=kind==HUD_POPUP_NEAR_MISS?hud_accident_chain_award(&h->accident_chain):1;}
}
void hud_style_slide_score(Hud *h,int score,double now_ms){
 if(h && h->popup_active && !h->popup_generic && h->popup_kind==HUD_POPUP_POWER_SLIDE && !h->popup_crash && score>0 &&
    h->popup_phase!=PP_FADEOUT){h->popup_score=score;h->popup_last_update=now_ms;}
}
void hud_style_slide_bank(Hud *h,int score,double now_ms){
 if(h && isfinite(now_ms)){
  if(!h->popup_active || h->popup_generic || h->popup_kind!=HUD_POPUP_POWER_SLIDE)return;
  h->popup_score=score;h->popup_phase=PP_FADEOUT;h->popup_phase_start=now_ms;}
}
void hud_style_slide_crash(Hud *h,double now_ms){
 if(h && h->popup_active && !h->popup_generic && h->popup_kind==HUD_POPUP_POWER_SLIDE){
  h->popup_crash=1;h->popup_phase=PP_HOLD;h->popup_last_update=now_ms;}
}
void hud_style_collision(Hud *h){ if(h)hud_accident_chain_reset(&h->accident_chain); }
const StyleConfig *hud_style_config(const Hud *h){return h?&h->style_config:NULL;}
void hud_style_row(Hud *h,int row,int score,int multiplier,int phase,double now_ms){
 if(!h || !h->style_config.valid || row<0 || row>=STYLE_ROW_COUNT || !isfinite(now_ms))return;
 const StyleRow *r=&h->style_config.row[row];
 if(phase<HUD_STYLE_SHOW || phase>HUD_STYLE_CRASH)return;
 h->generic_row=row;h->generic_at=now_ms;
 if(h->popup_active && h->popup_generic && h->popup_row==row){
  h->popup_score=score;h->popup_multiplier=multiplier;h->popup_last_update=now_ms;
  if(phase==HUD_STYLE_BANK){h->popup_phase=PP_FADEOUT;h->popup_phase_start=now_ms;}
  if(phase==HUD_STYLE_CRASH){h->popup_crash=1;h->popup_phase=PP_HOLD;}
 }else style_popup_feed(&h->popup_queue,row,score,multiplier,phase,r->timed,now_ms);
}
void hud_reset_style(Hud *h){
 if(h){h->style_queue=(HudStyleQueue){0};h->popup_queue=(StylePopupQueue){0};h->popup_active=0;h->popup_generic=0;h->generic_row=-1;h->accident_chain=(HudAccidentChain){1};h->popup_phase=0;}
}
void hud_reset_neighbourhood(Hud *h){
 if(!h)return;
 h->neighbourhood_shown=0;h->neighbourhood_visible=0;
 h->neighbourhood_text=NULL;h->neighbourhood_clock=NAN;
}
static void read_script_package(const unsigned char *data,size_t len,void *context){
 UgFngPackage *package=context;
 char error[128];
 ug_fng_parse(data,len,package,error,sizeof error);
}
static void bind_animation(Hud *h,HudAnimation *animation,int node){
 if(node<0)return;
 const HaNode *art=h->package.nodes+node;
 const UgFngObject *object=ug_fng_find_guid(&h->script_package,art->id);
 if(!object)return;
 ug_player_init(&animation->player,object->scripts,object->nscripts,NULL,NULL);
 for(int i=0;i<4;i++)animation->props.w[UG_P_COLOR+i]=art->color[i];
 memcpy(animation->props.w+UG_P_SIZE,art->size,sizeof art->size);
 memcpy(animation->props.w+UG_P_POS,art->position,sizeof art->position);
 memcpy(animation->props.w+UG_P_ROT,art->quaternion,sizeof art->quaternion);
}
static void animation_tint(const UgProps *props,unsigned char tint[4]){
 for(int i=0;i<4;i++)tint[i]=ug_clamp8(props->w[UG_P_COLOR+i]);
}
static void update_drag_scripts(Hud *h,const HudState *s,int pulse){
 double elapsed=s->clock_ms-h->script_clock;
 h->script_clock=s->clock_ms;
 float dt=isfinite(elapsed)&&elapsed>=0.0&&elapsed<=FLT_MAX?(float)elapsed:0.0f;
 HudAnimation *shift=&h->drag_pulse,*redline=&h->drag_redline,*caption=&h->drag_caption;
 ug_player_update(&shift->player,dt,&shift->props);
 ug_player_update(&redline->player,dt,&redline->props);

 static const char *const scripts[]={NULL,"PulseBlue","PulseGreen","PulseRed"};
 if(pulse){
  uint32_t id=ug_hash_upper(scripts[pulse]);
  if(!shift->player.running||shift->player.cur->id!=id)
   ug_player_start(&shift->player,id,&shift->props);
 }
 ug_player_update(&caption->player,dt,&caption->props);
 int countdown=s->race_phase==HUD_RACE_COUNTDOWN;
 int overrev=hud_race_drag_blink(s,!countdown&&s->drag_shift_serial&&
                                caption->player.running&&h->drag_overrev_caption);
 if(overrev!=h->drag_overrev){
  ug_player_start(&redline->player,ug_hash_upper(overrev?"Blink":"Init"),&redline->props);
  h->drag_overrev=overrev;
 }
 hud_host_drag_caption(&caption->player,&caption->props,s,countdown,
                       &h->drag_shift_seen,&h->drag_overrev_caption,&h->drag_caption_text);
}
/* Resolve the caption's timed message and the label's response once at load. */
HudStyleScript hud_race_style_script(const UgFngObject *caption,const UgFngObject *label,int crash){
 HudStyleScript result={0};
 if(!caption||!label)return result;
 uint32_t fade=ug_hash_upper(crash?"fadeoutCrash":"fadeout");
 uint32_t glow=ug_hash_upper(crash?"GLOW_2":"GLOW");
 UgPlayer sender,receiver;
 ug_player_init(&sender,caption->scripts,caption->nscripts,NULL,NULL);
 ug_player_init(&receiver,label->scripts,label->nscripts,NULL,NULL);
 const UgScript *source=ug_player_find(&sender,fade);
 const UgScript *target=ug_player_find(&receiver,glow);
 if(!source||!target)return result;
 for(int k=0;k<source->nevents;k++){
  const UgEvent *event=source->events+k;
  if(event->target!=label->guid||event->t_ms>source->length)continue;
  for(int r=0;r<label->nresp;r++){
   const UgFngResponse *response=label->resp+r;
   if(response->msg!=event->msg)continue;
   for(int c=0;c<response->ncmds;c++){
    const UgFngCmd *cmd=response->cmds+c;
    if(cmd->id==UG_CMD_START_SCRIPT&&cmd->arg==glow)
     return (HudStyleScript){target,event->t_ms};
   }
  }
 }
 return result;
}
int hud_race_style_sample(HudStyleScript style,double elapsed,UgProps *props){
 double age=elapsed-style.delay_ms;
 if(!style.script||!isfinite(age)||age<0.0||age>=style.script->length)return 0;
 ug_script_apply(style.script,(float)age,props);
 return props->w[UG_P_COLOR+3]>0.0f;
}
static void bind_style_scripts(Hud *h){
 if(h->glow_node<0)return;
 const HaNode *art=h->package.nodes+h->glow_node;
 const UgFngObject *label=ug_fng_find_guid(&h->script_package,art->id);
 uint32_t sender=ug_hash_upper("SP_Trick_Point");
 for(int i=0;i<h->script_package.nobj;i++){
  const UgFngObject *caption=h->script_package.obj+i;
  if(caption->name_hash!=sender)continue;
  for(int crash=0;crash<2;crash++)h->style_scripts[crash]=hud_race_style_script(caption,label,crash);
  break;
 }
}
static int style_glow(Hud *h,const HudState *s,UgProps *props){
 if(h->glow_node<0)return 0;
 double elapsed;
 double now=hud_style_clock(s);
 HudStyleScript style=hud_race_style_next(&h->style_queue,h->style_scripts,h->split_slot>=0,now,&elapsed);
 if(!style.script||!s->have_nos)return 0;
 const HaNode *art=h->package.nodes+h->glow_node;
 for(int i=0;i<4;i++)props->w[UG_P_COLOR+i]=art->color[i];
 memcpy(props->w+UG_P_POS,art->position,sizeof art->position);
 memcpy(props->w+UG_P_SIZE,art->size,sizeof art->size);
 memcpy(props->w+UG_P_ROT,art->quaternion,sizeof art->quaternion);
 return hud_race_style_sample(style,elapsed,props);
}
static void release_layout(Hud*h){
 for(size_t c=0;c<h->skin_cache_count;c++)rhi_texture_destroy(h->skin_cache[c].texture.id);
 for(size_t i=0;i<h->package.resource_count;i++)if(h->textures&&h->textures[i].id.id)rhi_texture_destroy(h->textures[i].id);
 free(h->textures);h->textures=NULL;free(h->mask_alpha);h->mask_alpha=NULL;h->mask_width=h->mask_height=0;
 ug_fng_free(&h->script_package);
 h->drag_pulse=(HudAnimation){0};h->drag_redline=(HudAnimation){0};h->drag_caption=(HudAnimation){0};
 h->drift_points=-1;
 h->split_node=h->lap_title=h->lap_text=-1;h->split_animation=(HudAnimation){0};
 h->drift_gain=(HudAnimation){0};h->drift_bank=(HudAnimation){0};h->drift_total_label=(HudAnimation){0};
 h->neighbourhood=(HudAnimation){0};h->neighbourhood_node=-1;hud_reset_neighbourhood(h);
 h->lead=(HudAnimation){0};h->lead_node=-1;h->lead_serial=0;h->lead_clock=NAN;
 h->result=(HudAnimation){0};h->result_visible=0;h->result_clock=NAN;
 h->satellite_status=(HudAnimation){0};memset(h->satellite_selector,0,sizeof h->satellite_selector);
 memset(h->satellite_dish_ring,0,sizeof h->satellite_dish_ring);
 h->satellite_dish=h->satellite_heading=h->satellite_message=-1;
 for(int i=0;i<3;i++)h->satellite_ring[i]=h->satellite_back[i]=-1;
 h->satellite_clock=NAN;
 h->drag_shift_seen=0;h->drag_overrev_caption=0;h->drag_caption_text=NULL;
 h->style_queue.active=0;
 memset(h->style_scripts,0,sizeof h->style_scripts);
 h->script_clock=NAN;h->drag_overrev=0;
 free(h->group_cx);h->group_cx=NULL;ha_free(&h->package);h->skin_cache_count=0;
 h->speed=h->gear=h->needle=h->unit=h->mapnode=h->masknode=h->north=h->player=h->border=h->gauge_root=-1;
 h->widget_up=h->widget_icon=-1;
 h->drift_angle_left=h->drift_angle_right=h->drift_angle_compact=-1;
 h->drift_turbo_fill=h->drift_turbo_lines=h->drift_turbo_dial=h->drift_turbo_red[0]=h->drift_turbo_red[1]=-1;
 for(int k=0;k<HR_FIELD_COUNT;k++)h->race_nodes[k]=-1;
 for(int k=0;k<=HMI_GPS;k++)h->icon_node[k]=-1;
 h->wrongway=h->box_laps=h->getaway_backing=h->getaway_lines=h->getaway_bar=h->getaway_meters=h->getaway_value=h->tach_nos=h->drag_nos_reserve=h->nos_mask=-1;
 h->shift_phase=(HaShiftPhase){0};h->layout_ready=0;
}
static int layout_mode(const HudState*s){
 if(!s->racing)return 0;
 return s->race_kind==N2_RACE_DRAG?2:s->race_kind==N2_RACE_DRIFT?3:s->race_kind==N2_RACE_STREETX?4:1;
}
/* M11 [data]: the retail 2P layouts are 2PHudTop/2PHudBot plus _DRAG (InGameDrag.bun),
 * _DRIFT (InGameDrift.bun) and _OUTRUN (InGameCommon.lzc) variants; there is no 2P
 * short-track layout, so Street X uses the base pair. The Outrun pair replaces the
 * kind suffix — its packages carry no laps or position text at all, only the banner,
 * the clock and the shift grade, plus Getaway_Distance_* in both halves. */
const char *hud_split_package(int kind,int outrun,int slot){
 static const char *const pair[4][2]={
  {"2PHudTop.fng","2PHudBot.fng"},{"2PHudTop_DRAG.fng","2PHudBot_DRAG.fng"},
  {"2PHudTop_DRIFT.fng","2PHudBot_DRIFT.fng"},{"2PHudTop_OUTRUN.fng","2PHudBot_OUTRUN.fng"}};
 int variant=outrun?3:kind==N2_RACE_DRAG?1:kind==N2_RACE_DRIFT?2:0;
 return pair[variant][slot!=0];
}
/* The bundle that holds a 2P layout: the suffix decides, not the race kind, so
   Street X lands on InGameCommon.lzc together with the base and Outrun pairs. */
static int split_package_pack(const char *name){
 return strstr(name,"_DRAG")?20:strstr(name,"_DRIFT")?21:22;
}
void hud_set_split(Hud *h,int slot){
 if(!h)return;
 slot=slot==0||slot==1?slot:-1;
 if(h->split_slot==slot)return;
 h->split_slot=slot;
 h->layout_mode=-1;   /* forces load_layout to resolve the new package */
 release_layout(h);
}
#ifdef HUD_TEST_HOOKS
void hud_set_split_outrun(Hud *h,int on){
 if(!h)return;
 on=!!on;
 if(h->split_outrun==on)return;
 h->split_outrun=on;
 if(h->split_slot>=0){h->layout_mode=-1;release_layout(h);}
}
#endif
/* The pair is announced once, by the host, through hud_split_report: each handle only
   knows its own slot, so neither half can know the other resolved. The variant follows
   the top handle, which is the one that also carries the outrun flag. The 1P path never
   reaches here. */
void hud_split_report(Hud *top,Hud *bot){
 if(!top||!bot)return;
 char line[160];
 snprintf(line,sizeof line,"hud split: %s ok, %s ok",
  hud_split_package(N2_RACE_CIRCUIT,top->split_outrun,0),
  hud_split_package(N2_RACE_CIRCUIT,top->split_outrun,1));
 diagnostic(top,line);
}
static int load_layout(Hud*h,int mode){
 if(h->layout_mode==mode)return h->layout_ready;
 /* M11: a split view loads the retail 2P pair of the same mode instead of the 1P
    package. The world-loading pseudo-mode (5) has no 2P variant and stays 1P. */
 int split=h->split_slot>=0&&mode>=0&&mode<=4;
 const char *split_name=split?hud_split_package(mode==2?N2_RACE_DRAG:mode==3?N2_RACE_DRIFT:mode==4?N2_RACE_STREETX:N2_RACE_CIRCUIT,h->split_outrun,h->split_slot):NULL;
 int pack=split?split_package_pack(split_name):mode==5?22:mode==2?20:mode==3?21:mode?19:0;
 int kind=mode==2?N2_RACE_DRAG:mode==3?N2_RACE_DRIFT:mode==4?N2_RACE_STREETX:N2_RACE_CIRCUIT;
 HaPackage next={0};UgFngPackage scripts={0};Pack*p=h->packs+pack;
 int ok=p->data&&hud_race_package_visit(p->data,p->len,mode==5?"HUD_World_Loading.fng":split?split_name:hud_race_package(kind),
                                       &next,mode!=5?read_script_package:NULL,&scripts);
 Texture*textures=ok?calloc(next.resource_count?next.resource_count:1,sizeof *textures):NULL;
 release_layout(h);h->layout_mode=mode;
 if(!textures){ha_free(&next);ug_fng_free(&scripts);diagnostic(h,split?"requested 2P HUD package unavailable":"requested driving HUD package unavailable");return 0;}
 h->package=next;h->script_package=scripts;h->textures=textures;
 if(h->package.diagnostics)diagnostic(h,"rejected package objects or references");
 for(size_t i=0;i<h->package.resource_count;i++){HaResource*r=h->package.resources+i;
  if(r->kind!=1||!r->name){continue;}uint32_t key=ha_texture_hash(r->name);
  h->textures[i]=lookup(h,key,pack,pack+1);
  if(!h->textures[i].id.id)h->textures[i]=lookup(h,key,0,7);
  if(!h->textures[i].id.id)h->textures[i]=lookup(h,key,18,19);
  if(!h->textures[i].id.id)diagnostic(h,"unresolved package image");
 }
 h->speed=node_named(h,"3rdPersonSpeed");h->gear=node_named(h,"3rdPersonGear");h->needle=node_named(h,"3rdPersonNeedle");
 h->unit=node_key(h,0xc3383b63,HA_KIND_TEXT);
 h->gauge_root=node_key(h,0x5164d4ea,HA_KIND_GROUP);
 h->border=node_named(h,"TrackMapTargetRing");h->player=node_named(h,"PLAYERCARINDICATOR_1");
 h->mapnode=node_resource(h,"Track4000_map.tga");h->masknode=node_resource(h,"Minimap_Mask.tga");h->north=node_resource(h,"Minimap_North_indicator.tga");
 if(h->needle>=0&&!ha_needle_calibrate(h->package.nodes+h->needle)){
  h->package.nodes[h->needle].appearance=0;diagnostic(h,"unsupported needle quaternion decomposition; needle omitted");}
 resolve_amendment_targets(h);
 bind_style_scripts(h);
 h->popup_nodes[0]=node_key(h,0x27754c7fu,HA_KIND_TEXT);
 h->popup_nodes[1]=node_key(h,0x15d0e247u,HA_KIND_TEXT);
 for(int k=0;k<2;k++)bind_animation(h,&h->popup_animation[k],h->popup_nodes[k]);
 if(mode==0&&!split){
  h->neighbourhood_node=node_named(h,"Region_Message");
  bind_animation(h,&h->neighbourhood,h->neighbourhood_node);
  h->satellite_dish=node_key(h,0xeed72bceu,HA_KIND_IMAGE);
  h->satellite_heading=node_key(h,0x0fba78c2u,HA_KIND_TEXT);
  h->satellite_message=node_key(h,0x06012887u,HA_KIND_TEXT);
  h->satellite_ring[0]=node_key(h,0x697d2bcau,HA_KIND_GROUP);
  h->satellite_back[0]=node_key(h,0xe2848973u,HA_KIND_GROUP);
  for(size_t j=0;j<h->package.count;j++){
   HaNode *n=h->package.nodes+j;
   if(n->valid&&n->kind==HA_KIND_IMAGE&&n->parent==h->satellite_ring[0]){
    if(n->name==0x4f649313u)h->satellite_ring[1]=(int)j;
    if(n->name==0x4f649314u)h->satellite_ring[2]=(int)j;
   }
   if(n->valid&&n->kind==HA_KIND_IMAGE&&n->parent==h->satellite_back[0]){
    if(n->name==0x4f649313u)h->satellite_back[1]=(int)j;
    if(n->name==0x4f649314u)h->satellite_back[2]=(int)j;
   }
  }
  bind_animation(h,&h->satellite_status,h->satellite_message);
  ug_player_start(&h->satellite_status.player,UG_SCRIPT_INITIAL,&h->satellite_status.props);
  for(int i=0;i<3;i++){
   bind_animation(h,&h->satellite_selector[i],h->satellite_ring[i]);
   ug_player_start(&h->satellite_selector[i].player,UG_SCRIPT_INITIAL,&h->satellite_selector[i].props);
   bind_animation(h,&h->satellite_dish_ring[i],h->satellite_back[i]);
   ug_player_start(&h->satellite_dish_ring[i].player,UG_SCRIPT_INITIAL,&h->satellite_dish_ring[i].props);
  }
 }
 if(!split){
  h->lead_node=node_named(h,"Out_Run_Message");
  bind_animation(h,&h->lead,h->lead_node);
 }
 /* Drag's NOS targets belong to a separate group. */
 if(mode==2){
  h->shift_icon=node_key(h,0x25cf2f74,HA_KIND_IMAGE);
  bind_animation(h,&h->drag_pulse,h->shift_icon);
  bind_animation(h,&h->drag_redline,node_resource(h,"Drag_RPM_RED_Lines.tga"));
  ug_player_start(&h->drag_redline.player,ug_hash_upper("Init"),&h->drag_redline.props);
  h->nos_backing=node_resource(h,"Drag_NOS_Backing.tga");
  h->nos_alpha=node_key(h,0x11495cd6,HA_KIND_IMAGE);
  h->drag_nos_reserve=node_key(h,0x39e180c4,HA_KIND_IMAGE);
 }
 if(mode==3){
  h->drift_angle_left=node_resource(h,"Drift_Angle_Backing1.tga");
  h->drift_angle_right=node_resource(h,"Drift_Angle_Backing2.tga");
  h->drift_angle_compact=node_resource(h,"Drift_Angle_Backing3.tga");
 }
 if(mode!=2&&mode!=5){
  h->drift_turbo_fill=node_resource(h,"3rdperson_Turbofill.tga");
  h->drift_turbo_lines=node_resource(h,"3rdperson_Turbolines.tga");
  h->drift_turbo_dial=node_resource(h,"3rdperson_TurboDial.tga");
  /* 0x51ced0 writes the needle's rotation, replacing the authored one, so only the gauge
     angle may turn it (0x4c6ca1). */
  if(h->drift_turbo_dial>=0){static const float identity[4]={0,0,0,1};memcpy(h->package.nodes[h->drift_turbo_dial].quaternion,identity,sizeof identity);}
  h->drift_turbo_red[0]=node_key(h,0x1a33cbb5,HA_KIND_IMAGE);
  h->drift_turbo_red[1]=node_key(h,0x1a33cbb6,HA_KIND_IMAGE);
 }
 for(int k=0;k<HR_FIELD_COUNT;k++){
  uint32_t key=k>=HR_DRIFT_TITLE?(mode==3&&!split?hud_drift_field_key(k):0):hud_race_field_key(kind,k);
  h->race_nodes[k]=mode&&key?node_key(h,key,HA_KIND_TEXT):-1;
 }
 if(mode){
  h->split_node=node_key(h,0xf59d909fu,HA_KIND_TEXT);
  h->lap_title=node_key(h,0x22465e2bu,HA_KIND_TEXT);
  h->lap_text=node_key(h,0x565f28aeu,HA_KIND_TEXT);
  bind_animation(h,&h->split_animation,h->split_node);
 }
 if(mode==3&&!split){
  h->drift_points=node_key(h,hud_drift_field_key(HR_DRIFT_CHAIN),HA_KIND_TEXT);
  bind_animation(h,&h->drift_gain,h->race_nodes[HR_DRIFT_MULTIPLIER]);
  bind_animation(h,&h->drift_bank,h->race_nodes[HR_DRIFT_TOTAL]);
  bind_animation(h,&h->drift_total_label,h->race_nodes[HR_DRIFT_TOTAL_LABEL]);
 }
 if(mode&&h->race_nodes[HR_COUNT]<0)h->race_nodes[HR_COUNT]=h->race_nodes[HR_BANNER];   /* most split-screen layouts have no place for the count */
 bind_animation(h,&h->result,h->race_nodes[HR_BANNER]);h->result_visible=0;
 h->leaderboard_root=node_key(h,0x5ed609a1,HA_KIND_GROUP);
 for(int k=0;k<4;k++){
  h->leaderboard_data[k]=node_key(h,0x2af89fd7u+k,HA_KIND_TEXT);
  h->leaderboard_rank[k]=node_key(h,0x4183e0a1u+k,HA_KIND_TEXT);
  h->leaderboard_back[k]=node_key(h,0x4fddd64cu+k,HA_KIND_IMAGE);
  memset(h->leaderboard_animation[k],0,sizeof h->leaderboard_animation[k]);
  bind_animation(h,&h->leaderboard_animation[k][0],h->leaderboard_data[k]);
  bind_animation(h,&h->leaderboard_animation[k][1],h->leaderboard_back[k]);
 }
 if(mode==2)bind_animation(h,&h->drag_caption,h->race_nodes[HR_SHIFT_GRADE]);
 /* M9 [data]: pooled minimap icon art and the free-roam HUD nodes, by resource alias / name. */
 {static const char*const icon_art[HMI_GPS+1]={"Minimap_Icon_Car.tga","Minimap_Icon_Circuit.tga","Minimap_Icon_Safe_House.tga","Minimap_Icon_Cop_star.tga","Minimap_Icon_Start_Line.tga","Minimap_GPS_Selector.tga"};
  for(int k=0;k<=HMI_GPS;k++){int i=node_resource(h,icon_art[k]);h->icon_node[k]=i>=0&&h->package.nodes[i].kind==HA_KIND_IMAGE?i:-1;}}
 h->wrongway=node_resource(h,"icon_Wrongway.tga");
 h->box_laps=node_resource(h,"3rdperson_BoxLaps.tga");
 h->getaway_backing=node_named(h,"Getaway_Distance_Backing");
 h->getaway_lines=node_named(h,"Getaway_Distance_Lines");
 h->getaway_bar=node_named(h,"Getaway_Distance_Bar");
 h->getaway_meters=node_key(h,0xbcea10ceu,HA_KIND_TEXT);
 h->getaway_value=node_key(h,0x92cdc512u,HA_KIND_TEXT);
 {int t=node_resource(h,"Tach_NOS.tga");h->tach_nos=t>=0&&descendant(h,t,h->gauge_root)?t:-1;}
 if(mode!=2)h->nos_mask=node_key(h,ha_hash("NOS_Mask"),HA_KIND_IMAGE);
 /* M11 [data]: the 2P halves. Appended so a shared lookup can never overwrite a 1P
    resolution. Only the three Top variants have a minimap, and the second player car
    marker is resolved but not drawn yet — the host fields that place it arrive with
    the render half of T3. `split_map` records that this package does have the map
    trio, which the audit reports separately from the 1P `map_targets`. */
 if(split){
  h->player2=node_named(h,"PLAYERCARINDICATOR_2");
  h->split_map=h->mapnode>=0&&h->masknode>=0&&h->north>=0&&h->player>=0&&h->player2>=0&&h->border>=0;
 }
 fit_classify(h);h->layout_ready=1;return 1;
}
Hud *hud_init(const char*root){
 Hud*h=calloc(1,sizeof *h);if(!h)return NULL;hud_default_settings(&h->settings);h->layout_mode=-1;h->split_slot=-1;h->packs=h->own_packs;
 h->generic_row=-1;
 char lang_error[160];
 const char *language=ug_assets_language();
 if(ug_assets_load_language(&h->language,root,language,lang_error,sizeof lang_error)){h->localized=strcasecmp(language,"English")!=0;h->korean=!strcasecmp(language,"Korean");}
 else ug_assets_load_language(&h->language,root,"English",lang_error,sizeof lang_error);
 if(!root){root=".";}h->auxiliary=hud_baseline_init(root);
 h->data_root=strdup(root);
 char language_path[96];snprintf(language_path,sizeof language_path,"LANGUAGES/%s.bin",h->localized?language:"English");
 const char*paths[]={"GLOBAL/InGameFreeRoam.bun",language_path,"LANGUAGES/LanguageTextures.bin","GLOBAL/GLOBALA.BUN","GLOBAL/HUD_CustomTextures_ALL.bin","GLOBAL/GLOBALB.BUN","TRACKS/TRACKMAP4000.BIN"};
 const char*events[]={"GLOBAL/InGameCommon.bun","GLOBAL/InGameRace.bun","GLOBAL/InGameDrag.bun","GLOBAL/InGameDrift.bun"};
 for(int i=0;i<PACK_COUNT;i++){char skin[128];const char*path;
  if(i<7)path=paths[i];else if(i==22)path="GLOBAL/InGameCommon.lzc";else if(i>=18)path=events[i-18];else{snprintf(skin,sizeof skin,"GLOBAL/HUD_CustomTextures_%02d.bin",i-7);path=skin;}
  h->packs[i].data=readfile(root,path,&h->packs[i].len);
  if(i==22 && h->packs[i].data){
   unsigned char *decoded=NULL;size_t length=0;char error[128];
   int result=ug_decompress(h->packs[i].data,h->packs[i].len,&decoded,&length,error,sizeof error);
   if(result==1){free(h->packs[i].data);h->packs[i].data=decoded;h->packs[i].len=length;}
   else if(result==0){free(h->packs[i].data);h->packs[i].data=NULL;h->packs[i].len=0;diagnostic(h,"world loading bundle decompression failed");}
  }
  if(h->packs[i].data){h->packs[i].tpk=n2_tpk_open(h->packs[i].data,(long)h->packs[i].len);catalog(h->packs+i,h->packs[i].data,h->packs[i].len,0);}else diagnostic(h,path);
 }
 for(int i=0;i<7;i++)if(h->packs[i].data)metadata(h,h->packs[i].data,h->packs[i].len,0);
 style_config_read(&h->style_config,h->packs[5].data,h->packs[5].len);
 h->track_ok=track_map_info(&h->packs[5],4000,h->origin,&h->city_map_scale);
 if(!h->track_ok)diagnostic(h,"city track metadata missing or invalid");
 load_layout(h,0);init_shader(h);return h;
}
void hud_set_map_source(Hud*h,const N2Scene*scene,const float*nav,int nnav,const int*start,const int*list,int size){
 if(!h)return;
 h->want_city=0;map_job_drop(&h->pending);map_job_drop(&h->city_pending);
 if(h->job_busy)map_job_finish(h);
 map_bake_layers_free(&h->layers);
 if(h->city_map.id.id)rhi_texture_destroy(h->city_map.id);
 h->city_map=(Texture){0};
 h->bake_scene=scene;h->bake_nav=nav;h->bake_nnav=nnav;
 h->bake_start=start;h->bake_list=list;h->bake_size=size;
 h->race_map_event=-1;   /* a live race picks the new size up on its next frame */
}
void hud_request_city_map(Hud*h){
 if(!h||h->bake_size<=0||!h->bake_scene||!h->track_ok)return;
 size_t len=0;
 unsigned char*data=readfile(h->data_root,"TRACKS/TRACKMAP4000.BIN",&len);
 HaPixels pixels;
 if(!data||ha_texture_find(data,len,ha_hash("TRACKMAP4000"),&pixels)!=1){
  free(data);diagnostic(h,"TRACKMAP4000 unavailable; retail map kept");return;
 }
 free(data);
 h->city_map=imported_map(h,"TRACKMAP4000",&pixels);
 if(h->city_map.id.id){free(pixels.rgba);return;}
 MapJob job;memset(&job,0,sizeof job);
 if(map_job_locate(h,&job,"CITY",&pixels))free(pixels.rgba);
 else if(map_layers_ready(h,h->origin)){job.src=pixels.rgba;job.w=(int)pixels.width;job.h=(int)pixels.height;}
 else{free(pixels.rgba);return;}
 map_job_drop(&h->city_pending);
 h->city_pending=job;h->want_city=1;
}
void hud_set_map_sync(Hud*h,int on){if(h)h->map_sync=on;}
void hud_set_map_cache(Hud*h,int on){if(h)h->cache_off=!on;}
void hud_free(Hud**hp){
 if(!hp||!*hp){return;}Hud*h=*hp;
 h->want_city=0;map_job_drop(&h->pending);map_job_drop(&h->city_pending);
 if(h->job_busy)map_job_finish(h);
 /* M11: a split view borrows every resource below, `borrowed_from` included, and the
    map layers belong to the owner (whose worker hud_free waits for). Drop this
    view's layout and the handle only. */
 if(h->borrows){
  release_layout(h);free(h);*hp=NULL;return;
 }
 map_bake_layers_free(&h->layers);
 ug_strtab_free(&h->language);
 release_layout(h);
 rhi_texture_destroy(h->race_map.id);rhi_texture_destroy(h->city_map.id);free(h->data_root);
 for(int i=0;i<14;i++)if(h->engage_icons[i].id.id)rhi_texture_destroy(h->engage_icons[i].id);
 if(h->centre_texture.id.id){rhi_texture_destroy(h->centre_texture.id);}hud_baseline_free(&h->auxiliary);
 for(size_t i=0;i<h->font_count;i++){free(h->fonts[i].metrics.glyphs);ug_face_free(&h->fonts[i].pairs);free(h->fonts[i].cells);if(h->fonts[i].atlas.id.id)rhi_texture_destroy(h->fonts[i].atlas.id);}
 for(int i=0;i<PACK_COUNT;i++){free(h->packs[i].slots);free(h->packs[i].tpk.blk);free(h->packs[i].data);}
 rhi_shader_destroy(h->hud_shader);rhi_buffer_destroy(h->vbo);rhi_buffer_destroy(h->ibo);rhi_buffer_destroy(h->line_ibo);free(h);*hp=NULL;
}
void hud_set_preview(Hud*h,int on){if(h){h->preview=!!on;hud_baseline_set_preview(h->auxiliary,on);}}
int hud_preview(const Hud*h){return h&&h->preview;}
const char *hud_missing(const Hud*h){return h?h->missing:"HUD allocation failed";}
static Texture node_texture(Hud*h,int i){Texture t={0};if(i<0)return t;HaNode*n=h->package.nodes+i;if(n->resource<h->package.resource_count)t=h->textures[n->resource];return t;}
static int skin_resource(const char*r){
 if(!r){return 0;}if(!strcmp(r,"Tach_Fill.tga"))return 1;
 const char*prefix="3rdperson_";if(strncmp(r,prefix,strlen(prefix)))return 0;r+=strlen(prefix);
 if(*r<'0'||*r>'9'){return 0;}while(*r>='0'&&*r<='9')r++;return !strcmp(r,"lines.tga");
}
static Texture image_texture(Hud*h,int i,int skin,int scale,int*owned){
 *owned=0;
 const char *resource=resource_name(h,h->package.nodes+i);
 const char *family=NULL;
 char rpm_lines[32];
 const char *fixed=NULL;
 int pack=18;
 if(resource&&scale>0){
  if(!strcmp(resource,"3rdperson_redline.tga"))fixed="3RDPERSON_REDLINE_%d";
  else if(h->layout_mode==2&&!strcmp(resource,"Drag_RPM_RED_Lines.tga"))fixed="DRAG_RPM_REDLINES_%d";
  else if(h->layout_mode==2&&!strcmp(resource,"Drag_RPM_10000_Lines.tga"))fixed="DRAG_RPM_%d_LINES";
 }
 if(fixed){
  skin=0;
  if(h->layout_mode==2)pack=20;
 }
 else if(i==h->drift_turbo_fill)family="3RDPERSON_TURBOFILL";
 else if(i==h->drift_turbo_lines)family="3RDPERSON_TURBOLINES";
 else if(i==h->drift_turbo_dial)family="3RDPERSON_TURBODIAL";
 else if(h->layout_mode!=2&&descendant(h,i,h->gauge_root)&&(i==h->needle||skin_resource(resource))){
  if(i==h->needle)family="3RDPERSON_RPMDIAL";
  else if(!strcmp(resource,"Tach_Fill.tga"))family="TACH_FILL";
  else{
   snprintf(rpm_lines,sizeof rpm_lines,"3RDPERSON_%dLINES",scale);
   family=rpm_lines;
  }
 }
 if(!fixed&&!family)return node_texture(h,i);
 if(!fixed&&family!=rpm_lines)scale=0;
 for(size_t c=0;c<h->skin_cache_count;c++)
  if(h->skin_cache[c].node==i&&h->skin_cache[c].skin==skin&&h->skin_cache[c].scale==scale)
   return h->skin_cache[c].texture;

 char key[64];
 Texture t;
 if(fixed){
  snprintf(key,sizeof key,fixed,scale);
  t=named(h,key,pack,pack+1);
  if(!t.id.id&&pack==18)t=named(h,key,22,23);
 }else{
  snprintf(key,sizeof key,"%s_CUSTOM_%02d",family,skin);
  t=named(h,key,4,5);
  if(!t.id.id)t=named(h,key,7+skin,8+skin);
 }
 if(!t.id.id&&skin){
  diagnostic(h,"skin resource fallback to 00");
  snprintf(key,sizeof key,"%s_CUSTOM_00",family);
  t=named(h,key,4,5);
  if(!t.id.id)t=named(h,key,7,8);
 }
 if(!t.id.id){
  if(fixed)return t;
  diagnostic(h,"skin resource fallback to authored image");
  return node_texture(h,i);
 }
 if(h->skin_cache_count<sizeof h->skin_cache/sizeof h->skin_cache[0]){
  size_t c=h->skin_cache_count++;
  h->skin_cache[c].node=i;h->skin_cache[c].skin=skin;
  h->skin_cache[c].scale=scale;h->skin_cache[c].texture=t;
 }else *owned=1;
 return t;
}
/* Per-feature acceptance bits: needle/dial/scale/fill/font/road/mask/north/player/border. */
static unsigned feature(Hud*h,int i){const char*r=resource_name(h,h->package.nodes+i);if(i==h->needle)return 1u<<0;if(i==h->bank_backing)return 1u<<10;if(i==h->widget_backing||i==h->widget_dpad)return 1u<<11;if(i==h->widget_centre)return 1u<<12;if(i==h->widget_mail)return 1u<<13;if(i==h->widget_highlight)return 1u<<14;if(i==h->nos_backing)return 1u<<15;if(i==h->nos_alpha)return 1u<<16;if(i==h->shift_icon)return 1u<<17;if(i==h->glow_node)return 1u<<18;if(i==h->wrongway)return 1u<<20;if(i==h->box_laps)return 1u<<21;if(i==h->getaway_backing||i==h->getaway_lines||i==h->getaway_bar)return 1u<<22;if(i==h->tach_nos)return 1u<<23;if(i==h->mapnode)return 1u<<5;if(i==h->masknode)return 1u<<6;if(i==h->north)return 1u<<7;if(i==h->player)return 1u<<8;if(descendant(h,i,h->border))return 1u<<9;if(r&&!strcmp(r,"3rdperson_redline.tga"))return 1u<<1;if(r&&!strcmp(r,"3rdperson_10500lines.tga"))return 1u<<2;if(r&&!strcmp(r,"Tach_Fill.tga"))return 1u<<3;if(h->package.nodes[i].kind==2)return 1u<<4;return 0;}
/* The shader, route overlay and mouse picking sample the same rotated mask. */
static int image_mask_uv(Hud *h,int node,float angle,double px,double py,double uv[2]) {
 HaNode *mask=&h->package.nodes[node];
 float zero[3]={0},x[3]={1,0,0},y[3]={0,1,0},origin[3],bx[3],by[3];
 ha_point(&h->package,(size_t)node,zero,origin,angle);
 ha_point(&h->package,(size_t)node,x,bx,angle);
 ha_point(&h->package,(size_t)node,y,by,angle);
 double a=bx[0]-origin[0],b=bx[1]-origin[1],c=by[0]-origin[0],d=by[1]-origin[1];
 double det=a*d-b*c;
 if(fabs(det)<1e-12||!mask->size[0]||!mask->size[1])return 0;
 double dx=px-origin[0],dy=py-origin[1];
 double u=(d*dx-c*dy)/det/mask->size[0]+.5;
 double v=(-b*dx+a*dy)/det/mask->size[1]+.5;
 uv[0]=mask->uv[0]+u*(mask->uv[2]-mask->uv[0]);
 uv[1]=mask->uv[1]+v*(mask->uv[3]-mask->uv[1]);
 return 1;
}

static int map_mask_uv(Hud *h,int width,int height,double heading,double px,double py,double uv[2]){
 return image_mask_uv(h,h->masknode,(float)-heading,px-fit_shift(h,h->masknode,width,height),py,uv);
}

static void quad_vertices(Hud*h,int i,const float rect[4],const float uv[4],float angle,int width,int height,int recenter,int roads,const double mapuv[3],double heading,float v[24]){HaNode*n=h->package.nodes+i;float scale=fminf(width/640.0f,height/480.0f);float center[3]={0},old[3]={0};if(recenter&&h->mapnode>=0){ha_point(&h->package,(size_t)h->mapnode,old,center,0);ha_point(&h->package,(size_t)i,old,old,0);}
 /* wide policy: translation of this node's group; a recentred indicator follows the map's group */
 double sh=fit_shift(h,recenter&&h->mapnode>=0?h->mapnode:i,width,height);
 for(int j=0;j<4;j++){float local[3]={rect[(j==1||j==2)?2:0],rect[j>=2?3:1],0},p[3];ha_point(&h->package,(size_t)i,local,p,angle);if(recenter){p[0]+=center[0]-old[0];p[1]+=center[1]-old[1];}if(n->kind==HA_KIND_TEXT){p[0]+=h->text_offset[0];p[1]+=h->text_offset[1];}v[j*6]=(float)((p[0]+sh)*scale*2/width);v[j*6+1]=-p[1]*scale*2/height;float a=(j==1||j==2)?1:0,b=j>=2?1:0;v[j*6+2]=uv[0]+a*(uv[2]-uv[0]);v[j*6+3]=uv[1]+b*(uv[3]-uv[1]);v[j*6+4]=a;v[j*6+5]=b;if(roads){
  double mask_uv[2];
  if(map_mask_uv(h,width,height,heading,p[0]+sh,p[1],mask_uv)){
   v[j*6+4]=(float)mask_uv[0];
   v[j*6+5]=(float)mask_uv[1];
  }
  double x=(a-.5)*mapuv[2],y=(b-.5)*mapuv[2],c=cos(heading),s=sin(heading);
  v[j*6+2]=(float)(mapuv[0]+c*x-s*y);
  v[j*6+3]=(float)(mapuv[1]+s*x+c*y);
 }else if(i==h->tach_nos&&h->clip[3]==3){
  double mask_uv[2]={-1,-1};
  image_mask_uv(h,h->nos_mask,h->clip[2],p[0],p[1],mask_uv);
  v[j*6+4]=(float)mask_uv[0];v[j*6+5]=(float)mask_uv[1];
 }}
}

static void draw_quads(Hud*h,int i,Texture t,int roads,const void *vertices,unsigned count){
#ifdef HUD_TEST_HOOKS
 h->test_draws++;
#endif
 h->resolved|=feature(h,i);
 HaNode*n=h->package.nodes+i;
 const unsigned char*c=h->tint_on?h->tint_rgba:n->color;
 h->hud_params->roads=h->clip[3]==3?3:(float)roads;
 h->hud_params->tint[0]=c[0]/255.0f;h->hud_params->tint[1]=c[1]/255.0f;h->hud_params->tint[2]=c[2]/255.0f;h->hud_params->tint[3]=c[3]/255.0f;
 h->hud_params->dialClip[0]=h->clip[0];h->hud_params->dialClip[1]=h->clip[1];h->hud_params->dialClip[2]=h->clip[2];h->hud_params->dialClip[3]=h->clip[3]==3?0:h->clip[3];
 /* STREAM contract: fresh storage per draw. Updating storage that earlier HUD
    draws still read made the GL driver wait for the GPU before every glyph. */
 rhi_buffer_replace(h->vbo,(size_t)count*24*sizeof(float),vertices);
 int masked=h->clip[3]==3;
 /* The mask supplies retail's destination alpha, so the fill's own alpha does not scale it. */
 if(masked)h->hud_params->tint[3]=1;
 rhi_cmd_bind_pipeline(ha_blend_pipe(t.blend,masked)==HA_PIPE_ADD?h->add_pipe:h->tri_pipe);rhi_cmd_bind_vertex_buffer(0,h->vbo,0);rhi_cmd_bind_index_buffer(h->ibo);
 rhi_cmd_bind_texture(0,t.id);
 rhi_cmd_draw_indexed(6*count,0);
 h->drawn|=feature(h,i);if(roads){h->resolved|=1u<<6;h->drawn|=1u<<6;}
}

static void quad(Hud*h,int i,const float rect[4],const float uv[4],Texture t,float angle,int width,int height,int recenter,int roads,const double mapuv[3],double heading){
 if(!t.id.id)return;
 float v[24];
 quad_vertices(h,i,rect,uv,angle,width,height,recenter,roads,mapuv,heading,v);
 draw_quads(h,i,t,roads,v,1);
}
static Font *font_for(Hud*h,HaNode*n){
 const char *name=resource_name(h,n);
 if(name&&h->korean){
  char localized[256];ug_assets_font_name("Korean",name,localized,sizeof localized);
  for(size_t i=0;i<h->font_count;i++)
   if(equalfont(localized,h->fonts[i].metrics.name)&&h->fonts[i].atlas.id.id)return h->fonts+i;
 }
 if(name)for(size_t i=0;i<h->font_count;i++)
  if(equalfont(name,h->fonts[i].metrics.name)&&h->fonts[i].atlas.id.id)return h->fonts+i;
 diagnostic(h,"requested original font missing; trying original 21i");
 const char *fallback=h->korean?"conduitmditc_tt21i_korean":"conduitmditc_tt21i";
 for(size_t i=0;i<h->font_count;i++)
  if(equalfont(fallback,h->fonts[i].metrics.name)&&h->fonts[i].atlas.id.id)return h->fonts+i;
 diagnostic(h,"no original font available; text omitted");return NULL;
}
static HaGlyph *glyph(Font*f,uint32_t c){HaGlyph*question=NULL;for(size_t i=0;i<f->metrics.count;i++){HaGlyph*g=f->metrics.glyphs+i;if(g->code==c)return g;if(g->code=='?')question=g;}return question;}
/* The displayed fallback glyph is also the glyph used for pair lookup. A
 * completely missing glyph breaks the pair, as it has only a blank advance. */
static HaGlyph *font_step(Font *f,uint32_t code,uint32_t *previous,int *adjust){
 HaGlyph *g=glyph(f,code);
 const UgFGlyph *face=g?ug_face_glyph(&f->pairs,g->code):NULL;
 *adjust=(*previous && face)?ug_face_kern(&f->pairs,face,*previous):0;
 *previous=g?g->code:0;
 return g;
}
static float font_width(Font *f,const char *s){
 float width=0;uint32_t previous=0;
 for(const char *q=s;*q;){int adjust;HaGlyph *g=font_step(f,ug_utf8_next(&q),&previous,&adjust);
  width+=(float)adjust+(g?(float)g->advance:(float)f->metrics.line);}
 return width;
}
#ifdef HUD_TEST_HOOKS
/* Exercise the exact pair and advance path without a graphics context. */
int hud_test_font_layout(const unsigned char *data,size_t len,const char *s,float scale,unsigned align,
                         float *width,float *positions,size_t capacity){
 Font f={0};if(!ha_font(data,len,&f.metrics))return -1;font_pairs(&f,data,len);
 *width=font_width(&f,s);float x=ha_text_start(0,scale,align,*width);uint32_t previous=0;size_t count=0;
 for(const char *q=s;*q;){int adjust;HaGlyph *g=font_step(&f,ug_utf8_next(&q),&previous,&adjust);
  x+=adjust*scale;if(count<capacity)positions[count]=x;count++;
  x+=(g?g->advance:f.metrics.line)*scale;}
 free(f.metrics.glyphs);ug_face_free(&f.pairs);return (int)count;
}
#endif
static const char *hud_label(Hud*h,uint32_t key,const char *fallback){return h->localized?ug_strtab_or(&h->language,key,fallback):fallback;}
/* A text run uses one atlas, blend mode and tint. Its triangles stay in
 * string order, including cells that overlap the next glyph. */
static void text(Hud*h,int i,const char*s,int w,int height){
 if(i<0||!*s)return;
 HaNode*n=h->package.nodes+i;
 if(!n->valid||!n->appearance)return;
 if(n->resource>=h->package.resource_count||h->package.resources[n->resource].kind!=2||!resource_name(h,n)){
  diagnostic(h,"unresolved text resource; text omitted");return;
 }
 Font*f=font_for(h,n);if(!f)return;
 float advance=font_width(f,s);
 float x=ha_text_start(0,n->size[0],n->justification,advance);
 uint32_t previous=0;
 float vertices[HUD_TEXT_BATCH][24];
 unsigned limit=HUD_TEXT_BATCH;
#ifdef HUD_TEST_HOOKS
 if(h->test_single_glyph)limit=1;
#endif
 unsigned count=0;
 for(const char*q=s;*q;){
  int adjust;
  HaGlyph*g=font_step(f,ug_utf8_next(&q),&previous,&adjust);
  x+=adjust*n->size[0];
  if(!g){
   x+=f->metrics.line*n->size[0];
   diagnostic(h,"missing font character; advance only");
   continue;
  }
  HaGlyph cell=*g;int inside;
  if(f->cells){
   const HaGlyphCell*c=f->cells+(g-f->metrics.glyphs);
   inside=c->ok;cell.x=c->x;cell.y=c->y;
  }else inside=(unsigned)g->x+g->width<=(unsigned)f->atlas.w && (unsigned)g->y+g->height<=(unsigned)f->atlas.h;
  if(!inside)diagnostic(h,"glyph outside resolved atlas");
  else{
   /* The whole cell is independent of the advance. Only the compatibility
    * setting insets its edges. */
   HaGlyphQuad gq;
   if(ha_glyph_quad(&cell,f->inv_w,f->inv_h,x,ha_text_anchor_y(n->justification,f->metrics.line,n->size[1]),
                    n->size[0],n->size[1],h->settings.glyph_half_texel_inset,&gq) && f->atlas.id.id){
    float rect[]={(float)gq.x0,(float)gq.y0,(float)gq.x1,(float)gq.y1};
    float uv[]={(float)gq.u0,(float)gq.v0,(float)gq.u1,(float)gq.v1};
    quad_vertices(h,i,rect,uv,0,w,height,0,0,NULL,0,vertices[count]);
    if(++count==limit){draw_quads(h,i,f->atlas,0,vertices,count);count=0;}
   }
  }
  x+=g->advance*n->size[0];
 }
 if(count)draw_quads(h,i,f->atlas,0,vertices,count);
}
#ifdef HUD_TEST_HOOKS
/* Exercise an installed atlas with overlapping glyphs. The caller loads a
 * regular HUD layout before invoking this helper. */
int hud_test_text_pixels(Hud *h,const char *value,int tint,int missing,int single,
                         int w,int height,unsigned *draws) {
 if(!h || !h->hud_params || !value || !draws)return 0;
 int chosen=-1;Font *font=NULL;
 for(size_t i=0;i<h->package.count;i++) {
  HaNode *n=&h->package.nodes[i];
  if(n->kind!=HA_KIND_TEXT || !n->valid || !n->appearance ||
     n->resource>=h->package.resource_count || h->package.resources[n->resource].kind!=2 || !resource_name(h,n))continue;
  Font *candidate=font_for(h,n);if(!candidate || !candidate->atlas.id.id)continue;
  for(size_t k=0;k<candidate->metrics.count;k++)
   if(candidate->metrics.glyphs[k].code=='A' && candidate->metrics.glyphs[k].width) {
    chosen=(int)i;font=candidate;break;
   }
  if(chosen>=0)break;
 }
 if(chosen<0)return 0;
 HaNode *node=&h->package.nodes[chosen], saved=*node;
 size_t count=font->metrics.count;
 HaGlyph *original=malloc(count*sizeof *original);
 if(!original)return 0;
 memcpy(original,font->metrics.glyphs,count*sizeof *original);
 for(size_t k=0;k<count;k++) {
  font->metrics.glyphs[k].advance=2;
  /* Prevent '?' fallback in the missing-glyph case. */
  if(missing && font->metrics.glyphs[k].code=='?')font->metrics.glyphs[k].code=0xfffe;
 }
 node->size[0]=1;node->size[1]=1;node->justification=0;
 float origin[3]={0},point[3];ha_point(&h->package,(size_t)chosen,origin,point,0);
 float old_offset[2]={h->text_offset[0],h->text_offset[1]};
 unsigned char old_tint[4];memcpy(old_tint,h->tint_rgba,4);
 int old_tint_on=h->tint_on;float old_clip[4];memcpy(old_clip,h->clip,sizeof old_clip);
 HudParams old_params=*h->hud_params;
 unsigned old_resolved=h->resolved,old_drawn=h->drawn,old_reported=h->reported;
 char old_missing[sizeof h->missing];memcpy(old_missing,h->missing,sizeof old_missing);
 unsigned old_single=h->test_single_glyph,old_draws=h->test_draws;
 h->text_offset[0]=-point[0]-250;h->text_offset[1]=-point[1];
 h->tint_on=1;h->tint_rgba[0]=tint?75:255;h->tint_rgba[1]=tint?220:255;
 h->tint_rgba[2]=255;h->tint_rgba[3]=tint?170:255;
 memset(h->clip,0,sizeof h->clip);
 RhiStateSnapshot state;rhi_cmd_save_state(&state);
 h->hud_params->halfSize[0]=w*.5f;h->hud_params->halfSize[1]=height*.5f;
 h->test_single_glyph=!!single;h->test_draws=0;
 text(h,chosen,value,w,height);
 *draws=h->test_draws;
 h->test_single_glyph=old_single;h->test_draws=old_draws;
 *h->hud_params=old_params;rhi_cmd_restore_state(&state);
 h->text_offset[0]=old_offset[0];h->text_offset[1]=old_offset[1];
 memcpy(h->tint_rgba,old_tint,4);h->tint_on=old_tint_on;memcpy(h->clip,old_clip,sizeof old_clip);
 h->resolved=old_resolved;h->drawn=old_drawn;h->reported=old_reported;
 memcpy(h->missing,old_missing,sizeof old_missing);
 *node=saved;memcpy(font->metrics.glyphs,original,count*sizeof *original);free(original);
 return 1;
}
#endif

static void text_lines(Hud *h,int i,char *value,int w,int height) {
 if(i<0)return;
 HaNode *n=&h->package.nodes[i];int count=1;
 for(char *p=value;*p;p++)if(*p=='\n'||*p=='^'){*p='\n';count++;}
 Font *face=count>1 && n->resource<h->package.resource_count && h->package.resources[n->resource].kind==2?font_for(h,n):NULL;
 float step=face?(float)(face->metrics.line*n->size[1]):0;
 float y=h->text_offset[1];h->text_offset[1]=y-step*(count-1)*.5f;
 for(char *line=value;line;){char *next=strchr(line,'\n');if(next)*next++=0;text(h,i,line,w,height);h->text_offset[1]+=step;line=next;}
 h->text_offset[1]=y;
}
/* The installed language strings use caret or newline for a line break. */
static void satellite_text(Hud*h,int i,const char*s,int w,int height){
 if(i<0||!s)return;
 HaNode *n=h->package.nodes+i; Font *f=font_for(h,n);if(!f)return;
 float saved=n->position[1], pitch=(float)f->metrics.line;
 if(n->justification&8u){ /* bottom: the authored anchor is below the last line */
  int rows=1;for(const char *q=s;*q;q++)rows+=*q=='^'||*q=='\n';
  n->position[1]-=(float)rows*pitch*n->size[1];
 }
 char line[1024];
 while(*s){
  size_t len=0;while(s[len]&&s[len]!='^'&&s[len]!='\n'&&len+1<sizeof line)len++;
  memcpy(line,s,len);line[len]=0;text(h,i,line,w,height);s+=len;
  if(*s=='^'||*s=='\n')s++;
  n->position[1]+=pitch*n->size[1];
 }
 n->position[1]=saved;
}
static const char *rank_suffix(Hud *h,int position,const char *fallback){
 static const char *keys[]={"ORDINAL_FIRST","ORDINAL_SECOND","ORDINAL_THIRD","ORDINAL_FOURTH","ORDINAL_FIFTH","ORDINAL_SIXTH"};
 return position>=1&&position<=6?hud_label(h,ug_hash_upper(keys[position-1]),fallback):fallback;
}
/* Sample the authored Highlight at the age of the last scoring event.
 * This keeps multiple renders of one simulation tick identical. */
static void drift_highlight(Hud *h,HudAnimation *a,HaNode *n,float age){
 if(!(age>=0))return;
 const UgScript *sc=ug_player_find(&a->player,ug_hash_upper("Highlight"));
 if(!sc||age>=sc->length)return;
 UgProps props=a->props;
 ug_script_apply(sc,age,&props);
 hud_host_caption_pose(n,&props);
 animation_tint(&props,h->tint_rgba);h->tint_on=1;
}
static void drift_field_style(Hud *h,const HudState *s,int k,HaNode *n){
 if(k==HR_DRIFT_TITLE||k==HR_DRIFT_CHAIN){
  int lost=s->drift_cancelled;
  n->color[0]=lost?207:202;n->color[1]=lost?48:244;n->color[2]=lost?48:138;n->color[3]=255;
 }else if(k==HR_DRIFT_NEXT&&!s->drift_next_bright){
  n->color[0]=170;n->color[1]=128;n->color[2]=0;
 }else if(k==HR_DRIFT_MULTIPLIER)drift_highlight(h,&h->drift_gain,n,s->drift_gain_age_ms);
 else if(k==HR_DRIFT_TOTAL)drift_highlight(h,&h->drift_bank,n,s->drift_bank_age_ms);
 else if(k==HR_DRIFT_TOTAL_LABEL)drift_highlight(h,&h->drift_total_label,n,s->drift_bank_age_ms);
}
/* Drag has distinct bottom-aligned anchors for the rank, suffix and field size.
 * Other layouts retain the shared corner used to keep rank and lap text apart. */
static void race_text(Hud*h,const HudState*s,int w,int height,int compact_angle){
 char buf[512];
 int drag_rank=h->layout_mode==2 && h->race_nodes[HR_ORDINAL]>=0 && h->race_nodes[HR_CARS]>=0;
 for(int k=0;k<HR_FIELD_COUNT;k++){
  int i=s->drift_panel&&k==HR_DRIFT_CHAIN?h->drift_points:h->race_nodes[k];
  if(i<0||(!drag_rank&&(k==HR_ORDINAL||k==HR_CARS)))continue;
  if(k==HR_SHIFT_GRADE){
   if(!h->drag_caption.player.running||!h->drag_caption_text)continue;
   HaNode *caption=&h->package.nodes[i];
   HaNode saved=*caption;
   unsigned char tint[4];memcpy(tint,h->tint_rgba,sizeof tint);
   int tint_on=h->tint_on;
   hud_host_caption_pose(caption,&h->drag_caption.props);
   animation_tint(&h->drag_caption.props,h->tint_rgba);h->tint_on=1;
   text(h,i,h->drag_caption_text,w,height);
   h->tint_on=tint_on;memcpy(h->tint_rgba,tint,sizeof tint);
   *caption=saved;
   continue;
  }
  if(k==HR_DRIFT_COMMENT && s->drift_panel && !s->hide_score && s->drift_comment){
   const char *comment=ug_strtab_get(&h->language,s->drift_comment);
   if(comment&&*comment)text(h,i,comment,w,height);
   continue;
  }
  if(k==HR_BANNER && s->race_over_text && s->race_over_text[0])
   snprintf(buf,sizeof buf,"%s",s->race_over_text);
  else if(!hud_race_text(s,k,buf))continue;
  const char *caption=NULL;
  if(k==HR_LAP_LABEL&&s->circuit&&!s->network_outrun)caption=hud_label(h,0x0018b36fu,buf);
  else if(k==HR_LAP_LABEL&&s->drift_panel)caption=hud_label(h,0xb1ee4ca9u,buf);
  else if(k==HR_TIME_LABEL&&!s->network_outrun)caption=hud_label(h,s->drift_panel?0x001d380eu:0x32a2cd8eu,buf);
  else if(k==HR_TIME&&s->drift_panel&&s->race_phase==HUD_RACE_COUNTDOWN)caption=hud_label(h,0x61c9b7a2u,buf);
  else if(k==HR_DRIFT_TOTAL_LABEL)caption=hud_label(h,0x86ffe723u,buf);
  else if(k==HR_DRIFT_TITLE)caption=hud_label(h,0xa46aaea8u,buf);
  else if(k==HR_DRIFT_BEST_LABEL)caption=hud_label(h,0x3298de8du,buf);
  else if(k==HR_DRIFT_GAIN){
   if(s->drift_multiplier>=5)caption=hud_label(h,0xcc62c8beu,buf);
   else {
    const char *label=ug_strtab_get(&h->language,0xe03ef7a4u);
    const char *slot=label?strstr(label,"%d"):NULL;
    if(slot && slot-label<256)
     snprintf(buf,sizeof buf,"%.*s%d%s",(int)(slot-label),label,1+(int)fmaxf(1,s->drift_multiplier),slot+2);
   }
  }
  if(caption&&caption!=buf)snprintf(buf,sizeof buf,"%s",caption);
  if(k==HR_COUNT){
   if(h->localized&&!strcmp(buf,"GO!"))caption=hud_label(h,0x00000535u,buf);
   if(caption&&caption!=buf)snprintf(buf,sizeof buf,"%s",caption);
  }
  if(k==HR_BANNER&&h->localized){
   uint32_t key=0;
   if(!strcmp(buf,"Winner!")||!strcmp(buf,"WINNER"))key=0xe815bc6du;
   else if(!strcmp(buf,"FINISHED"))key=0xd4293449u;
   else if(!strcmp(buf,"ENGINE BLOWN"))key=0x7449d26du;
   if(key){const char *label=hud_label(h,key,buf);if(label!=buf)snprintf(buf,sizeof buf,"%s",label);}
   else if(strstr(buf,"Your time: ")){
    char time[sizeof buf];snprintf(time,sizeof time,"%s",strstr(buf,"Your time: ")+11);
    const char *place=!strncmp(buf,"Winner!",7)?hud_label(h,0xe815bc6du,"Winner!"):
                      !strncmp(buf,"FINISHED",8)?hud_label(h,0xd4293449u,"FINISHED"):"";
    int used=snprintf(buf,sizeof buf,"%s%s%s ",place,place[0]?"\n":"",hud_label(h,0xc2878ebcu,"Your time:"));
    if(used>=0&&(size_t)used<sizeof buf)snprintf(buf+used,sizeof buf-(size_t)used,"%s",time);
   }
   for(char *line=buf;*line;line++)if(*line=='^')*line='\n';
  }
  if(k==HR_BANNER){
   const char *key=hud_outcome_key(s);
   const char *label=key?ug_strtab_get(&h->language,ug_hash_upper(key)):NULL;
   if(key && s->race_failure==RR_FAIL_KNOCKOUT && s->race_phase==HUD_RACE_FAILED &&
      (!label || !label[0]))label="You were knocked out!";
   hud_outcome_apply(buf,sizeof buf,label);
  }
  if(k==HR_DRIFT_ANGLE&&s->hide_gauge)continue;
  HaNode*n=h->package.nodes+i;HaNode saved=*n;
  if(s->drift_panel)drift_field_style(h,s,k,n);
  if(drag_rank&&(k==HR_POSITION||k==HR_ORDINAL||k==HR_CARS)){
   if(k==HR_ORDINAL){
    const char *suffix=rank_suffix(h,s->position,buf);
    if(suffix!=buf)snprintf(buf,sizeof buf,"%s",suffix);
   }
   if(n->justification&8u){
    Font *f=font_for(h,n);
    if(f)n->position[1]-=(float)f->metrics.line*n->size[1];
   }
  }else if(k==HR_POSITION){
   char ordinal[64],cars[64];hud_race_text(s,HR_ORDINAL,ordinal);hud_race_text(s,HR_CARS,cars);
   snprintf(buf,sizeof buf,"%d%.24s %.16s",s->position,rank_suffix(h,s->position,ordinal),cars);
   int corner=node_resource(h,h->layout_mode==2?"Drag_Position_Backing_01.tga":"3rdperson_BoxCorner.tga");
   int right=h->race_nodes[HR_TIME]>=0?h->race_nodes[HR_TIME]:h->race_nodes[HR_LAPS];
   if(corner>=0&&right>=0){float z[3]={0},p[3],c[3],r[3];ha_point(&h->package,i,z,p,0);ha_point(&h->package,corner,z,c,0);ha_point(&h->package,right,z,r,0);
    h->text_offset[0]=r[0]-p[0];h->text_offset[1]=c[1]-h->package.nodes[corner].size[1]*.25f-p[1];n->justification=2;}
  }
  if(k==HR_DRIFT_ANGLE&&compact_angle&&h->drift_angle_left>=0){
   float zero[3]={0},split[3],compact[3];
   ha_point(&h->package,(size_t)h->drift_angle_left,zero,split,0);
   ha_point(&h->package,(size_t)h->drift_angle_compact,zero,compact,0);
   h->text_offset[0]=compact[0]-split[0]+(float)(fit_shift(h,h->drift_angle_compact,w,height)-fit_shift(h,h->drift_angle_left,w,height));
   h->text_offset[1]=compact[1]-split[1];
  }
  if(k==HR_BANNER){
   if(hud_outcome_mode(s) && h->result.player.cur){
    memcpy(n->size,h->result.props.w+UG_P_SIZE,sizeof n->size);
    memcpy(n->position,h->result.props.w+UG_P_POS,sizeof n->position);
    memcpy(n->quaternion,h->result.props.w+UG_P_ROT,sizeof n->quaternion);
    animation_tint(&h->result.props,h->tint_rgba);
   }else memset(h->tint_rgba,255,4);
   h->tint_on=1;
  }
  if(k==HR_COUNT){   /* each number fades out while it grows to three times its size */
   float phase=0;hud_race_count(s,&phase);
   n->size[0]=n->size[1]=1+2*phase;
   memcpy(h->tint_rgba,n->color,3);h->tint_rgba[3]=(unsigned char)lroundf(255*cosf(phase*(float)M_PI*.5f));h->tint_on=1;
  }
  if(k==HR_BANNER)text_lines(h,i,buf,w,height);
  else text(h,i,buf,w,height);
  *n=saved;h->tint_on=0;h->text_offset[0]=h->text_offset[1]=0;
 }
}
/* Split and lap notices. The colour and movement are the package's own scripts,
 * sampled at the notice's age so that a paused picture does not move. */
static void notice_text(Hud*h,const HudState*s,int w,int height){
 const RnView *v=&s->notices;char buf[64];
 if(v->split && h->split_node>=0 && race_split_text(v->split_seconds,buf)){
  HaNode *n=h->package.nodes+h->split_node,saved=*n;
  UgPlayer player=h->split_animation.player;UgProps props=h->split_animation.props;
  if(ug_player_start(&player,ug_hash_upper(v->split_red?"ZoominRed":"ZoominGreen"),&props)){
   ug_player_update(&player,(float)(v->split_age*1000),&props);
   hud_host_caption_pose(n,&props);
   memcpy(n->quaternion,props.w+UG_P_ROT,sizeof n->quaternion);
   animation_tint(&props,h->tint_rgba);h->tint_on=1;
  }
  text(h,h->split_node,buf,w,height);*n=saved;h->tint_on=0;
 }
 if(v->lap && h->lap_text>=0 && hud_race_clock_format(v->lap_seconds,buf)){
  const char *title=ug_strtab_get(&h->language,v->lap_best?0xa8247197u:0xfc1b498au);
  if(title)text(h,h->lap_title,title,w,height);
  text(h,h->lap_text,buf,w,height);
 }
}
/* Gap sampling is independent of the name/gap presentation cycle. */
static void leaderboard_text(Hud*h,const HudState*s,int w,int height){
 int n=s->leaderboard_count;if(n<2||n>6)return;
 if(h->split_slot>=0){
  if(s->leaderboard_downhill && n==2 && !s->hide_leaderboard){
   char gap[64];hud_race_drift_gap(s,h->split_slot,gap);
   text(h,h->leaderboard_data[0],gap,w,height);
  }
  return;
 }
 if(!s->network_outrun&&!s->leaderboard_drift)hud_race_gaps_step(&h->leaderboard_gaps,s);
 if(s->hide_leaderboard)return;
 int order[6];hud_race_leaderboard_order(s,order);
 int own=0;while(own<n && order[own]!=0)own++;
 for(int row=0;row<n&&row<4;row++){
  char rank[16],value[64];int shown=row==3 && own>=4 && !s->network_outrun?own:row;
  int car=order[shown];
  if(s->network_outrun)rank[0]=0; /* multiplayer live ranks remain untraced */
  else snprintf(rank,sizeof rank,"%d :",shown+1);
  hud_race_leaderboard_text(&h->leaderboard_gaps,s,car,value);
  text(h,h->leaderboard_rank[row],rank,w,height);
  HudAnimation *a=&h->leaderboard_animation[row][0];
  if(ug_player_start(&a->player,hud_race_leaderboard_script(!car),&a->props)){
   animation_tint(&a->props,h->tint_rgba);h->tint_on=1;
  }
  text(h,h->leaderboard_data[row],value,w,height);h->tint_on=0;
 }
}
static int map_vertex(Hud*h,double x,double y,float*v){
 HaMapFrame*f=&h->pick_frame;double p[2];if(!hud_race_map_point(f,x,y,p))return 0;
 double mask_uv[2];
 if(!map_mask_uv(h,f->width,f->height,f->heading,p[0],p[1],mask_uv))return 0;
 double scale=fmin(f->width/640.0,f->height/480.0);
 v[0]=(float)(p[0]*scale*2/f->width);v[1]=(float)(-p[1]*scale*2/f->height);v[2]=v[3]=0;
 v[4]=(float)mask_uv[0];v[5]=(float)mask_uv[1];return 1;
}
/* lines != 0: a line strip of `count` points (map route, drawn at width 2).
   Otherwise a TRIANGLE_FAN of `count` (<= 4) points (opponent markers). */
static void map_vertices(Hud*h,const float*v,int count,int lines,float r,float g,float b){
 if(count<2||(lines&&count>HA_LIMIT+1))return;   /* a closed HA_LIMIT-point route is HA_LIMIT+1 verts */
 h->hud_params->roads=2;
 h->hud_params->tint[0]=r;h->hud_params->tint[1]=g;h->hud_params->tint[2]=b;h->hud_params->tint[3]=1;
 h->hud_params->dialClip[0]=h->hud_params->dialClip[1]=h->hud_params->dialClip[2]=h->hud_params->dialClip[3]=0;
 rhi_buffer_replace(h->vbo,(size_t)count*6*sizeof(float),v);
 rhi_cmd_bind_vertex_buffer(0,h->vbo,0);
 if(lines){rhi_cmd_bind_pipeline(h->line_pipe);rhi_cmd_bind_index_buffer(h->line_ibo);rhi_cmd_draw_indexed((uint32_t)(count-1)*2,0);}
 else{rhi_cmd_bind_pipeline(h->tri_pipe);rhi_cmd_bind_index_buffer(h->ibo);rhi_cmd_draw_indexed(6,0);}
}
/* M9: composed logical extent of an image node (parent scale included). */
static int node_extent(Hud*h,int i,double out[2]){
 if(i<0)return 0;
 HaNode*n=h->package.nodes+i;float hw=n->size[0]/2,hh=n->size[1]/2;
 float l[4][3]={{-hw,0,0},{hw,0,0},{0,-hh,0},{0,hh,0}},p[4][3];for(int j=0;j<4;j++)ha_point(&h->package,(size_t)i,l[j],p[j],0);
 out[0]=hypot(p[1][0]-p[0][0],p[1][1]-p[0][1]);out[1]=hypot(p[3][0]-p[2][0],p[3][1]-p[2][1]);
 return isfinite(out[0])&&isfinite(out[1])&&out[0]>0&&out[1]>0;
}
/* M9: one pooled icon node's art at output pixel (px,py), its composed authored size,
   rotated `angle_cw` radians screen-clockwise, tinted rgb with the authored alpha.
   Not mask-clipped: clamped icons sit on the ring. Returns 1 when drawn. */
static int icon_quad(Hud*h,int i,double px,double py,double angle_cw,const unsigned char rgb[3],int width,int height){
 Texture t=node_texture(h,i);double ext[2];if(!t.id.id||!node_extent(h,i,ext))return 0;
 HaNode*n=h->package.nodes+i;double scale=fmin(width/640.0,height/480.0),hw=ext[0]*scale/2,hh=ext[1]*scale/2,c=cos(angle_cw),sn=sin(angle_cw);
 float v[24];
 for(int j=0;j<4;j++){double a=(j==1||j==2)?1:0,b=j>=2?1:0,x=(a*2-1)*hw,y=(b*2-1)*hh,X=px+x*c-y*sn,Y=py+x*sn+y*c;
  v[j*6]=(float)(X*2/width-1);v[j*6+1]=(float)(1-Y*2/height);
  v[j*6+2]=(float)(n->uv[0]+a*(n->uv[2]-n->uv[0]));v[j*6+3]=(float)(n->uv[1]+b*(n->uv[3]-n->uv[1]));v[j*6+4]=(float)a;v[j*6+5]=(float)b;}
 h->hud_params->roads=0;
 h->hud_params->tint[0]=rgb[0]/255.0f;h->hud_params->tint[1]=rgb[1]/255.0f;h->hud_params->tint[2]=rgb[2]/255.0f;h->hud_params->tint[3]=n->color[3]/255.0f;
 h->hud_params->dialClip[0]=h->hud_params->dialClip[1]=h->hud_params->dialClip[2]=h->hud_params->dialClip[3]=0;
 rhi_buffer_replace(h->vbo,sizeof v,v);
 rhi_cmd_bind_pipeline(ha_blend_pipe(t.blend,0)==HA_PIPE_ADD?h->add_pipe:h->tri_pipe);rhi_cmd_bind_vertex_buffer(0,h->vbo,0);rhi_cmd_bind_index_buffer(h->ibo);
 rhi_cmd_bind_texture(0,t.id);rhi_cmd_draw_indexed(6,0);
 h->resolved|=1u<<19;h->drawn|=1u<<19;return 1;
}
/* M9: place a world point on the minimap (off-window points clamp to the ring) and
   draw kind/variant's pooled art in its legend tint. No legend tint, no art or an
   invalid point: nothing is drawn (fail closed). */
static int map_icon(Hud*h,int kind,int variant,double wx,double wy,double angle_cw,double ring,int width,int height){
 unsigned char rgb[3];double at[2];
 if(kind<0||kind>HMI_GPS||h->icon_node[kind]<0||!hud_minimap_tint(kind,variant,rgb))return 0;
 int placed=hud_minimap_place(&h->pick_frame,wx,wy,ring,at);
 /* [inferred] only the GPS target and rivals stay on the ring when out of range; map
    locations (events, shops, showcase, start) show only inside the window, else the
    ring fills with every race in the city. */
 if(!placed||(placed==2&&kind!=HMI_GPS&&kind!=HMI_RIVAL))return 0;
 return icon_quad(h,h->icon_node[kind],at[0],at[1],angle_cw,rgb,width,height);
}
static void satellite_props(HaNode *n,const UgProps *p){
 memcpy(n->position,p->w+UG_P_POS,sizeof n->position);
 memcpy(n->size,p->w+UG_P_SIZE,sizeof n->size);
 memcpy(n->quaternion,p->w+UG_P_ROT,sizeof n->quaternion);
 for(int i=0;i<4;i++)n->color[i]=ug_clamp8(p->w[UG_P_COLOR+i]);
}
static void satellite_circle(Hud*h,const HudState*s,double ring,int width,int height){
 double at[2];int root=h->satellite_ring[0];
 if(root<0||!hud_minimap_place(&h->pick_frame,s->nav_target_x,s->nav_target_y,ring,at))return;
 HaNode *group=h->package.nodes+root,saved_group=*group;
 satellite_props(group,&h->satellite_selector[0].props);
 double scale=fmin(width/640.0,height/480.0);
 at[0]+=(group->position[0]-saved_group.position[0])*scale;
 at[1]+=(group->position[1]-saved_group.position[1])*scale;
 for(int k=1;k<3;k++){
  int i=h->satellite_ring[k];if(i<0)continue;
  HaNode *n=h->package.nodes+i,saved=*n;
  satellite_props(n,&h->satellite_selector[k].props);
  float zero[3]={0},origin[3],point[3];
  ha_point(&h->package,(size_t)root,zero,origin,0);
  ha_point(&h->package,(size_t)i,zero,point,0);
  unsigned char rgb[3]={n->color[0],n->color[1],n->color[2]};
  icon_quad(h,i,at[0]+(point[0]-origin[0])*scale,at[1]+(point[1]-origin[1])*scale,0,rgb,width,height);
  *n=saved;
 }
 *group=saved_group;
}
static void map_overlay(Hud*h,const HudState*s,int show_route){
 if(!h->pick_frame.enabled)return;
 int width=h->pick_frame.width,height=h->pick_frame.height;
 double ring=h->settings.icon_ring*fmin(width/640.0,height/480.0);
 if(!isfinite(ring)||ring<0)ring=0;
 float vertices[(HA_LIMIT+1)*6];
 /* shortcut: overlays accept up to HA_LIMIT points; stream larger decoded courses when needed. */
 if(show_route&&s->racing&&s->route_xy&&s->route_n>1&&s->route_n<=HA_LIMIT){
  int ok=1;for(int i=0;i<s->route_n;i++)if(!map_vertex(h,s->route_xy[i*2],s->route_xy[i*2+1],vertices+i*6)){ok=0;break;}
  if(ok){int n=s->route_n;if(s->route_loop){memcpy(vertices+n*6,vertices,6*sizeof(float));n++;}
   map_vertices(h,vertices,n,1,.2f,.8f,1);}
 }
 /* M9: host icons (events, shops, showcase, start, GPS), then the GPS target, then rivals on top. */
 for(int i=0;s->map_icons&&i<s->map_icon_n&&i<HA_LIMIT;i++){const HudMapIcon*m=s->map_icons+i;
  double angle=m->kind==HMI_RIVAL?hud_race_icon_angle(h->pick_frame.heading,m->heading):0;
  map_icon(h,m->kind,m->variant,m->x,m->y,angle,ring,width,height);}
 if(!s->racing&&h->split_slot<0&&s->gps_destination&&s->gps_state>=0&&s->gps_state<=4)
  satellite_circle(h,s,ring,width,height);
 else if(s->nav_active&&!s->gps_destination)map_icon(h,HMI_GPS,0,s->nav_target_x,s->nav_target_y,0,ring,width,height);
 int rival_art=s->opponent_heading&&h->icon_node[HMI_RIVAL]>=0&&node_texture(h,h->icon_node[HMI_RIVAL]).id.id;
 for(int i=0;rival_art&&i<s->opponent_n&&i<64&&s->opponent_xy;i++){
  map_icon(h,HMI_RIVAL,1,s->opponent_xy[i*2],s->opponent_xy[i*2+1],hud_race_icon_angle(h->pick_frame.heading,s->opponent_heading[i]),ring,width,height);}
 for(int i=0;!rival_art&&i<s->opponent_n&&i<64&&s->opponent_xy;i++){
  float center[6];if(!map_vertex(h,s->opponent_xy[i*2],s->opponent_xy[i*2+1],center))continue;
  /* Marker size is a display policy in world metres, following the same mask. */
  double d=h->pick_frame.window*.025;
  /* Race opponents are diamonds; free-roam rivals orange triangles. */
  const double diamond[4][2]={{-1,0},{0,-1},{1,0},{0,1}},triangle[4][2]={{-1,-.8},{1,-.8},{0,1.2},{0,1.2}};
  const double (*offsets)[2]=s->racing?diamond:triangle;int ok=1;
  for(int j=0;j<4;j++)if(!map_vertex(h,s->opponent_xy[i*2]+offsets[j][0]*d,s->opponent_xy[i*2+1]+offsets[j][1]*d,vertices+j*6))ok=0;
  if(ok)map_vertices(h,vertices,4,0,1,s->racing?.3f:.55f,s->racing?.15f:.05f);
 }
}
/* Draw the world-loading package over the last world view. Circle opacity is
   a sequential pulse; timing is inferred until the authored scripts are read. */
void hud_draw_loading(Hud *h,unsigned elapsed,int w,int height){
 if(!h || w<=0 || height<=0 || !load_layout(h,5) || !h->hud_params)return;
 RhiStateSnapshot state;rhi_cmd_save_state(&state);
 h->hud_params->halfSize[0]=w*.5f;h->hud_params->halfSize[1]=height*.5f;
 h->clip[3]=0;h->tint_on=0;
 for(size_t i=0;i<h->package.count;i++){
  HaNode *n=h->package.nodes+i;if(!n->valid||!n->appearance)continue;
  if(n->kind==HA_KIND_TEXT && n->name==0xa96c3902u){text(h,(int)i,hud_label(h,0xab0e817du,"LOADING"),w,height);continue;}
  if(n->kind!=HA_KIND_IMAGE)continue;
  const char *alias=resource_name(h,n);if(!alias)continue;
  if(strcmp(alias,"U2_loading_Circle.tga") && strcmp(alias,"U2_Menu_RoundedCorner.tga") && strcmp(alias,"U2_Menu_Box.tga"))continue;
  if(!strcmp(alias,"U2_loading_Circle.tga")){
   unsigned k=n->name-0x50d98304u;if(k>=5)continue;
   memcpy(h->tint_rgba,n->color,3);h->tint_rgba[3]=(unsigned char)(((elapsed/180)%5)==k?255:50);h->tint_on=1;
  }else h->tint_on=0;
  float rect[]={-n->size[0]/2,-n->size[1]/2,n->size[0]/2,n->size[1]/2};
  quad(h,(int)i,rect,n->uv,node_texture(h,(int)i),0,w,height,0,0,NULL,0);
 }
 h->tint_on=0;rhi_cmd_restore_state(&state);
}
/* Text with its role's tint (C1-3/E1 gear colour; others authored). */
static void role_text(Hud*h,int i,int role,int gear,int change,double speed_mps,const char*s,int w,int height){if(i<0)return;HaNode*n=h->package.nodes+i;ha_text_tint(role,gear,change,speed_mps,h->settings.gear_standstill_mps,n->color,h->settings.gear_colour,h->tint_rgba);h->tint_on=1;text(h,i,s,w,height);h->tint_on=0;}
double hud_map_window(const HudState *s, const HudSettings *settings, double extent, double scale) {
 if(s->map_window_world>0&&isfinite(s->map_window_world))
  return s->map_window_world;
 if(settings->map_window_points>0){
  int points=settings->map_window_points;
  if(points>HUD_MAP_WINDOW_POINTS)points=HUD_MAP_WINDOW_POINTS;
  double window=hud_minimap_window(settings->map_window_speed_mps,settings->map_window_world_m,
                                   points,fabs((double)s->speed_kmh)/3.6);
  return window>0&&isfinite(window)?window:500;
 }
 if(settings->map_window_m>0&&isfinite(settings->map_window_m))
  return settings->map_window_m;
 return hud_minimap_retail_window(extent,scale);
}

void hud_draw(Hud*h,const RProg*rp,GpuMesh*unused,const HudState*s,int w,int height){if(!h)return;
 h->pick_frame.enabled=0;if(!s||w<=0||height<=0)return;h->pick_frame.width=w;h->pick_frame.height=height;
 if(!load_layout(h,layout_mode(s)))return;
 {HaWidget shown;ha_widget(s->career_context,s->message_waiting!=0,h->widget_ok,1,&shown);
  /* Set 4 D4: while the authored widget is drawn, inherited message visuals are suppressed. */
  if(rp&&unused&&!s->gauge_only&&(!s->racing||s->nav_active)){HudState base=*s;
   base.racing=0;
   if(s->racing)base.notice=NULL; /* The authored race banner owns this notice. */
   if(s->racing||!ha_inherited_message_visuals(0,shown.visible,s->message_waiting!=0))base.message_waiting=0;
   hud_baseline_set_preview(h->auxiliary,h->preview&&!s->racing);
   hud_baseline_draw(h->auxiliary,rp,unused,&base,w,height);}}
 if(!h->hud_shader.id||!h->hud_params)return;
 if(!s->racing&&h->split_slot<0){
  double elapsed=s->clock_ms-h->satellite_clock;h->satellite_clock=s->clock_ms;
  float dt=isfinite(elapsed)&&elapsed>=0&&elapsed<=FLT_MAX?(float)elapsed:0;
  ug_player_update(&h->satellite_status.player,dt,&h->satellite_status.props);
  for(int k=0;k<3;k++)ug_player_update(&h->satellite_selector[k].player,dt,&h->satellite_selector[k].props);
  for(int k=0;k<3;k++)ug_player_update(&h->satellite_dish_ring[k].player,dt,&h->satellite_dish_ring[k].props);
 }
 if(h->neighbourhood_node>=0){
  double elapsed=s->clock_ms-h->neighbourhood_clock;
  h->neighbourhood_clock=s->clock_ms;
  float dt=isfinite(elapsed)&&elapsed>=0&&elapsed<=FLT_MAX?(float)elapsed:0;
  ug_player_update(&h->neighbourhood.player,dt,&h->neighbourhood.props);
  if(hud_neighbourhood_changed(&h->neighbourhood_shown,&h->neighbourhood_visible,s->neighbourhood_key,s->neighbourhood_enabled)){
   h->neighbourhood_text=s->neighbourhood_text;
   ug_player_start(&h->neighbourhood.player,ug_hash_upper("ZoomIn"),&h->neighbourhood.props);
  }
 }
 if(h->lead_node>=0&&(s->network_outrun||s->have_outrun)){
  double elapsed=s->clock_ms-h->lead_clock;h->lead_clock=s->clock_ms;
  ug_player_update(&h->lead.player,isfinite(elapsed)&&elapsed>=0&&elapsed<=FLT_MAX?(float)elapsed:0,&h->lead.props);
  if(s->outrun_lead_serial!=h->lead_serial){
   h->lead_serial=s->outrun_lead_serial;
   ug_player_start(&h->lead.player,ug_hash_upper("ZoomIn"),&h->lead.props);
  }
 }
 {
  int visible=hud_outcome_mode(s);
  double elapsed=s->clock_ms-h->result_clock;h->result_clock=s->clock_ms;
  if(visible && (visible!=h->result_visible || !isfinite(elapsed) || elapsed<0)){
   if(!ug_player_start(&h->result.player,0x657a31f6u,&h->result.props)){
    h->result.player.cur=NULL;h->result.player.running=0;
   }
  }else if(visible)ug_player_update(&h->result.player,elapsed<=FLT_MAX?(float)elapsed:0,&h->result.props);
  h->result_visible=visible;
 }
 h->resolved=h->drawn=0;
 /* Save the caller's raster state and bindings; the pipelines set everything
    the draws need (no depth/cull, source-over alpha). Restored at the end. */
 RhiStateSnapshot hud_saved; rhi_cmd_save_state(&hud_saved);
 int city_map=h->city_map.id.id!=0;
 load_race_map(h,s->racing&&h->mapnode>=0?s->race_event_id:0,s);
 map_jobs_pump(h,h->map_sync);
 int authored_map=h->race_map.id.id!=0;
 const double *origin=authored_map?h->race_map_origin:h->origin;
 double heading=s->map_heading_explicit?s->map_heading_clockwise:M_PI*.5-s->car_heading;
 int race_view=authored_map||h->race_map_scale>0;
 const double *view_origin=race_view?h->race_map_origin:h->origin;
 double view_scale=race_view?h->race_map_scale:h->city_map_scale;
 double map_window=hud_map_window(s,&h->settings,view_origin[2],view_scale);
 double mapuv[3];
 int mapon=!s->hide_map&&(authored_map||h->track_ok)&&
    ha_map(origin[0],origin[1],origin[2],s->car_x,s->car_y,heading,map_window,mapuv);
 if(!s->hide_map&&!mapon)diagnostic(h,"map suppressed: invalid input or metadata");
 int redline_art=s->have_redline_rpm?
  ha_retail_redline(s->rpm_maximum,s->rpm_redline):0;
 int scale=h->layout_mode==2?ha_retail_drag_scale(redline_art):ha_retail_tach_scale(s->rpm_maximum,redline_art);
 int skin=ha_skin(s->skin_index);
 Texture turbo_fill={0},turbo_lines={0};
 int own_fill=0,own_lines=0;
 if(!s->hide_gauge&&s->have_turbo&&h->drift_turbo_fill>=0&&h->drift_turbo_lines>=0){
  turbo_fill=image_texture(h,h->drift_turbo_fill,skin,scale,&own_fill);
  turbo_lines=image_texture(h,h->drift_turbo_lines,skin,scale,&own_lines);
 }
 int turbo_visible=turbo_fill.id.id&&turbo_lines.id.id;
 int compact_angle=!turbo_visible&&node_texture(h,h->drift_angle_compact).id.id;
 /* Capture amendments: per-frame element decisions from pure contracts. */
 const HudSettings*cfg=&h->settings;float dial[2]={0,0};int dial_ok=0;
 if(h->needle>=0&&h->package.nodes[h->needle].valid){float p[3];ha_point(&h->package,(size_t)h->needle,h->package.nodes[h->needle].pivot,p,0);float fit=fminf(w/640.0f,height/480.0f);dial[0]=(float)((p[0]+fit_shift(h,h->needle,w,height))*fit*2/w);dial[1]=-p[1]*fit*2/height;dial_ok=1;}
 double redline_start=0;int redline=s->hide_gauge?0:redline_art?1:
  ha_redline(cfg->inferred_redline,s->have_redline_rpm,s->rpm_redline,scale,&redline_start);
 if(redline<0)diagnostic(h,"inferred redline hidden: nonfinite redline RPM");
 if(redline>0&&!redline_art&&!dial_ok){diagnostic(h,"inferred redline hidden: needle rotation centre unavailable");redline=0;}
 double nos_limit=0;int nos=s->hide_gauge?0:ha_nos_level(cfg->inferred_nos_level,s->have_nos,s->have_nitro_tank,s->nitro_tank,cfg->nos_a0_degrees,cfg->nos_a1_degrees,&nos_limit);
 Texture nos_mask=node_texture(h,h->nos_mask);
 int retail_nos=h->layout_mode!=2&&!s->hide_gauge&&s->have_nos&&s->have_nitro_tank&&
  isfinite(s->nitro_tank)&&nos_mask.id.id&&h->nos_alpha>=0&&h->tach_nos>=0&&h->nos_backing>=0;
 if(nos<0)diagnostic(h,"inferred NOS level hidden: nonfinite level or span");
 if(nos>0&&(h->nos_backing<0||h->nos_alpha<0)){diagnostic(h,"NOS level targets unresolved; NOS level hidden");nos=0;}
 if(h->layout_mode==2)nos=!s->hide_gauge&&s->have_nos?
  (s->have_nitro_tank&&isfinite(s->nitro_tank)&&s->nitro_tank>0?2:1):0;
 else if(retail_nos)nos=s->nitro_tank>1?2:1;
 else if(nos==2&&!dial_ok){diagnostic(h,"NOS level arc hidden: needle rotation centre unavailable");nos=1;}
 int shift=0,pulse=HUD_DRAG_PULSE_OFF;
 unsigned char drag_needle_tint[4];
 int drag=h->layout_mode==2;
 if(drag){
  static const unsigned char fallback[4]={204,244,138,255};
  const unsigned char *authored=h->needle>=0?h->package.nodes[h->needle].color:fallback;
  pulse=hud_race_drag_pulse(s,authored,drag_needle_tint);
  update_drag_scripts(h,s,pulse);
 }
 if(!s->hide_gauge&&cfg->shift_indicator&&s->have_rpm&&
    (s->transmission!=HA_TRANSMISSION_AUTOMATIC||cfg->shift_icon_automatic)){
  shift=drag?pulse!=HUD_DRAG_PULSE_OFF:hud_race_shift_visible(s);
 }
 if(shift&&h->shift_icon<0){diagnostic(h,"shift icon target unresolved; shift indicator hidden");shift=0;}
 /* H3 item 5: flash phase restarts whenever the icon becomes visible. */
 int shift_bad_clock=0;double shift_env=drag?1.0:ha_shift_flash(cfg->shift_flash,ha_shift_elapsed(&h->shift_phase,shift>0,s->clock_ms),cfg->glow_ms_per_unit,&shift_bad_clock);
 if(shift&&shift_bad_clock)diagnostic(h,"shift icon drawn steadily lit: invalid clock or time unit");
 UgProps authored_glow={0};
 int glow_on=style_glow(h,s,&authored_glow)&&!s->hide_gauge;
 double outrun_fill=0;char outrun_text[64];int outrun=hud_race_outrun(s,&outrun_fill,outrun_text);
 if(outrun<0){diagnostic(h,"outrun distance hidden: invalid lead or goal");outrun=0;}
 char bankbuf[64];int bank=ha_bank(s->career_context,s->have_money,s->suppress_cash,(int64_t)s->money,',',h->bank_ok,bankbuf);
 if(bank<0)diagnostic(h,h->bank_ok?"negative balance: bank suppressed":"bank targets unresolved; bank hidden");
 HaWidget wid;ha_widget(s->career_context,s->message_waiting!=0,h->widget_ok,h->centre_texture.id.id!=0,&wid);
 if(wid.diagnostic)diagnostic(h,h->widget_ok?"widget centre figure texture missing; figure omitted":"widget targets unresolved; widget hidden");
 h->hud_params->halfSize[0]=w*.5f;h->hud_params->halfSize[1]=height*.5f;h->tint_on=0;h->clip[3]=0;
 if(!s->racing&&!s->nav_active&&!s->gauge_only&&h->split_slot<0&&s->gps_destination&&s->gps_state>=0&&s->gps_state<=2&&h->satellite_back[0]>=0){
  HaNode *group=h->package.nodes+h->satellite_back[0],saved_group=*group;
  satellite_props(group,&h->satellite_dish_ring[0].props);
  for(int k=1;k<3;k++){
   int i=h->satellite_back[k];if(i<0)continue;
   HaNode *n=h->package.nodes+i,saved=*n;
   satellite_props(n,&h->satellite_dish_ring[k].props);
   float rect[]={-n->size[0]/2,-n->size[1]/2,n->size[0]/2,n->size[1]/2};
   quad(h,i,rect,n->uv,node_texture(h,i),0,w,height,0,0,NULL,0);
   *n=saved;
  }
  *group=saved_group;
 }
 /* Stable insertion sort by transformed depth. Higher z first. */
 size_t count=h->package.count;size_t order[HA_LIMIT];float depthvalues[HA_LIMIT];for(size_t i=0;i<count;i++){float zero[3]={0},p[3];ha_point(&h->package,i,zero,p,0);order[i]=i;depthvalues[i]=p[2];size_t j=i;while(j&&depthvalues[order[j-1]]<depthvalues[i]){order[j]=order[j-1];j--;}order[j]=i;}
 for(size_t k=0;k<count;k++){int i=(int)order[k];HaNode*n=h->package.nodes+i;if(!n->valid||!n->appearance||n->kind!=1)continue;const char*r=resource_name(h,n);int gauge=!s->hide_gauge&&(drag_gauge(h,i)||i==h->needle||(descendant(h,i,h->gauge_root)&&r&&(skin_resource(r)||!strcmp(r,"3rdperson_rpmdial.tga")||(redline>0&&!strcmp(r,"3rdperson_redline.tga")))));int map=mapon&&(i==h->mapnode||i==h->north||i==h->player||descendant(h,i,h->border));
 int heat=!s->hide_gauge&&h->layout_mode==2&&s->have_rpm&&isfinite(s->engine_heat)&&r&&!strcmp(r,"Drag_HEAT_Fill.tga");
 int drift_angle=!s->hide_gauge&&(compact_angle?i==h->drift_angle_compact:
                 (i==h->drift_angle_left||i==h->drift_angle_right));
 int drift_turbo=turbo_visible&&(i==h->drift_turbo_fill||i==h->drift_turbo_lines||i==h->drift_turbo_dial||
                  i==h->drift_turbo_red[0]||i==h->drift_turbo_red[1]);
 int laps_box=i==h->box_laps&&hud_race_box_laps(s);
 int getaway=outrun&&(i==h->getaway_backing||i==h->getaway_lines||i==h->getaway_bar);
 int reserve=nos==2&&i==h->drag_nos_reserve&&s->nitro_tank>1;
 int nos_masked=retail_nos&&i==h->tach_nos&&s->nitro_tank>0;
 int satellite=!s->racing&&!s->nav_active&&h->split_slot<0&&s->gps_destination&&s->gps_state>=0&&s->gps_state<=2&&i==h->satellite_dish;
 int extra=satellite||laps_box||getaway||(s->wrong_way&&i==h->wrongway)||(nos>=1&&i==h->tach_nos&&!retail_nos)||nos_masked||heat||drift_angle||drift_turbo||(bank>0&&i==h->bank_backing)||(wid.backing&&i==h->widget_backing)||(wid.dpad&&i==h->widget_dpad)||(wid.centre&&i==h->widget_centre)||(wid.mail&&i==h->widget_mail)||(wid.highlight_right&&i==h->widget_highlight)||(s->engage_icon>0&&wid.visible&&(i==h->widget_up||i==h->widget_icon))||(nos>=1&&i==h->nos_backing)||(nos==2&&i==h->nos_alpha)||reserve||(shift&&i==h->shift_icon)||(glow_on&&i==h->glow_node);
 int leaderboard=s->racing&&!s->hide_leaderboard&&s->leaderboard_count>=2&&s->leaderboard_count<=6&&h->split_slot<0&&
  h->leaderboard_root>=0&&descendant(h,i,h->leaderboard_root)&&
  ((n->name>=0xfa3d7b71u&&n->name<0xfa3d7b71u+(unsigned)(s->leaderboard_count<4?s->leaderboard_count:4))||
   (n->name>=0x4fddd64cu&&n->name<0x4fddd64cu+(unsigned)(s->leaderboard_count<4?s->leaderboard_count:4)));
 int race=s->racing&&(race_image(h,i)||(s->drift_panel&&!s->hide_score&&drift_panel_image(h,i)));
 if(race&&s->hide_position&&r&&(!strcmp(r,"3rdperson_BoxCorner.tga")||!strncmp(r,"Drag_Position_Backing_",22)))race=0;
 if(!gauge&&!map&&!extra&&!leaderboard&&!race)continue;
 /* Race intro, before GO: the tachometer, its children and Drag heat. */
 if(s->gauge_only&&!gauge&&!heat&&!(extra&&descendant(h,i,h->gauge_root)))continue;
 h->tint_on=0;h->clip[3]=0;
 if(leaderboard)for(int row=0;row<4;row++)if(i==h->leaderboard_back[row]){
  int order[6],player_rank=1;hud_race_leaderboard_order(s,order);
  for(int j=0;j<s->leaderboard_count;j++)if(order[j]==0)player_rank=j+1;
  HudAnimation *a=&h->leaderboard_animation[row][1];
  if(ug_player_start(&a->player,hud_race_leaderboard_script(player_rank==row+1 || (!s->network_outrun && player_rank>4 && row==3)),&a->props)){
   animation_tint(&a->props,h->tint_rgba);h->tint_on=1;
  }
 }
 if(i==h->widget_highlight||i==h->widget_up){ha_setting_rgba(cfg->highlight_colour,h->tint_rgba);h->tint_on=1;}
 /* M9 [inferred]: icon_Wrongway is authored at alpha 0 and raised by its Fadein script; drawn at full alpha. */
 if(getaway && i==h->getaway_bar && s->outrun_lead_m<0){
  const unsigned char trailing[]={149,0,0,255};
  memcpy(h->tint_rgba,trailing,sizeof trailing);h->tint_on=1;
 }
 if(i==h->wrongway){memcpy(h->tint_rgba,n->color,3);h->tint_rgba[3]=255;h->tint_on=1;}
 if(i==h->shift_icon){
  unsigned char color[4];memcpy(color,n->color,4);
  if(drag&&h->drag_pulse.player.cur)animation_tint(&h->drag_pulse.props,color);
  ha_setting_tint(color,cfg->shift_colour,h->tint_rgba);
  h->tint_rgba[3]=drag?color[3]:(unsigned char)lround(color[3]*shift_env);h->tint_on=1;
 }
 if(i==h->nos_alpha&&h->layout_mode!=2&&!retail_nos){h->clip[0]=dial[0];h->clip[1]=dial[1];h->clip[2]=(float)(nos_limit*M_PI/180);h->clip[3]=1;}
 if(nos_masked){
  static const unsigned char fill[4]={0,90,125,150},reserve_fill[4]={0,180,250,150};
  ha_setting_rgba(s->nitro_tank>1?reserve_fill:fill,h->tint_rgba);h->tint_on=1;
  h->clip[2]=(float)(ha_retail_nos_mask_angle(s->nitro_tank)*M_PI/180);h->clip[3]=3;
  rhi_cmd_bind_texture(1,nos_mask.id);
 }
 int redline_node=gauge&&r&&!strcmp(r,"3rdperson_redline.tga");
 int drag_redline=drag&&gauge&&r&&!strcmp(r,"Drag_RPM_RED_Lines.tga");
 if(drag&&h->split_slot<0&&i==h->needle){
  memcpy(h->tint_rgba,drag_needle_tint,4);h->tint_on=1;
 }
 if(drag_redline&&h->drag_redline.player.cur){
  animation_tint(&h->drag_redline.props,h->tint_rgba);h->tint_on=1;
 }
 if(i==h->glow_node){
  Texture gt=node_texture(h,i);
  float width=authored_glow.w[UG_P_SIZE],height_px=authored_glow.w[UG_P_SIZE+1];
  float rect[]={-width/2,-height_px/2,width/2,height_px/2};
  float original[4],position[3];memcpy(original,n->quaternion,sizeof original);
  memcpy(position,n->position,sizeof position);
  memcpy(n->position,authored_glow.w+UG_P_POS,sizeof position);
  memcpy(n->quaternion,authored_glow.w+UG_P_ROT,sizeof original);
  animation_tint(&authored_glow,h->tint_rgba);h->tint_on=1;
  quad(h,i,rect,n->uv,gt,0,w,height,0,0,NULL,0);
  memcpy(n->quaternion,original,sizeof original);
  memcpy(n->position,position,sizeof position);
  continue;
 }
 if(i==h->widget_icon){
  Texture it=engage_texture(h,s->engage_icon);
  float uv[4]={0,0,1,1},rect[]={-n->size[0]/2,-n->size[1]/2,n->size[0]/2,n->size[1]/2};quad(h,i,rect,uv,it,0,w,height,0,0,NULL,0);
  continue;}
 if(i==h->widget_centre){float full[4]={0,0,1,1},rect[]={-n->size[0]/2,-n->size[1]/2,n->size[0]/2,n->size[1]/2};Texture centre=s->engage_icon>0?node_texture(h,i):h->centre_texture;if(!centre.id.id)centre=h->centre_texture;quad(h,i,rect,full,centre,0,w,height,0,0,NULL,0);continue;}
 int roads=i==h->mapnode,owned=0;
 Texture t;
 if(i==h->drift_turbo_fill)t=turbo_fill;
 else if(i==h->drift_turbo_lines)t=turbo_lines;
 else if(roads&&authored_map)t=h->race_map;
 else if(roads&&city_map)t=h->city_map;
 else t=image_texture(h,i,skin,(redline_node||drag_redline)?redline_art:scale,&owned);
 if(redline_node&&(!redline_art||(!t.id.id&&dial_ok&&
    ha_redline(cfg->inferred_redline,s->have_redline_rpm,s->rpm_redline,scale,&redline_start)>0))){
  t=node_texture(h,i);
  h->clip[0]=dial[0];h->clip[1]=dial[1];h->clip[2]=(float)(redline_start*M_PI/180);h->clip[3]=2;
 }
 float angle=0;
 if(i==h->needle){
  double rpm=s->have_rpm?hud_race_tach_rpm(s):0;
  angle=h->layout_mode==2?hud_race_drag_angle(rpm,s->rpm_maximum):
   (float)(ha_retail_tach_angle(rpm,s->rpm_maximum,scale)*M_PI/180);
 }
 if(i==h->drift_turbo_dial)
  angle=(float)(ha_retail_boost_angle(s->have_boost?s->boost:0,h->layout_mode==2)*M_PI/180);
 if(i==h->north)angle=(float)-heading;
 if(i==h->player)angle=(float)hud_race_icon_angle(heading,s->car_heading);
 if(roads){
  Texture mask=node_texture(h,h->masknode);
  if(!mask.id.id){
   diagnostic(h,"map mask missing; roads omitted");
   if(owned)rhi_texture_destroy(t.id);
   continue;
  }
  rhi_cmd_bind_texture(1,mask.id);
  if(t.id.id&&h->mask_alpha){
   HaMapFrame*f=&h->pick_frame;
   float zero[3]={0},bx[3]={1,0,0},by[3]={0,1,0},o[3],x[3],y[3];
   ha_point(&h->package,(size_t)i,zero,o,0);
   ha_point(&h->package,(size_t)i,bx,x,0);
   ha_point(&h->package,(size_t)i,by,y,0);
   f->center[0]=o[0]+fit_shift(h,i,w,height);f->center[1]=o[1];
   f->basis[0]=x[0]-o[0];f->basis[1]=x[1]-o[1];
   f->basis[2]=y[0]-o[0];f->basis[3]=y[1]-o[1];
   f->size[0]=n->size[0];f->size[1]=n->size[1];
   f->world[0]=s->car_x;f->world[1]=s->car_y;
   f->heading=heading;f->window=map_window;f->enabled=1;
  }
 }
 float rect[]={-n->size[0]/2,-n->size[1]/2,n->size[0]/2,n->size[1]/2};
 float uv[4];memcpy(uv,n->uv,sizeof uv);
 if(heat||(h->layout_mode==2&&(i==h->nos_alpha||reserve))){
  float crop=heat?(float)ha_retail_drag_heat_crop(s->engine_heat,t.h,h->split_slot>=0):
   (float)ha_retail_drag_nos_crop(s->nitro_tank,reserve,t.h,h->split_slot>=0);
  rect[1]+=(rect[3]-rect[1])*crop;uv[1]+=(uv[3]-uv[1])*crop;
 }
 if(getaway&&i==h->getaway_bar){float fraction=(float)hud_race_outrun_bar(outrun_fill,t.w);rect[2]=rect[0]+(rect[2]-rect[0])*fraction;uv[2]=uv[0]+(uv[2]-uv[0])*fraction;}
 quad(h,i,rect,uv,t,angle,w,height,i==h->player,roads,mapuv,heading);if(owned)rhi_texture_destroy(t.id);if(roads)map_overlay(h,s,!authored_map);}
 h->tint_on=0;h->clip[3]=0;
 if(!s->hide_gauge){
  char buf[32];
  if(ha_retail_speed(s->have_speed_mps?s->speed_mps:s->speed_kmh/3.6,!s->imperial_units,h->layout_mode==2,buf))text(h,h->speed,buf,w,height);
  else diagnostic(h,"speed suppressed: invalid or outside integer range");
  if(h->gear>=0){
   ha_retail_gear(s->gear,s->gear_clutch_locked,h->layout_mode==2,cfg->gear_colour,
                  h->package.nodes[h->gear].color,buf,h->tint_rgba);
   h->tint_on=1;text(h,h->gear,buf,w,height);h->tint_on=0;
  }
  text(h,h->unit,s->imperial_units?hud_label(h,0x8569ab44u,"MPH"):hud_label(h,0x8569a25fu,"KM/H"),w,height);
 }
 if(!s->gauge_only){
  StylePopupEntry entry;
  double style_now=hud_style_clock(s);
  int admitted=0;
  if(h->popup_active && h->popup_generic && h->popup_phase!=PP_FADEOUT){
   double age=style_now-h->popup_last_update;
   if(age>(h->split_slot>=0?500.0:1000.0))h->popup_active=0;
   else if(h->style_config.row[h->popup_row].timed &&
       style_popup_select(&h->popup_queue,style_now,h->split_slot>=0,h->style_queue.active!=0,0,&entry)){
    style_popup_feed(&h->popup_queue,h->popup_row,h->popup_score,h->popup_multiplier,
        h->popup_crash?HUD_STYLE_CRASH:HUD_STYLE_SHOW,1,h->popup_last_update);
    h->popup_active=0;admitted=1;
   }
  }
  if(!h->popup_active && (admitted ||
      style_popup_take(&h->popup_queue,style_now,h->split_slot>=0,h->style_queue.active!=0,&entry))){
   const StyleRow *row=&h->style_config.row[entry.row];
   hud_style_popup(h,HUD_POPUP_POWER_SLIDE,style_now);
   h->popup_generic=1;h->popup_row=entry.row;h->popup_language=row->language;
   h->popup_score=entry.score;h->popup_multiplier=entry.multiplier;h->popup_last_update=entry.updated;
   h->popup_instant=!entry.timed || entry.phase==HUD_STYLE_BANK;
   h->popup_crash=entry.phase==HUD_STYLE_CRASH;
   if(entry.award)hud_race_style_enqueue(&h->style_queue,entry.award,style_now);
  }
 }
 if(!s->gauge_only && h->popup_active){
  double style_now=hud_style_clock(s);
  const UgScript *in=NULL,*out=NULL;
  for(int k=0;k<2&&!(in&&out);k++){
   if(h->popup_nodes[k]<0)continue;
   in=ug_player_find(&h->popup_animation[k].player,ug_hash_upper("animate"));
   out=ug_player_find(&h->popup_animation[k].player,ug_hash_upper("fadeout"));
  }
  if(in&&out){
   double age=style_now-h->popup_phase_start;
   if(h->popup_instant && h->popup_drawn){h->popup_instant=0;h->popup_phase=PP_FADEOUT;h->popup_phase_start=style_now;age=0;}
   else if(h->popup_phase==PP_ANIMATE && age>=in->length)h->popup_phase=PP_HOLD;
   if(h->popup_phase==PP_FADEOUT && age>=out->length)h->popup_active=0;
   if(h->popup_crash && style_now>=h->popup_last_update+1000.0)h->popup_active=0;
   h->popup_drawn=h->popup_active;
  }
  for(int k=0;k<2&&h->popup_active&&in&&out;k++){
   int i=h->popup_nodes[k]; HudAnimation *a=&h->popup_animation[k];
   if(i<0)continue;
   double t=style_now-h->popup_phase_start; if(t<0)t=0;
   HaNode *n=&h->package.nodes[i], saved=*n;
   if(h->popup_phase!=PP_HOLD){
    uint32_t script=ug_hash_upper(h->popup_phase==PP_ANIMATE?"animate":"fadeout");
    const UgScript *sc=ug_player_find(&a->player,script);
    if(h->popup_phase==PP_FADEOUT && h->popup_crash && k){
     const UgScript *crash=ug_player_find(&a->player,ug_hash_upper("fadeoutCrash"));
     if(crash)sc=crash;
    }
    if(!sc)continue;
    ug_script_apply(sc,(float)(t<sc->length?t:sc->length),&a->props);
    memcpy(n->size,a->props.w+UG_P_SIZE,sizeof n->size);
    memcpy(n->position,a->props.w+UG_P_POS,sizeof n->position);
    memcpy(n->quaternion,a->props.w+UG_P_ROT,sizeof n->quaternion);
    animation_tint(&a->props,h->tint_rgba);h->tint_on=1;
   }
   if(!h->tint_on)h->tint_rgba[3]=255;
   int crash=h->popup_crash || h->popup_score<=0;
   h->tint_rgba[0]=crash?207:202;h->tint_rgba[1]=crash?48:244;
   h->tint_rgba[2]=crash?48:138;h->tint_on=1;
   char score[48];
   if(h->popup_generic)style_popup_format(score,sizeof score,h->popup_score,
       s->race_kind==N2_RACE_DRIFT?1:h->popup_multiplier,h->popup_crash);
   else if(h->popup_multiplier>1)snprintf(score,sizeof score,"+%dx%d",h->popup_score,h->popup_multiplier);
   else snprintf(score,sizeof score,"+%d",h->popup_score);
   text(h,i,k?score:style_popup_caption(&h->language,h->popup_language),w,height);h->tint_on=0;*n=saved;
  }
 }
 if(s->racing&&!s->gauge_only)race_text(h,s,w,height,compact_angle);
 if(s->racing&&!s->gauge_only)leaderboard_text(h,s,w,height);
 if(s->racing&&!s->gauge_only)notice_text(h,s,w,height);
 if(!s->racing&&!s->nav_active&&!s->gauge_only&&h->split_slot<0&&s->gps_destination&&s->gps_state>=0&&s->gps_state<=2){
  satellite_text(h,h->satellite_heading,ug_strtab_get(&h->language,0x96d596bcu),w,height);
  uint32_t key=s->gps_state==1?0x155409e8u:s->gps_state==2?0x31139b65u:0;
  if(key&&h->satellite_message>=0){
   HaNode *n=h->package.nodes+h->satellite_message,saved=*n;
   satellite_props(n,&h->satellite_status.props);
   satellite_text(h,h->satellite_message,ug_strtab_get(&h->language,key),w,height);
   *n=saved;
  }
 }
 if(!s->gauge_only&&h->neighbourhood_visible&&h->neighbourhood_node>=0&&h->neighbourhood_text){
  HaNode *n=&h->package.nodes[h->neighbourhood_node], saved=*n;
  memcpy(n->size,h->neighbourhood.props.w+UG_P_SIZE,sizeof n->size);
  memcpy(n->position,h->neighbourhood.props.w+UG_P_POS,sizeof n->position);
  memcpy(n->quaternion,h->neighbourhood.props.w+UG_P_ROT,sizeof n->quaternion);
  animation_tint(&h->neighbourhood.props,h->tint_rgba);h->tint_on=1;
  text(h,h->neighbourhood_node,h->neighbourhood_text,w,height);h->tint_on=0;*n=saved;
 }
 if(!s->gauge_only&&(s->network_outrun||s->have_outrun)&&s->outrun_lead_text&&h->lead_node>=0&&h->lead_serial&&h->lead.player.running&&!(s->race_over_text&&s->race_over_text[0])){
  HaNode *n=&h->package.nodes[h->lead_node], saved=*n;
  memcpy(n->size,h->lead.props.w+UG_P_SIZE,sizeof n->size);
  memcpy(n->position,h->lead.props.w+UG_P_POS,sizeof n->position);
  memcpy(n->quaternion,h->lead.props.w+UG_P_ROT,sizeof n->quaternion);
  animation_tint(&h->lead.props,h->tint_rgba);h->tint_on=1;
  char lead_text[512];snprintf(lead_text,sizeof lead_text,"%s",s->outrun_lead_text);
  text_lines(h,h->lead_node,lead_text,w,height);h->tint_on=0;*n=saved;
 }
 if(own_fill)rhi_texture_destroy(turbo_fill.id);
 if(own_lines)rhi_texture_destroy(turbo_lines.id);
 if(outrun&&!s->gauge_only){text(h,h->getaway_meters,s->imperial_units?hud_label(h,0x001578c3u,"Feet"):hud_label(h,0x6bb2d6afu,"Meters"),w,height);
  text(h,h->getaway_value,outrun_text,w,height);}
 if(bank>0&&!s->gauge_only){role_text(h,h->bank_label,HA_TEXT_BANK_LABEL,0,0,0,hud_label(h,0x3298ccdbu,ha_bank_label),w,height);role_text(h,h->bank_value,HA_TEXT_BANK_VALUE,0,0,0,bankbuf,w,height);}
 rhi_cmd_restore_state(&hud_saved);
 /* Opt-in diagnostic (--route-arrow-diag); s->route_diag is zero otherwise. */
 if(s->route_diag&&rp&&unused)hud_baseline_draw_route_diag(h->auxiliary,rp,unused,s,w,height);
}
int hud_map_frame(const Hud*h,HaMapFrame*out){
 if(!out)return 0;
 memset(out,0,sizeof *out);
 if(!h||!h->pick_frame.enabled)return 0;
 *out=h->pick_frame;return 1;
}
float hud_angle_delta(float from, float to) {
    float d = to - from;
    /* fmod alone leaves (-2pi, 2pi); fold once more to land in (-pi, pi]. */
    d = (float)fmod((double)d, 2.0 * M_PI);
    if (d <= -(float)M_PI) d += 2.0f * (float)M_PI;
    if (d >   (float)M_PI) d -= 2.0f * (float)M_PI;
    return d;
}

int hud_speed_value(float speed_kmh, int imperial) {
    if (!isfinite(speed_kmh)) return 0;
    double magnitude = fabs((double)speed_kmh);
    if (imperial) magnitude /= 1.609344;
    if (magnitude >= INT_MAX) return INT_MAX;
    return (int)magnitude;
}

float hud_tach_fraction(const HudState *s, float dial_scale) {
    if (!s || !s->have_rpm || !isfinite(s->rpm) ||
        !isfinite(dial_scale) || dial_scale <= 0) return 0;
    if (!isfinite(s->rpm_maximum) || s->rpm_maximum < 0) return 0;
    float maximum = s->rpm_maximum > 0 ? s->rpm_maximum : s->rpm_redline;
    if (!isfinite(maximum) || maximum <= 0) return 0;
    float reading = fminf(maximum, fmaxf(0, s->rpm));
    return fminf(1, reading / dial_scale);
}

void hud_map_project(float wx, float wy, float cx, float cy,
                     float radius_m, float rot, float *mx, float *my) {
    if (radius_m < 1e-3f) radius_m = 1e-3f;
    float dx = (wx - cx) / radius_m, dy = (wy - cy) / radius_m;
    float c = cosf(rot), s = sinf(rot);
    *mx = dx * c - dy * s;
    *my = dx * s + dy * c;
}

void hud_status_text(const HudState *s, char *out, int cap) {
    if (!out || cap <= 0) return;
    out[0] = 0;
    if (!s || !s->racing) return;
    if(s->race_kind==N2_RACE_DRIFT) {
        snprintf(out,(size_t)cap,"SCORE %.0f  +%.0f",s->drift_score,s->drift_chain);
    } else if(s->race_kind==N2_RACE_DRAG) {
        snprintf(out,(size_t)cap,s->engine_failed?"ENGINE BLOWN":"HEAT %d PCT%s",(int)(s->engine_heat*100),s->shift_ready?" SHIFT":"");
    } else if (s->circuit) {
        int lap = s->lap < 1 ? 1 : s->lap, laps = s->laps < 1 ? 1 : s->laps;
        if (lap > laps) lap = laps;
        snprintf(out, (size_t)cap, "LAP %d/%d", lap, laps);
    } else {
        float p = s->sprint_progress;
        if (p < 0.0f) p = 0.0f;
        if (p > 1.0f) p = 1.0f;
        snprintf(out, (size_t)cap, "%d PCT", (int)(p * 100.0f + 0.5f));
    }
}

int hud_shows_nos(const HudState *s) { return s && s->have_nos; }

int hud_shows_money(const HudState *s) {
    return s && !s->racing && s->have_money;
}

float hud_art_run_fraction(const unsigned char *rgb, int w, int h) {
    if (!rgb || w < 2 || h < 1) return 1.0f;      /* nothing to judge */
    long runs = 0, cmp = 0;
    for (int y = 0; y < h; y++)
        for (int x = 1; x < w; x++) {
            const unsigned char *a = rgb + (((long)y * w) + x - 1) * 3;
            const unsigned char *b = a + 3;
            /* 5 bits per channel: ignores dithering, keeps real edges */
            if ((a[0] >> 3) == (b[0] >> 3) && (a[1] >> 3) == (b[1] >> 3) &&
                (a[2] >> 3) == (b[2] >> 3)) runs++;
            cmp++;
        }
    return cmp ? (float)runs / (float)cmp : 1.0f;
}

void hud_place(float aspect, float anchor_x, float anchor_y,
               float off_x, float off_y, float *ndc_x, float *ndc_y) {
    if (aspect < 1e-3f) aspect = 1e-3f;
    *ndc_x = anchor_x + off_x / aspect;
    *ndc_y = anchor_y + off_y;
}


void hud_audit(const Hud*h,HudAudit*out){memset(out,0,sizeof *out);if(!h)return;out->nodes=(unsigned)h->package.count;out->resources=(unsigned)h->package.resource_count;for(size_t i=0;i<h->package.count;i++){switch(h->package.nodes[i].kind){case 1:out->images++;break;case 2:out->texts++;break;case 5:out->groups++;break;}}out->fonts=(unsigned)h->font_count;for(size_t i=0;i<h->font_count;i++)if(h->fonts[i].atlas.id.id)out->original_atlases++;out->gauge_targets=h->speed>=0&&h->gear>=0&&h->needle>=0&&h->unit>=0;out->map_targets=h->mapnode>=0&&h->masknode>=0&&h->north>=0&&h->player>=0&&h->border>=0;out->track_metadata=h->track_ok;out->resource_resolved=h->resolved;out->resource_drawn=h->drawn;
 /* M11: the 2P halves have no needle and (except the Top variants) no minimap, so
    the 1P gauge/map verdicts do not describe them. */
 if(h->split_slot>=0){out->hud2_speed=h->speed>=0;out->hud2_gear=h->gear>=0;
  out->hud2_player1=h->player>=0;out->hud2_player2=h->player2>=0;out->hud2_ring=h->border>=0;
  out->hud2_getaway=h->getaway_backing>=0&&h->getaway_lines>=0&&h->getaway_bar>=0;
  out->hud2_map=h->split_map;}}

int hud_map_pick(float x,float y,int w,int h,const HudState*s,float*wx,float*wy){return hud_baseline_map_pick(x,y,w,h,s,wx,wy);}

int hud_catalog_has(const unsigned char*data,size_t len,uint32_t key){Pack p={0};catalog(&p,data,len,0);int found=0;for(size_t i=0;i<p.slot_count;i++)if(slot_present(p.slots+i,key)){found=1;break;}free(p.slots);return found;}

int hud_pick(Hud*h,float nx,float ny,float*wx,float*wy){
 if(!h||!wx||!wy)return 0;

 HaMapFrame*f=&h->pick_frame;double screenx=(nx+1)*f->width*.5,screeny=(1-ny)*f->height*.5,result[2];if(!ha_map_pick(f,screenx,screeny,1,result)||!h->mask_alpha||h->masknode<0)return 0;
 double scale=fmin(f->width/640.0,f->height/480.0),uv[2];
 if(!map_mask_uv(h,f->width,f->height,f->heading,
                 (screenx-f->width*.5)/scale,(screeny-f->height*.5)/scale,uv))return 0;
 double px=fmax(0,fmin(h->mask_width-1,uv[0]*h->mask_width-.5)),py=fmax(0,fmin(h->mask_height-1,uv[1]*h->mask_height-.5));int ix=(int)px,iy=(int)py,jx=ix+1<h->mask_width?ix+1:ix,jy=iy+1<h->mask_height?iy+1:iy;double tx=px-ix,ty=py-iy;double coverage=(1-ty)*((1-tx)*h->mask_alpha[iy*h->mask_width+ix]+tx*h->mask_alpha[iy*h->mask_width+jx])+ty*((1-tx)*h->mask_alpha[jy*h->mask_width+ix]+tx*h->mask_alpha[jy*h->mask_width+jx]);if(coverage<=0)return 0;*wx=(float)result[0];*wy=(float)result[1];return 1;
}

#ifdef HUD_TEST_HOOKS
/* Test only (compiled with -DHUD_TEST_HOOKS, see hud.h): a HUD whose authored package is a single white image node shown as the career
 * widget backing, so the real hud_draw can be exercised with a GL context and no game data. */
Hud *hud_test_white_widget(void){
 Hud*h=calloc(1,sizeof *h);if(!h)return NULL;hud_default_settings(&h->settings);
 h->packs=h->own_packs;
 release_layout(h);   /* clears the package and sets every node index to -1 */
 HaNode*n=calloc(1,sizeof *n);HaResource*r=calloc(1,sizeof *r);Texture*t=calloc(1,sizeof *t);
 char*name=strdup("white.tga");
 if(!n||!r||!t||!name){free(n);free(r);free(t);free(name);free(h);return NULL;}
 n->kind=HA_KIND_IMAGE;n->valid=1;n->appearance=1;n->parent=-1;n->resource=0;
 n->size[0]=n->size[1]=64;n->uv[2]=n->uv[3]=1;memset(n->color,255,sizeof n->color);n->quaternion[3]=1;
 r->kind=1;r->name=name;
 unsigned char white[4]={255,255,255,255};
 t[0].id=rhi_texture_create(&(RhiTextureDesc){RHI_TEXTURE_2D,RHI_FORMAT_RGBA8,1,1,RHI_TEXTURE_SAMPLED});
 rhi_texture_upload(t[0].id,0,0,white,sizeof white);t[0].w=t[0].h=1;
 h->package.nodes=n;h->package.count=1;h->package.resources=r;h->package.resource_count=1;h->textures=t;
 h->layout_mode=0;h->layout_ready=1;h->widget_ok=1;
 h->bank_value=h->bank_label=h->bank_backing=-1;h->widget_dpad=h->widget_highlight=h->widget_centre=h->widget_mail=-1;
 h->nos_backing=h->nos_alpha=h->shift_icon=h->glow_node=-1;h->widget_backing=0;
 init_shader(h);
 return h;
}
#endif

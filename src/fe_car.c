#include "fe_rating_bars.h"
#include "fe_menu.h"
#include "fe_binding.h"
#include "car_region.h"
#include <stdio.h>
#include <string.h>
int fec_filter(FeChoice *c,int filter) {
    int cars[64], n=0, found=0;
    if (!c || !c->cat || filter<0 || filter>2 || (filter==FEM_CAR_CAREER && c->customize)) return 0;
    for(int i=0;i<c->cat->ncar && i<64;i++) {
        const GcCar *car=&c->cat->car[i];
        if(car->traffic || (!c->owned_filter && !car_region_allows((CarRegion)c->car_region,car->name)))continue;
        if(c->owned_filter ? !cr_owns(c->owned_filter,car->name) :
           (filter==FEM_CAR_CUSTOM ? !c->custom_cars[i] :
            filter==FEM_CAR_CAREER ? !(c->filter_career && cr_owns(c->filter_career,car->name)) :
            c->customize && c->custom_cars[i])) continue;
        cars[n++]=i;if(i==c->car_index)found=1;
    }
    if(!n)return 0;
    memcpy(c->cars,cars,(size_t)n*sizeof *cars);c->ncars=n;c->car_filter=filter;
    if(!found)c->car_index=c->cars[0];
    c->preview_wait=0;c->preview[0]=0;return 1;
}
int fec_open(FeChoice *c,GvScreen *s,const UgAssets *a) {
    c->ncars=0;
    c->car_region=(int)car_region_from_root(a ? a->dir : NULL);
    if(!c->filter_ready)c->car_filter=FEM_CAR_STOCK;
    if(!fec_filter(c,c->car_filter))for(int f=0;f<3;f++)if(fec_filter(c,f))break;
    if(!c->ncars){snprintf(s->status,sizeof s->status,"no player cars in catalogue");return 0;}
    int found=0;for(int i=0;i<c->ncars;i++)if(c->cars[i]==c->car_index)found=1;
    if(!found)c->car_index=c->cars[0];
    c->preview_wait=0;c->preview[0]=0;
    if(!gv_screen_load(s,a,"UI_QRCarSelect.fng"))return 0;
    for(int i=0;i<fe_binding_sets[3].count;i++)if(fe_identity_find(s->pk,&fe_binding_sets[3].identity[i])<0){
        snprintf(s->status,sizeof s->status,"car selection identity mismatch");return 0;
    }
    FeLot logos = {0};
    for (int start = 0; start < c->ncars; start += logos.n) {
        logos.n = c->ncars - start;
        if (logos.n > FEL_MAX) logos.n = FEL_MAX;
        for (int i = 0; i < logos.n; i++)
            memcpy(logos.car[i].name, c->cat->car[c->cars[start + i]].name, sizeof logos.car[i].name);
        fel_make_logos(&logos, a);
        for (int i = 0; i < logos.n; i++)
            c->make_logo[c->cars[start + i]] = logos.make_logo[i];
    }
    return 1;
}
void fec_move(FeChoice *c,int direction) {
    int at=0;while(at<c->ncars && c->cars[at]!=c->car_index)at++;
    int next=at+direction;
    if(next<0 || next>=c->ncars)return;
    c->car_index=c->cars[next];c->preview_wait=0;c->preview[0]=0;
}
void fec_sync(FeChoice *c,GvScreen *s,float seconds) {
    if(!c->cat || !c->ncars)return;
    c->preview_wait+=seconds;
    const char *name=c->cat->car[c->car_index].name;
    if(c->preview_wait>=.3f)snprintf(c->preview,sizeof c->preview,"%s",name);
    c->car_status[0]=0;
    for(int i=0;i<s->scene.n;i++) {
        UgNode *n=&s->scene.nodes[i];
        if(n->obj->guid==0xdcc1b)n->app_hidden=1;
        if(n->obj->name_hash==0xcf6f0439u || n->obj->name_hash==0xaba93d3fu)
            n->app_hidden=c->owned_filter!=NULL;
        if(n->obj->guid==0xe694b) {
            static const uint32_t keys[]={0xE798A2F7u,0xE7AB43D3u,0x8D0DAFECu};
            static const char *names[]={"Stock Cars","My Cars","Career Cars"};
            n->text_override=c->owned_filter ? "Owned Cars" : gv_text(s->assets,keys[c->car_filter],names[c->car_filter]);
        }
        /* Unimplemented stats: hide the whole group rather than show authored example values. */
        if(n->obj->guid==0xe12b4)n->app_hidden=!c->cat->car[c->car_index].rated;
        if(n->obj->guid==0xe1f56)n->app_hidden=1;
        if(n->obj->guid==0xdcac4) {
            int tex=gv_texture(s->assets,c->make_logo[c->car_index]);
            n->tex_override=tex;
            n->app_hidden=!tex;
        }
        if(n->obj->guid==0xdcac7) {
            char key[80];snprintf(key,sizeof key,"SECONDARY_LOGO_%s",name);
            int tex=gv_texture(s->assets,ug_hash_upper(key));
            n->tex_override=tex;n->app_hidden=!tex;
            if(!tex)snprintf(c->car_status,sizeof c->car_status,"car model logo unavailable: %.31s",name);
        }
        if(n->obj->guid==0xddf04 && c->split) {
            snprintf(c->split_title,sizeof c->split_title,"%s - %d",gv_text(s->assets,0xf221d7edu,"Split-Screen Car Select"),c->split);
            n->text_override=c->split_title;
        } else if(n->obj->guid==0xddf04)n->text_override=c->network ? gv_text(s->assets,0xc0bedf15u,"Select Car") : c->owned_filter ? "Car Select" :
            c->customize ? gv_text(s->assets,0x61032ce5u,"Customize Car Select") : gv_text(s->assets,ug_hash_upper("QR_CAR_SELECT_TITLE"),"Quick Race Car Select");
    }
    if(c->cat->car[c->car_index].rated)fe_rating_bars(s,c->cat->car[c->car_index].rating);
    int place=0;
    for(int i=0;i<c->ncars;i++)if(c->cars[i]==c->car_index)place=i;
    fet_rail(s,c->ncars,place);
    ug_scene_relayout(&s->scene);
}

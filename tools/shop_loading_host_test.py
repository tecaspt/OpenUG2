#!/usr/bin/env python3
"""Exercise the production shop loading gate with a deterministic loader."""
from pathlib import Path
import subprocess
import tempfile

source = Path('src/main.c').read_text()
start = source.index('            {\n                int at=g_career.at_shop;')
end = source.index('            /* Career free roam:', start)
block = source[start:end]
cleanup_start = source.index('            if (!fem_is_open(fem)) {\n                /* The preset index')
cleanup_end = source.index('            if (hud && loading_up', cleanup_start)
cleanup = next(line for line in source[cleanup_start:cleanup_end].splitlines() if 'fe_showroom_slot_set(' in line)
assert 'fem_set_loading(fem, -1);' in source[source.index('            if (shop_entry_finished)'):source.index('            if (career_enter)', source.index('            if (shop_entry_finished)'))]
assert 'if((!shop_task && !shop_finishing) || !strcmp(shop_room.file,room_file))' in source
assert 'room_file && !strcmp(shop_room.file,room_file)' in source
adopt = source.index('CarSwitchCandidate *candidate=&ready->candidate;')
release = source.index('free_car_shadow(&player_shadow);', adopt)
transfer = source.index('player_shadow=candidate->shadow;', release)
source.index('memset(&candidate->shadow,0,sizeof candidate->shadow);', transfer)
assert 'car_shadow_load(' not in source
program = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef unsigned int Uint32;
typedef struct { int value; } FeShowroom;
typedef struct { int remaining; } FeShowroomPrepared;
typedef struct { FeShowroom *room; char file[32]; } FeShowroomSlot;
typedef struct { int value; } WLoaderTask;
typedef struct { const char *root; char file[32]; int shop,obsolete; FeShowroomPrepared *prepared; } ShopRoomJob;
static struct {int active,at_shop;struct {int nshop;struct {char platform[32];} shop[2];} cd;} g_career;
static int shop_loading=1,shop_finishing,menu,busy,done,fail,opened,starts,cancelled,freed,prep_steps=2;
static Uint32 shop_loading_start,now;
static const char *dataroot="data";
enum { FEM_SCR_LOADING=1 };
static int screen;
static void *fem;
static WLoaderTask task_storage,*shop_task;
static ShopRoomJob shop_job;
static FeShowroomSlot shop_room;
static FeShowroom old_room,new_room;
static FeShowroomPrepared prep;
static int fem_is_open(void *f){(void)f;return menu;}
static int fem_screen(void *f){(void)f;return screen;}
static Uint32 SDL_GetTicks(void){return now++;}
static int shop_room_prepare(void *p){(void)p;return 1;}
static int world_loader_task_start(WLoaderTask **task,int (*run)(void *),void *data,const char *name){
    (void)run;(void)data;(void)name;if(busy)return 0;starts++;*task=&task_storage;return 1;
}
static int world_loader_task_take(WLoaderTask **task,int *result){
    if(!done)return 0;
    done=0;*task=NULL;*result=!fail;
    shop_job.prepared=fail?NULL:&prep;prep.remaining=prep_steps;return 1;
}
static void fe_showroom_prepared_free(FeShowroomPrepared *p){if(p)freed++;}
static void fe_showroom_finish_cancel(FeShowroomPrepared *p){assert(p);cancelled++;}
static int fe_showroom_finish_step(FeShowroomPrepared **p,FeShowroom **room){
    if(--(*p)->remaining>0)return 0;
    *p=NULL;*room=&new_room;return 1;
}
static void fe_showroom_free(FeShowroom *r){if(r)freed++;}
static int hud_imperial, mirror_session_profile;
static int speedo_imperial(void *f,int *p,int forced){(void)f;(void)p;return forced;}
static void career_open_shop(void *f,int imperial){(void)f;(void)imperial;opened++;}
static void fe_showroom_slot_set(FeShowroomSlot *slot,const char *root,const char *file){
    (void)root;assert(!file);slot->room=NULL;slot->file[0]=0;
}
static void closed_frame(void){if(!menu){
''' + cleanup + r'''
}}

static void frame(void){
''' + block + r'''
}
int main(void){
    g_career.active=1;g_career.cd.nshop=2;
    strcpy(g_career.cd.shop[0].platform,"A.BIN");strcpy(g_career.cd.shop[1].platform,"B.BIN");
    shop_room.room=&old_room;strcpy(shop_room.file,"OLD.BIN");
    closed_frame();assert(shop_room.room==&old_room);
    menu=1;screen=FEM_SCR_LOADING;
    busy=1;now=100;frame();assert(!shop_task && !opened && shop_room.room==&old_room);
    busy=0;frame();assert(shop_task && starts==1);
    now=1200;frame();assert(shop_task && !opened && shop_room.room==&old_room);
    g_career.at_shop=1;frame();assert(shop_job.obsolete && shop_task);
    done=1;frame();assert(shop_task && starts==2 && !opened && freed==1);
    menu=0;screen=0;done=1;now=1195;frame();assert(!shop_task && !shop_finishing && !opened && shop_room.room==&new_room);
    int ready_starts=starts;menu=0;closed_frame();assert(shop_room.room==&new_room);
    menu=1;screen=FEM_SCR_LOADING;
    now=1196;frame();assert(starts==ready_starts);assert(opened==1 && !shop_loading);
    shop_loading=1;shop_loading_start=now;g_career.at_shop=0;frame();assert(shop_task);
    menu=1;screen=0;frame();assert(shop_job.obsolete);done=1;frame();assert(!shop_task && !shop_finishing);
    menu=0;frame();assert(shop_task);fail=1;done=1;frame();assert(!shop_task && !shop_finishing && !strcmp(shop_room.file,"A.BIN") && !shop_room.room);
    int count=starts;now=shop_loading_start+1200;frame();assert(starts==count && opened==2);
    fail=0;shop_loading=1;g_career.at_shop=1;prep_steps=10;frame();assert(shop_task);
    done=1;frame();assert(shop_finishing && !shop_task);
    menu=1;screen=0;frame();assert(!shop_finishing && cancelled==1);
    shop_loading=0;menu=0;closed_frame();assert(!shop_room.room && !shop_room.file[0]);
    return 0;
}
'''
with tempfile.TemporaryDirectory(dir="build/scratch") as tmp:
    path = Path(tmp)
    (path / 'test.c').write_text(program)
    subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', str(path / 'test.c'), '-o', str(path / 'test')], check=True)
    subprocess.run([str(path / 'test')], check=True)
print('shop_loading_host_test: PASS')

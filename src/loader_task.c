#include "loader_task.h"
#include <SDL.h>
#include <stdlib.h>

/* Loader-only parser scratch is shared within each translation unit. Keep
 * ownership until join, including completed-but-not-yet-consumed requests. */
static SDL_atomic_t resident_loader_busy;

struct WLoaderTask {
    SDL_Thread *thread;
    SDL_atomic_t done;
    int (*run)(void *);
    void *data;
    int result;
};
static int loader_worker(void *data) {
    WLoaderTask *task=data;
    task->result=task->run(task->data);
    SDL_AtomicSet(&task->done,1);
    return 0;
}
int world_loader_task_start_sized(WLoaderTask **slot,int (*run)(void *),void *data,const char *name,size_t stack_size) {
    if(!slot || *slot || !run || !name)return 0;
    if(!SDL_AtomicCAS(&resident_loader_busy,0,1))return 0;
    WLoaderTask *task=calloc(1,sizeof *task);
    if(!task){SDL_AtomicSet(&resident_loader_busy,0);return 0;}
    task->run=run;task->data=data;
#if SDL_VERSION_ATLEAST(2, 0, 9)
    task->thread=stack_size ? SDL_CreateThreadWithStackSize(loader_worker,name,stack_size,task) :
                            SDL_CreateThread(loader_worker,name,task);
#else
    task->thread=stack_size ? NULL : SDL_CreateThread(loader_worker,name,task);
#endif
    if(!task->thread){free(task);SDL_AtomicSet(&resident_loader_busy,0);return 0;}
    *slot=task;return 1;
}
int world_loader_task_start(WLoaderTask **slot,int (*run)(void *),void *data,const char *name) {
    return world_loader_task_start_sized(slot,run,data,name,0);
}
int world_loader_task_take(WLoaderTask **slot,int *result) {
    if(!slot || !*slot || !result || !SDL_AtomicGet(&(*slot)->done))return 0;
    WLoaderTask *task=*slot;SDL_WaitThread(task->thread,NULL);
    *result=task->result;free(task);*slot=NULL;SDL_AtomicSet(&resident_loader_busy,0);return 1;
}
void world_loader_task_cancel(WLoaderTask **slot) {
    if(!slot || !*slot)return;
    WLoaderTask *task=*slot;SDL_WaitThread(task->thread,NULL);
    free(task);*slot=NULL;SDL_AtomicSet(&resident_loader_busy,0);
}

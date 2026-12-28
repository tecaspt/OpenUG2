#ifndef OPENUG2_LOADER_TASK_H
#define OPENUG2_LOADER_TASK_H
#include <stddef.h>
/* A shared CPU loader. All task APIs are called by the frame thread. */
typedef struct WLoaderTask WLoaderTask;
int world_loader_task_start(WLoaderTask **task, int (*run)(void *), void *data, const char *name);
int world_loader_task_start_sized(WLoaderTask **task, int (*run)(void *), void *data, const char *name, size_t stack_size);
int world_loader_task_take(WLoaderTask **task, int *result);
void world_loader_task_cancel(WLoaderTask **task);
#endif

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <assert.h>
#include <pthread.h>
#include "outspeech_alloc.h"

void *__real_malloc(size_t);
void *__real_calloc(size_t,size_t);
void *__real_realloc(void *,size_t);
void __real_free(void *);

typedef struct { void *p; size_t n; } Entry;
static Entry entries[1u<<12];
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static size_t bytes,blocks,unknown_frees,peak;
#define TOMB ((void *)(uintptr_t)1)
static size_t find(void *p,int insert) {
    size_t i=((uintptr_t)p>>4)*2654435761u & ((1u<<12)-1),tomb=(size_t)-1;
    for(size_t n=0;n<(1u<<12);n++,i=(i+1)&((1u<<12)-1)) {
        if(entries[i].p==p)return i;
        if(entries[i].p==TOMB && tomb==(size_t)-1)tomb=i;
        if(!entries[i].p)return insert && tomb!=(size_t)-1?tomb:i;
    }
    if(insert && tomb!=(size_t)-1)return tomb;
    abort();
}
static void add(void *p,size_t n) {
    if(!p)return;
    size_t i=find(p,1);if(entries[i].p && entries[i].p!=TOMB)abort();
    entries[i]=(Entry){p,n};bytes+=n;blocks++;if(bytes>peak)peak=bytes;
}
static void drop(void *p) {
    if(!p)return;
    size_t i=find(p,0);
    if(entries[i].p!=p){unknown_frees++;return;}
    bytes-=entries[i].n;blocks--;entries[i].p=TOMB;
}
void *__wrap_malloc(size_t n) { void *p=__real_malloc(n);pthread_mutex_lock(&lock);add(p,n);pthread_mutex_unlock(&lock);return p; }
void *__wrap_calloc(size_t n,size_t s) { void *p=__real_calloc(n,s);pthread_mutex_lock(&lock);add(p,n*s);pthread_mutex_unlock(&lock);return p; }
void *__wrap_realloc(void *old,size_t n) {
    if(n>PTRDIFF_MAX)return NULL;
    pthread_mutex_lock(&lock);
    size_t i=old?find(old,0):0;
    int had_old=old!=NULL;
    int tracked=old && entries[i].p==old;
    void *p=__real_realloc(old,n);
    if(p || !n) {
        if(tracked) { bytes-=entries[i].n;blocks--;entries[i].p=TOMB; }
        else if(had_old) unknown_frees++;
        add(p,n);
    }
    pthread_mutex_unlock(&lock);return p;
}
void __wrap_free(void *p) { pthread_mutex_lock(&lock);drop(p);pthread_mutex_unlock(&lock);__real_free(p); }
OutspeechAllocSnapshot outspeech_alloc_snapshot(void) {
    pthread_mutex_lock(&lock);
    OutspeechAllocSnapshot result={bytes,blocks,unknown_frees,peak};
    pthread_mutex_unlock(&lock);
    return result;
}
void outspeech_alloc_self_test(void) {
    OutspeechAllocSnapshot start=outspeech_alloc_snapshot();
    void *p=__wrap_realloc(NULL,17);assert(p);
    OutspeechAllocSnapshot leak=outspeech_alloc_snapshot();
    assert(leak.bytes==start.bytes+17 && leak.blocks==start.blocks+1);
    p=__wrap_realloc(p,29);assert(p);
    OutspeechAllocSnapshot resized=outspeech_alloc_snapshot();
    assert(resized.bytes==start.bytes+29 && resized.blocks==start.blocks+1);
    volatile size_t too_big=SIZE_MAX;
    assert(!__wrap_realloc(p,too_big));
    OutspeechAllocSnapshot failed=outspeech_alloc_snapshot();
    assert(failed.bytes==resized.bytes && failed.blocks==resized.blocks);
    __wrap_free(p);
    void *zero=__wrap_calloc(3,11);assert(zero);
    OutspeechAllocSnapshot allocated=outspeech_alloc_snapshot();
    assert(allocated.bytes==start.bytes+33 && allocated.blocks==start.blocks+1);
    void *empty=__wrap_realloc(zero,0);
    __wrap_free(empty);
    OutspeechAllocSnapshot end=outspeech_alloc_snapshot();
    assert(end.bytes==start.bytes && end.blocks==start.blocks && end.unknown_frees==start.unknown_frees);
}

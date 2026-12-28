/* The producer and consumer exchange complete batches with a known count. */
#include <assert.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include "../src/sfx_fe.c"

enum { BATCHES=1000 };
static SfxFe mixer;
static atomic_int phase;
static atomic_int done;
static void *concurrent_consumer(void *unused) {
    (void)unused; int16_t out=0;
    do { sfx_fe_render(&mixer,&out,1); }
    while(!atomic_load_explicit(&done,memory_order_acquire) ||
          atomic_load_explicit(&mixer.q_head,memory_order_relaxed)!=atomic_load_explicit(&mixer.q_tail,memory_order_acquire));
    return NULL;
}
static void *consumer(void *unused) {
    (void)unused;
    for(int batch=0;batch<BATCHES;batch++) {
        while(atomic_load_explicit(&phase,memory_order_acquire)!=1) sched_yield();
        int16_t out=0;
        sfx_fe_render(&mixer,&out,1);
        assert(out==0);
        atomic_store_explicit(&phase,0,memory_order_release);
    }
    return NULL;
}
int main(void) {
    assert(sizeof(float)==sizeof(unsigned) && atomic_is_lock_free(&mixer.volume_bits));
    atomic_init(&mixer.volume_bits,volume_bits(0));atomic_init(&mixer.q_head,0);
    atomic_init(&mixer.q_tail,0);atomic_init(&mixer.dropped,0);atomic_init(&phase,0);
    pthread_t thread;assert(!pthread_create(&thread,NULL,consumer,NULL));
    for(int batch=0;batch<BATCHES;batch++) {
        while(atomic_load_explicit(&phase,memory_order_acquire)!=0) sched_yield();
        for(int i=0;i<SFX_FE_QUEUE-1;i++) assert(sfx_fe_event(&mixer,SFX_FE_UP));
        assert(!sfx_fe_event(&mixer,SFX_FE_UP));
        atomic_store_explicit(&phase,1,memory_order_release);
    }
    assert(!pthread_join(thread,NULL));
    assert(sfx_fe_dropped(&mixer)==BATCHES*SFX_FE_QUEUE);
    unsigned before=sfx_fe_dropped(&mixer);
    atomic_init(&done,0);
    assert(!pthread_create(&thread,NULL,concurrent_consumer,NULL));
    for(int i=0;i<100000;i++) {
        sfx_fe_set_volume(&mixer,0);
        sfx_fe_event(&mixer,SFX_FE_UP);
    }
    atomic_store_explicit(&done,1,memory_order_release);
    assert(!pthread_join(thread,NULL));
    assert(sfx_fe_dropped(&mixer)-before==100000);
    return 0;
}

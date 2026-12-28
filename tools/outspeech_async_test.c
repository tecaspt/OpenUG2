/* Offline lifecycle checks for selected speech on the shared loader. */
#include "outspeech.h"
#include "loader_task.h"
#include "speech.h"
#include "outspeech_alloc.h"
#include <SDL.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static double max_step;
static double seconds(void)
{
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec+t.tv_nsec*1e-9;
}
static void record(double start)
{
    double elapsed=seconds()-start;if(elapsed>max_step)max_step=elapsed;
}
static Speech *step(OutSpeech *p,uint32_t now,int enabled)
{
    double start=seconds();Speech *s=outspeech_update(p,now,enabled);record(start);return s;
}
static void request(OutSpeech *p,uint32_t now)
{
    double start=seconds();outspeech_request(p,0x20,0x200,0,now);record(start);
}
typedef struct Block { SDL_sem *entered,*release; } Block;
static void block_decode(void *data)
{
    Block *b=data;SDL_SemPost(b->entered);assert(SDL_SemWait(b->release)==0);
}
static void wait_entered(OutSpeech *p,Block *b,uint32_t now)
{
    Uint32 limit=SDL_GetTicks()+10000;
    while(SDL_SemTryWait(b->entered)!=0) {
        assert(!step(p,now,1));assert((Sint32)(limit-SDL_GetTicks())>0);SDL_Delay(1);
    }
}
static void drain(OutSpeech *p,uint32_t now,int enabled)
{
    Uint32 limit=SDL_GetTicks()+10000;
    while(outspeech_busy(p)) {
        assert(!step(p,now,enabled));assert((Sint32)(limit-SDL_GetTicks())>0);SDL_Delay(1);
    }
}
static Speech *wait_clip(OutSpeech *p,uint32_t now)
{
    Uint32 limit=SDL_GetTicks()+10000;Speech *s;
    while(!(s=step(p,now,1))) {
        assert((Sint32)(limit-SDL_GetTicks())>0);SDL_Delay(1);
    }
    return s;
}
static int shared_block(void *data)
{
    block_decode(data);return 17;
}
static int release_shutdown(void *data)
{
    SDL_Delay(5);assert(SDL_SemPost(((Block *)data)->release)==0);return 0;
}
int main(void)
{
    assert(!outspeech_shop_blocked(0,0,0,0));
    assert(outspeech_shop_blocked(1,0,0,0));
    assert(outspeech_shop_blocked(0,1,0,0));
    assert(outspeech_shop_blocked(0,0,1,0));
    assert(outspeech_shop_blocked(0,0,0,1));

    const char *root=getenv("OPENUG2_DATA");assert(root && *root);
    assert(SDL_Init(0)==0);outspeech_alloc_self_test();
    OutSpeech *p=outspeech_create(root);assert(p);
    Block b={SDL_CreateSemaphore(0),SDL_CreateSemaphore(0)};assert(b.entered && b.release);
    outspeech_set_decode_hook(p,block_decode,&b);
    assert(!step(p,1000,1));
    request(p,1000);wait_entered(p,&b,1000);
    double start=seconds();outspeech_cancel(p);record(start);
    assert(!step(p,1000,0));assert(outspeech_busy(p));
    assert(SDL_SemPost(b.release)==0);drain(p,1000,0);
    assert(!step(p,1000,0));
    puts("leave while decoding: nonblocking cancellation, stale clip discarded: PASS");

    /* Return to roaming before a cancelled decode finishes. It must still be discarded. */
    request(p,1200);wait_entered(p,&b,1200);
    outspeech_cancel(p);
    int shop_blocked=outspeech_shop_blocked(0,1,0,0);
    assert(shop_blocked && !step(p,1200,!shop_blocked));
    shop_blocked=outspeech_shop_blocked(0,0,0,0);
    assert(!shop_blocked && !step(p,1300,!shop_blocked));
    assert(SDL_SemPost(b.release)==0);drain(p,1300,!shop_blocked);
    assert(!step(p,1300,!shop_blocked));
    puts("return to roaming before cancelled shop decode completes: PASS");

    /* A request that finishes before its deadline remains playable. */
    request(p,2000);wait_entered(p,&b,2000);assert(SDL_SemPost(b.release)==0);
    Speech *s=wait_clip(p,3499);assert(speech_samples(s));speech_destroy(s);
    puts("ready within 1.5 seconds: PASS");

    request(p,4000);wait_entered(p,&b,4000);assert(SDL_SemPost(b.release)==0);
    drain(p,5501,1);assert(!step(p,5501,1));
    puts("ready after deadline: discarded: PASS");

    /* The shared loader stays exclusive; a busy loader never causes inline decode. */
    WLoaderTask *other=NULL;assert(world_loader_task_start(&other,shared_block,&b,"speech-test-busy"));
    assert(SDL_SemWaitTimeout(b.entered,10000)==0);
    request(p,6000);assert(!step(p,6000,1));assert(!step(p,7501,1));
    assert(SDL_SemPost(b.release)==0);int result=0;
    while(!world_loader_task_take(&other,&result))SDL_Delay(1);
    assert(result==17);assert(!step(p,7501,1));
    puts("shared loader contention and expiry without inline work: PASS");

    /* A second request supersedes a blocked decode without mutating its inputs. */
    request(p,8000);wait_entered(p,&b,8000);
    request(p,8100);assert(SDL_SemPost(b.release)==0);
    wait_entered(p,&b,8100);assert(SDL_SemPost(b.release)==0);
    s=wait_clip(p,8100);assert(speech_samples(s));speech_destroy(s);
    outspeech_cancel(p);drain(p,8100,0);
    request(p,9000);wait_entered(p,&b,9000);
    SDL_Thread *release=SDL_CreateThread(release_shutdown,"speech-test-exit",&b);assert(release);
    outspeech_destroy(p);SDL_WaitThread(release,NULL);
    puts("shutdown while decoding: joins before releasing owners: PASS");
    SDL_DestroySemaphore(b.entered);SDL_DestroySemaphore(b.release);
    OutspeechAllocSnapshot held=outspeech_alloc_snapshot();
    assert(held.bytes==0 && held.blocks==0 && held.unknown_frees==0);
    assert(held.peak+(256u<<10)<4u*1024u*1024u);
    printf("async held heap peak %zu bytes; main request/update/cancel max %.3f ms\n",held.peak,max_step*1000.0);
    puts("replacement, bounded memory and full cleanup: PASS");
#ifndef __SANITIZE_THREAD__
    assert(max_step<0.002);
    puts("native main step under 2 ms: PASS");
#endif
    SDL_Quit();return 0;
}

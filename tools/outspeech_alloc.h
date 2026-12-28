#ifndef OUTSPEECH_ALLOC_H
#define OUTSPEECH_ALLOC_H
#include <stddef.h>
typedef struct OutspeechAllocSnapshot { size_t bytes, blocks, unknown_frees, peak; } OutspeechAllocSnapshot;
OutspeechAllocSnapshot outspeech_alloc_snapshot(void);
void outspeech_alloc_self_test(void);
#endif

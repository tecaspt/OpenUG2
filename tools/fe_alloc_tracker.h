#ifndef FE_ALLOC_TRACKER_H
#define FE_ALLOC_TRACKER_H
#include <stddef.h>
typedef struct FeAllocSnapshot { size_t bytes, blocks, unknown_frees; } FeAllocSnapshot;
FeAllocSnapshot fe_alloc_snapshot(void);
void fe_alloc_self_test(void);
#endif

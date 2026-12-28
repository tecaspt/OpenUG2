/* Exercise procedural wheel allocation and buffer ownership without a GPU. */
#include "render.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

void *__real_malloc(size_t size);
void *__real_calloc(size_t count, size_t size);
void __real_free(void *ptr);

static void *allocations[16];
static int allocation_calls, fail_allocation, live_allocations;
static int buffer_calls, fail_buffer, live_buffers;
static int buffers[4];

static void *record_allocation(void *ptr) {
    if (ptr) {
        assert(live_allocations < (int)(sizeof allocations / sizeof allocations[0]));
        allocations[live_allocations++] = ptr;
    }
    return ptr;
}
void *__wrap_malloc(size_t size) {
    if (++allocation_calls == fail_allocation) return NULL;
    return record_allocation(__real_malloc(size));
}
void *__wrap_calloc(size_t count, size_t size) {
    if (++allocation_calls == fail_allocation) return NULL;
    return record_allocation(__real_calloc(count, size));
}
void __wrap_free(void *ptr) {
    if (ptr) {
        int i;
        for (i = 0; i < live_allocations && allocations[i] != ptr; i++) {}
        assert(i < live_allocations);
        allocations[i] = allocations[--live_allocations];
    }
    __real_free(ptr);
}
RhiBuffer rhi_buffer_create(const RhiBufferDesc *desc) {
    assert(desc && desc->data && desc->size);
    int id = ++buffer_calls;
    assert(id <= 3);
    if (id == fail_buffer) return (RhiBuffer){0};
    buffers[id] = 1;
    live_buffers++;
    return (RhiBuffer){(uint32_t)id};
}
void rhi_buffer_destroy(RhiBuffer buffer) {
    if (!buffer.id) return;
    assert(buffer.id <= 3 && buffers[buffer.id]);
    buffers[buffer.id] = 0;
    live_buffers--;
}
static void reset_case(int alloc_failure, int buffer_failure) {
    assert(!live_allocations && !live_buffers);
    allocation_calls = buffer_calls = 0;
    fail_allocation = alloc_failure;
    fail_buffer = buffer_failure;
}
static void expect_empty(GpuMesh mesh) {
    assert(!mesh.vbo.id && !mesh.nbo.id && !mesh.cbo.id && !mesh.ibo.id);
    assert(!mesh.nidx && !mesh.cat && !mesh.trim && !mesh.texkey);
    assert(!mesh.car_material && !mesh.car_material_flags && !mesh.draw_mode);
    assert(!live_allocations && !live_buffers);
}
int main(void) {
    for (int i = 1; i <= 4; i++) {
        reset_case(i, 0);
        expect_empty(make_wheel(0.35f, 0.1f));
        assert(allocation_calls == i);
    }
    for (int i = 1; i <= 3; i++) {
        reset_case(0, i);
        expect_empty(make_wheel(0.35f, 0.1f));
        assert(buffer_calls == 3);
    }
    reset_case(0, 0);
    GpuMesh wheel = make_wheel(0.35f, 0.1f);
    assert(!live_allocations && live_buffers == 3);
    assert(wheel.vbo.id && wheel.nbo.id && wheel.ibo.id && !wheel.cbo.id);
    assert(wheel.nidx == 24 * 4 * 3 && wheel.cat == N2_CAR_TIRE);
    rhi_buffer_destroy(wheel.vbo);
    rhi_buffer_destroy(wheel.nbo);
    rhi_buffer_destroy(wheel.ibo);
    assert(!live_buffers);
    puts("make_wheel allocation and upload ownership: OK");
    return 0;
}

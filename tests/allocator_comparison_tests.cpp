#include "memory_manager/debug_heap.hpp"
#include "memory_manager/hybrid_arena.hpp"
#include "memory_manager/memory_pool.hpp"

#include <cassert>
#include <cstdlib>
#include <vector>

namespace {

void malloc_allocator_works() {
    std::vector<void*> blocks;
    blocks.reserve(128);

    for (int i = 0; i < 128; ++i) {
        blocks.push_back(std::malloc(64));
        assert(blocks.back() != nullptr);
    }

    for (void* block : blocks) {
        std::free(block);
    }
}

void arena_allocator_works() {
    memory_manager::HybridArena arena{64 * 1024};

    for (int i = 0; i < 128; ++i) {
        void* block = arena.allocate(64, 16);
        assert(block != nullptr);
    }

    assert(arena.used() >= 128 * 64);
    arena.reset();
    assert(arena.used() == 0);
}

void pool_allocator_works() {
    memory_manager::MemoryPool pool{64};
    std::vector<void*> blocks;
    blocks.reserve(128);

    for (int i = 0; i < 128; ++i) {
        blocks.push_back(pool.allocate(64, 16));
        assert(blocks.back() != nullptr);
    }

    for (void* block : blocks) {
        pool.deallocate(block, 64, 16);
    }

    assert(pool.live_count() == 0);
}

void debug_heap_allocator_works() {
    memory_manager::DebugHeap heap{"CompareHeap"};
    std::vector<void*> blocks;
    blocks.reserve(128);

    for (int i = 0; i < 128; ++i) {
        blocks.push_back(heap.allocate(64, 16));
        assert(blocks.back() != nullptr);
    }

    assert(heap.stats().live_allocations == 128);
    assert(heap.stats().allocation_count == 128);

    for (void* block : blocks) {
        heap.deallocate(block);
    }

    assert(heap.stats().live_allocations == 0);
    assert(heap.stats().deallocation_count == 128);
}

void debug_heap_tracks_more_than_raw_malloc() {
#if MEMORY_MANAGER_DEBUG
    memory_manager::DebugHeap heap{"StatsHeap"};

    void* block = heap.allocate(64, 16);
    assert(block != nullptr);
    assert(heap.stats().allocation_count == 1);
    assert(heap.stats().current_bytes == 64);

    heap.deallocate(block);
    assert(heap.stats().deallocation_count == 1);
    assert(heap.stats().live_allocations == 0);
#else
    memory_manager::DebugHeap heap{"StatsHeap"};
    void* block = heap.allocate(64, 16);
    heap.deallocate(block);
    assert(heap.stats().allocation_count == 1);
#endif
}

void all_allocators_produce_distinct_addresses() {
    memory_manager::HybridArena arena{4096};
    memory_manager::MemoryPool pool{32};
    memory_manager::DebugHeap heap{"DistinctHeap"};

    void* arena_ptr = arena.allocate(32, 16);
    void* pool_ptr = pool.allocate(32, 16);
    void* debug_ptr = heap.allocate(32, 16);
    void* malloc_ptr = std::malloc(32);

    assert(arena_ptr != pool_ptr);
    assert(pool_ptr != debug_ptr);
    assert(debug_ptr != malloc_ptr);

    pool.deallocate(pool_ptr, 32, 16);
    heap.deallocate(debug_ptr);
    std::free(malloc_ptr);
    arena.reset();
}

} // namespace

int main() {
    malloc_allocator_works();
    arena_allocator_works();
    pool_allocator_works();
    debug_heap_allocator_works();
    debug_heap_tracks_more_than_raw_malloc();
    all_allocators_produce_distinct_addresses();
    return 0;
}

#include "memory_manager/hybrid_arena.hpp"
#include "memory_manager/memory_pool.hpp"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {

constexpr int kIterations = 100'000;
constexpr std::size_t kSmallAllocation = 64;

using Clock = std::chrono::steady_clock;

template <typename Fn>
[[nodiscard]] double measure_ms(Fn&& fn) {
    const auto start = Clock::now();
    fn();
    const auto end = Clock::now();
    return std::chrono::duration<double, std::milli>(end - start).count();
}

void benchmark_allocations() {
    std::cout << "Allocation benchmark (" << kIterations << " x " << kSmallAllocation << " bytes)\n";
    std::cout << "------------------------------------------------------------\n";

    const double malloc_ms = measure_ms([] {
        std::vector<void*> pointers;
        pointers.reserve(kIterations);
        for (int i = 0; i < kIterations; ++i) {
            pointers.push_back(std::malloc(kSmallAllocation));
        }
        for (void* pointer : pointers) {
            std::free(pointer);
        }
    });

    memory_manager::HybridArena arena{kSmallAllocation * static_cast<std::size_t>(kIterations) + 4096};
    const double arena_ms = measure_ms([&arena] {
        for (int i = 0; i < kIterations; ++i) {
            [[maybe_unused]] void* pointer = arena.allocate(kSmallAllocation, 16);
        }
        arena.reset();
    });

    memory_manager::MemoryPool pool{kSmallAllocation};
    const double pool_ms = measure_ms([&pool] {
        std::vector<void*> pointers;
        pointers.reserve(kIterations);
        for (int i = 0; i < kIterations; ++i) {
            pointers.push_back(pool.allocate(kSmallAllocation, 16));
        }
        for (void* pointer : pointers) {
            pool.deallocate(pointer, kSmallAllocation, 16);
        }
    });

    std::cout << "std::malloc/free:     " << malloc_ms << " ms\n";
    std::cout << "HybridArena bump:     " << arena_ms << " ms\n";
    std::cout << "MemoryPool alloc/free:" << pool_ms << " ms\n";

    if (arena_ms > 0.0) {
        std::cout << "Arena speedup vs malloc: "
                  << (malloc_ms / arena_ms) << "x\n";
    }
    if (pool_ms > 0.0) {
        std::cout << "Pool speedup vs malloc:  "
                  << (malloc_ms / pool_ms) << "x\n";
    }
    std::cout << '\n';
}

void benchmark_deallocation() {
    std::cout << "Deallocation benchmark (" << kIterations << " releases)\n";
    std::cout << "------------------------------------------------------------\n";

    std::vector<void*> malloc_pointers(kIterations);
    for (int i = 0; i < kIterations; ++i) {
        malloc_pointers[i] = std::malloc(kSmallAllocation);
    }

    const double malloc_free_ms = measure_ms([&malloc_pointers] {
        for (void* pointer : malloc_pointers) {
            std::free(pointer);
        }
    });

    memory_manager::HybridArena arena{kSmallAllocation * static_cast<std::size_t>(kIterations) + 4096};
    for (int i = 0; i < kIterations; ++i) {
        [[maybe_unused]] void* pointer = arena.allocate(kSmallAllocation, 16);
    }

    const double arena_reset_ms = measure_ms([&arena] {
        arena.reset();
    });

    memory_manager::MemoryPool pool{kSmallAllocation};
    std::vector<void*> pool_pointers(kIterations);
    for (int i = 0; i < kIterations; ++i) {
        pool_pointers[i] = pool.allocate(kSmallAllocation, 16);
    }

    const double pool_free_ms = measure_ms([&pool, &pool_pointers] {
        for (void* pointer : pool_pointers) {
            pool.deallocate(pointer, kSmallAllocation, 16);
        }
    });

    std::cout << "std::free (individual): " << malloc_free_ms << " ms\n";
    std::cout << "HybridArena reset():    " << arena_reset_ms << " ms\n";
    std::cout << "MemoryPool free:        " << pool_free_ms << " ms\n";

    if (arena_reset_ms > 0.0) {
        std::cout << "Arena reset speedup vs std::free: "
                  << (malloc_free_ms / arena_reset_ms) << "x\n";
    }
    std::cout << '\n';
}

void report_fragmentation_story() {
    std::cout << "Fragmentation notes\n";
    std::cout << "------------------------------------------------------------\n";
    std::cout << "- General malloc/free can leave variable-size holes (external fragmentation).\n";
    std::cout << "- HybridArena keeps one contiguous block and only bumps forward.\n";
    std::cout << "- MemoryPool uses fixed 32-byte-aligned slices, so slots are uniform.\n";

    memory_manager::MemoryPool pool{78};
    std::cout << "- Example: 78-byte object -> " << pool.slice_size()
              << "-byte slice (" << pool.internal_waste_per_slice()
              << " bytes internal padding per object).\n";
}

} // namespace

int main() {
    benchmark_allocations();
    benchmark_deallocation();
    report_fragmentation_story();
    return 0;
}

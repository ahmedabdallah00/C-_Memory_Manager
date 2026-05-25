#include "memory_manager/debug_heap.hpp"

#include <cassert>
#include <cstdint>
#include <memory_resource>
#include <vector>

namespace {

void allocation_tracks_stats() {
    memory_manager::DebugHeap heap{"TestHeap"};

    void* block = heap.allocate(64, 16);
    assert(block != nullptr);
    assert(heap.stats().allocation_count == 1);
    assert(heap.stats().live_allocations == 1);
    assert(heap.stats().current_bytes == 64);

    heap.deallocate(block);
    assert(heap.stats().deallocation_count == 1);
    assert(heap.stats().live_allocations == 0);
    assert(heap.stats().current_bytes == 0);
}

void bookmark_reports_leaks() {
    memory_manager::DebugHeap heap{"LevelHeap"};

    const int level_start = memory_manager::get_memory_bookmark();

    void* leaked = heap.allocate(32, 16);
    [[maybe_unused]] void* temporary = heap.allocate(16, 16);
    (void)leaked;

    const int level_end = memory_manager::get_memory_bookmark();

    heap.deallocate(temporary);

    memory_manager::report_memory_leaks(level_start, level_end);

    assert(heap.stats().live_allocations == 1);

    heap.deallocate(leaked);
    assert(heap.stats().live_allocations == 0);
}

void works_with_pmr_string() {
    memory_manager::DebugHeap heap{"PmrHeap"};
    memory_manager::DebugMemoryResource resource{heap};

    std::pmr::string label{256, 'x', &resource};
    assert(label.size() == 256);
    assert(heap.stats().allocation_count >= 1);
}

void header_lives_before_user_pointer() {
    memory_manager::DebugHeap heap{"LayoutHeap"};

    void* user = heap.allocate(24, 8);
    const auto user_address = reinterpret_cast<std::uintptr_t>(user);
    const auto header_address = user_address - memory_manager::DebugHeap::k_header_size;
    assert(header_address % 8 == 0);
    heap.deallocate(user);
}

} // namespace

int main() {
    allocation_tracks_stats();
    bookmark_reports_leaks();
    works_with_pmr_string();
    header_lives_before_user_pointer();
    return 0;
}

#include "memory_manager/arena_resource.hpp"

#include <cassert>
#include <cstdint>
#include <memory_resource>
#include <new>
#include <vector>

namespace {

bool is_aligned(void* pointer, const std::size_t alignment) {
    return reinterpret_cast<std::uintptr_t>(pointer) % alignment == 0;
}

void allocation_bumps_cursor() {
    memory_manager::ArenaResource arena{256};

    void* first = arena.allocate(16, 8);
    void* second = arena.allocate(32, 16);

    assert(first != nullptr);
    assert(second != nullptr);
    assert(first != second);
    assert(is_aligned(first, 8));
    assert(is_aligned(second, 16));
    assert(arena.used() >= 48);
    assert(arena.stats().allocation_count == 2);
    assert(arena.stats().bytes_requested == 48);
}

void reset_rewinds_cursor() {
    memory_manager::ArenaResource arena{128};

    void* first = arena.allocate(32, 8);
    assert(arena.used() >= 32);

    arena.reset();
    assert(arena.used() == 0);

    void* after_reset = arena.allocate(32, 8);
    assert(after_reset == first);
}

void exhaustion_throws_bad_alloc() {
    memory_manager::ArenaResource arena{32};
    [[maybe_unused]] void* filled = arena.allocate(32, 8);

    try {
        [[maybe_unused]] void* too_much = arena.allocate(1, 8);
        assert(false && "expected std::bad_alloc");
    } catch (const std::bad_alloc&) {
        assert(true);
    }
}

void works_with_pmr_vector() {
    memory_manager::ArenaResource arena{4096};
    std::pmr::vector<int> values{&arena};

    for (int i = 0; i < 100; ++i) {
        values.push_back(i);
    }

    assert(values.size() == 100);
    assert(values.front() == 0);
    assert(values.back() == 99);
    assert(arena.stats().allocation_count > 0);
}

} // namespace

int main() {
    allocation_bumps_cursor();
    reset_rewinds_cursor();
    exhaustion_throws_bad_alloc();
    works_with_pmr_vector();

    return 0;
}

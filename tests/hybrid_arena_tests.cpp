#include "memory_manager/hybrid_arena.hpp"

#include <cassert>
#include <cstdint>
#include <memory>
#include <memory_resource>
#include <new>
#include <vector>

namespace {

bool is_aligned(void* pointer, const std::size_t alignment) {
    return reinterpret_cast<std::uintptr_t>(pointer) % alignment == 0;
}

struct alignas(64) WideSensorPacket {
    std::byte payload[64]{};
};

struct Behavior {
    virtual ~Behavior() = default;
    [[nodiscard]] virtual int update() const = 0;
    [[nodiscard]] virtual Behavior* clone(memory_manager::HybridArena& arena) const = 0;
};

struct DroneBehavior final : Behavior {
    explicit DroneBehavior(const int value) : value_(value) {}

    [[nodiscard]] int update() const override {
        return value_ * 2;
    }

    [[nodiscard]] Behavior* clone(memory_manager::HybridArena& arena) const override {
        return arena.create<DroneBehavior>(*this);
    }

    int value_{};
};

void commits_pages_as_cursor_moves() {
    memory_manager::HybridArena arena{64 * 1024};
    assert(arena.committed() == 0);

    void* first = arena.allocate(32, 8);
    assert(first != nullptr);
    assert(is_aligned(first, memory_manager::HybridArena::minimum_alignment));
    assert(arena.used() == 32);
    assert(arena.committed() >= arena.page_size());
    assert(arena.stats().commit_count == 1);

    [[maybe_unused]] void* second = arena.allocate(arena.page_size(), 16);
    assert(arena.committed() >= arena.page_size() * 2);
}

void reset_rewinds_without_releasing_committed_pages() {
    memory_manager::HybridArena arena{64 * 1024};

    void* first = arena.allocate(128, 16);
    const std::size_t committed = arena.committed();

    arena.reset();
    assert(arena.used() == 0);
    assert(arena.committed() == committed);

    void* after_reset = arena.allocate(128, 16);
    assert(after_reset == first);
}

void supports_over_aligned_objects() {
    memory_manager::HybridArena arena{64 * 1024};

    WideSensorPacket* packet = arena.create<WideSensorPacket>();
    assert(packet != nullptr);
    assert(is_aligned(packet, alignof(WideSensorPacket)));
}

void supports_pmr_containers() {
    memory_manager::HybridArena arena{64 * 1024};
    std::pmr::vector<int> values{&arena};

    for (int i = 0; i < 100; ++i) {
        values.push_back(i);
    }

    assert(values.size() == 100);
    assert(values.front() == 0);
    assert(values.back() == 99);
    assert(arena.stats().allocation_count > 0);
}

void supports_polymorphic_clone_without_slicing() {
    memory_manager::HybridArena arena{64 * 1024};

    Behavior* behavior = arena.create<DroneBehavior>(21);
    Behavior* copy = behavior->clone(arena);

    assert(behavior->update() == 42);
    assert(copy->update() == 42);

    arena.destroy(copy);
    arena.destroy(behavior);
}

void exhaustion_throws_bad_alloc() {
    memory_manager::HybridArena arena{4096};
    [[maybe_unused]] void* filled = arena.allocate(arena.capacity(), 16);

    try {
        [[maybe_unused]] void* too_much = arena.allocate(1, 16);
        assert(false && "expected std::bad_alloc");
    } catch (const std::bad_alloc&) {
        assert(true);
    }
}

} // namespace

int main() {
    commits_pages_as_cursor_moves();
    reset_rewinds_without_releasing_committed_pages();
    supports_over_aligned_objects();
    supports_pmr_containers();
    supports_polymorphic_clone_without_slicing();
    exhaustion_throws_bad_alloc();

    return 0;
}

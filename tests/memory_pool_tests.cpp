#include "memory_manager/memory_pool.hpp"
#include "memory_manager/memory_pool_macros.hpp"

#include <cassert>
#include <cstdint>
#include <memory_resource>
#include <new>
#include <vector>

namespace {

bool is_aligned(void* pointer, const std::size_t alignment) {
    return reinterpret_cast<std::uintptr_t>(pointer) % alignment == 0;
}

class Bullet {
public:
    MEMPOOL_DECLARE(Bullet)

    explicit Bullet(const int id) : id_(id) {}

    [[nodiscard]] int id() const noexcept {
        return id_;
    }

private:
    int id_{};
};

void slices_are_32_byte_aligned() {
    memory_manager::MemoryPool pool{78};
    assert(pool.slice_size() == 96);

    void* first = pool.allocate(78, 32);
    void* second = pool.allocate(78, 32);

    assert(is_aligned(first, memory_manager::MemoryPool::slice_alignment));
    assert(is_aligned(second, memory_manager::MemoryPool::slice_alignment));
    assert(first != second);

    pool.deallocate(first, 78, 32);
    pool.deallocate(second, 78, 32);
}

void alloc_and_free_reuse_slices() {
    memory_manager::MemoryPool pool{32};

    void* first = pool.allocate(32, 16);
    pool.deallocate(first, 32, 16);

    void* reused = pool.allocate(32, 16);
    assert(reused == first);
    assert(pool.live_count() == 1);

    pool.deallocate(reused, 32, 16);
    assert(pool.live_count() == 0);
}

void grows_when_exhausted() {
    memory_manager::MemoryPool pool{16, 4};
    const std::size_t initial_capacity = pool.capacity();

    std::vector<void*> pointers;
    pointers.reserve(initial_capacity + 1);
    for (std::size_t i = 0; i < initial_capacity + 1; ++i) {
        pointers.push_back(pool.allocate(16, 16));
    }

    assert(pool.capacity() > initial_capacity);
    assert(pool.live_count() == initial_capacity + 1);
    assert(pool.stats().block_count >= 2);

    for (void* pointer : pointers) {
        pool.deallocate(pointer, 16, 16);
    }
}

void create_and_destroy_objects() {
    memory_manager::MemoryPool pool{sizeof(int)};

    int* value = pool.create<int>(42);
    assert(*value == 42);
    pool.destroy(value);
    assert(pool.live_count() == 0);
}

void class_specific_new_uses_pool() {
    Bullet* bullet = new Bullet{7};
    assert(bullet->id() == 7);
    delete bullet;
}

} // namespace

MEMPOOL_IMPLEMENT(Bullet)

int main() {
    slices_are_32_byte_aligned();
    alloc_and_free_reuse_slices();
    grows_when_exhausted();
    create_and_destroy_objects();
    class_specific_new_uses_pool();
    return 0;
}

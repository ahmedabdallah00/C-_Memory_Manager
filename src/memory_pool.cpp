#include "memory_manager/memory_pool.hpp"

#include "memory_manager/detail/alignment.hpp"

namespace memory_manager {

MemoryPool::MemoryPool(const std::size_t object_size, const std::size_t slices_per_block)
    : object_size_(object_size),
      slice_size_(detail::round_up(object_size, slice_alignment)),
      slices_per_block_(slices_per_block),
      page_size_(detail::system_page_size()) {
    if (object_size == 0) {
        throw std::invalid_argument("MemoryPool object size must be greater than zero");
    }

    if (slices_per_block == 0) {
        throw std::invalid_argument("MemoryPool slices per block must be greater than zero");
    }

  stats_.internal_waste_bytes = static_cast<std::uint64_t>(slice_size_ - object_size_);
    grow_block();
}

std::size_t MemoryPool::object_size() const noexcept {
    return object_size_;
}

std::size_t MemoryPool::slice_size() const noexcept {
    return slice_size_;
}

std::size_t MemoryPool::live_count() const noexcept {
    return live_count_;
}

std::size_t MemoryPool::free_count() const noexcept {
    return total_slots_ - live_count_;
}

std::size_t MemoryPool::capacity() const noexcept {
    return total_slots_;
}

std::size_t MemoryPool::internal_waste_per_slice() const noexcept {
    return slice_size_ - object_size_;
}

const MemoryPoolStats& MemoryPool::stats() const noexcept {
    return stats_;
}

void* MemoryPool::do_allocate(const std::size_t bytes, const std::size_t alignment) {
    if (bytes == 0) {
        return nullptr;
    }

    if (bytes > object_size_ || alignment > slice_alignment || !detail::is_power_of_two(alignment)) {
        throw std::bad_alloc{};
    }

    if (free_list_ == nullptr) {
        grow_block();
    }

    FreeNode* const node = free_list_;
    free_list_ = node->next;

    ++live_count_;
    ++stats_.allocation_count;

    return node;
}

void MemoryPool::do_deallocate(void* const pointer, const std::size_t bytes, const std::size_t alignment) {
    if (pointer == nullptr) {
        return;
    }

    if (bytes > object_size_ || alignment > slice_alignment) {
        return;
    }

    auto* const node = static_cast<FreeNode*>(pointer);
    node->next = free_list_;
    free_list_ = node;

    --live_count_;
    ++stats_.deallocation_count;
}

bool MemoryPool::do_is_equal(const std::pmr::memory_resource& other) const noexcept {
    return this == &other;
}

void MemoryPool::grow_block() {
    const std::size_t raw_block_bytes = slice_size_ * slices_per_block_;
    const std::size_t block_bytes = detail::round_up(raw_block_bytes, page_size_);
    const std::size_t allocation_bytes = block_bytes + slice_alignment - 1;

    BlockStorage storage{
        std::make_unique<std::byte[]>(allocation_bytes),
        nullptr,
    };

    storage.base = reinterpret_cast<std::byte*>(detail::align_forward(
        reinterpret_cast<std::uintptr_t>(storage.allocation.get()),
        slice_alignment));

    const std::size_t usable_bytes = allocation_bytes - static_cast<std::size_t>(storage.base - storage.allocation.get());
    const std::size_t slots_in_block = usable_bytes / slice_size_;

    for (std::size_t slot = 0; slot < slots_in_block; ++slot) {
        auto* const node = reinterpret_cast<FreeNode*>(storage.base + slot * slice_size_);
        node->next = free_list_;
        free_list_ = node;
    }

    total_slots_ += slots_in_block;
    ++stats_.block_count;
    blocks_.push_back(std::move(storage));
}

} // namespace memory_manager

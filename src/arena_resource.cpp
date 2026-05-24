#include "memory_manager/arena_resource.hpp"

#include <algorithm>
#include <limits>
#include <new>
#include <stdexcept>

namespace memory_manager {

ArenaResource::ArenaResource(const std::size_t capacity_bytes)
    : storage_(std::make_unique<std::byte[]>(capacity_bytes)),
      base_(storage_.get()),
      cursor_(base_),
      end_(base_ + capacity_bytes) {
    if (capacity_bytes == 0) {
        throw std::invalid_argument("ArenaResource capacity must be greater than zero");
    }
}

void ArenaResource::reset() noexcept {
    cursor_ = base_;
}

std::size_t ArenaResource::capacity() const noexcept {
    return static_cast<std::size_t>(end_ - base_);
}

std::size_t ArenaResource::used() const noexcept {
    return static_cast<std::size_t>(cursor_ - base_);
}

std::size_t ArenaResource::remaining() const noexcept {
    return static_cast<std::size_t>(end_ - cursor_);
}

const ArenaStats& ArenaResource::stats() const noexcept {
    return stats_;
}

void* ArenaResource::do_allocate(const std::size_t bytes, const std::size_t alignment) {
    if (bytes == 0) {
        return cursor_;
    }

    if (!is_power_of_two(alignment)) {
        throw std::bad_alloc{};
    }

    const auto current = reinterpret_cast<std::uintptr_t>(cursor_);
    const auto aligned = align_forward(current, alignment);
    const auto padding = static_cast<std::size_t>(aligned - current);

    if (padding > remaining() || bytes > remaining() - padding) {
        throw std::bad_alloc{};
    }

    auto* const result = reinterpret_cast<std::byte*>(aligned);
    cursor_ = result + bytes;

    ++stats_.allocation_count;
    stats_.bytes_requested += bytes;
    stats_.peak_used_bytes = std::max(stats_.peak_used_bytes, static_cast<std::uint64_t>(used()));

    return result;
}

void ArenaResource::do_deallocate(void*, std::size_t, std::size_t) {
    // Individual frees are intentionally ignored; reset() releases the arena's logical lifetime.
}

bool ArenaResource::do_is_equal(const std::pmr::memory_resource& other) const noexcept {
    return this == &other;
}

bool ArenaResource::is_power_of_two(const std::size_t value) noexcept {
    return value != 0 && (value & (value - 1U)) == 0;
}

std::uintptr_t ArenaResource::align_forward(const std::uintptr_t address, const std::size_t alignment) noexcept {
    const auto mask = static_cast<std::uintptr_t>(alignment - 1U);
    return (address + mask) & ~mask;
}

} // namespace memory_manager

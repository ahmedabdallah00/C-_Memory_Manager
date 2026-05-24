#include "memory_manager/hybrid_arena.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>

#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#else
#include <unistd.h>
#include <sys/mman.h>
#endif

namespace memory_manager {
namespace {

std::byte* reserve_virtual_memory(const std::size_t bytes) {
#if defined(_WIN32)
    void* memory = ::VirtualAlloc(nullptr, bytes, MEM_RESERVE, PAGE_READWRITE);
    if (memory == nullptr) {
        throw std::bad_alloc{};
    }
    return static_cast<std::byte*>(memory);
#else
    void* memory = ::mmap(nullptr, bytes, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (memory == MAP_FAILED) {
        throw std::bad_alloc{};
    }
    return static_cast<std::byte*>(memory);
#endif
}

void release_virtual_memory(std::byte* base, const std::size_t bytes) noexcept {
    if (base == nullptr) {
        return;
    }

#if defined(_WIN32)
    static_cast<void>(bytes);
    ::VirtualFree(base, 0, MEM_RELEASE);
#else
    ::munmap(base, bytes);
#endif
}

void commit_virtual_memory(std::byte* start, const std::size_t bytes) {
    if (bytes == 0) {
        return;
    }

#if defined(_WIN32)
    void* memory = ::VirtualAlloc(start, bytes, MEM_COMMIT, PAGE_READWRITE);
    if (memory == nullptr) {
        throw std::bad_alloc{};
    }
#else
    if (::mprotect(start, bytes, PROT_READ | PROT_WRITE) != 0) {
        throw std::bad_alloc{};
    }
#endif
}

} // namespace

HybridArena::HybridArena(const std::size_t reserve_bytes)
    : page_size_(system_page_size()) {
    if (reserve_bytes == 0) {
        throw std::invalid_argument("HybridArena reserve size must be greater than zero");
    }

    reserve_bytes_ = round_up(reserve_bytes, page_size_);
    base_ = reserve_virtual_memory(reserve_bytes_);
    cursor_ = base_;
    committed_end_ = base_;
    end_ = base_ + reserve_bytes_;
}

HybridArena::~HybridArena() {
    release_virtual_memory(base_, reserve_bytes_);
}

void HybridArena::reset() noexcept {
    cursor_ = base_;
}

std::size_t HybridArena::capacity() const noexcept {
    return reserve_bytes_;
}

std::size_t HybridArena::used() const noexcept {
    return static_cast<std::size_t>(cursor_ - base_);
}

std::size_t HybridArena::remaining() const noexcept {
    return static_cast<std::size_t>(end_ - cursor_);
}

std::size_t HybridArena::committed() const noexcept {
    return static_cast<std::size_t>(committed_end_ - base_);
}

std::size_t HybridArena::page_size() const noexcept {
    return page_size_;
}

const HybridArenaStats& HybridArena::stats() const noexcept {
    return stats_;
}

void* HybridArena::do_allocate(const std::size_t bytes, const std::size_t alignment) {
    if (bytes == 0) {
        return cursor_;
    }

    const std::size_t effective_alignment = std::max(alignment, minimum_alignment);
    if (!is_power_of_two(effective_alignment)) {
        throw std::bad_alloc{};
    }

    const auto current = reinterpret_cast<std::uintptr_t>(cursor_);
    const auto aligned = align_forward(current, effective_alignment);
    const auto padding = static_cast<std::size_t>(aligned - current);

    if (padding > remaining() || bytes > remaining() - padding) {
        throw std::bad_alloc{};
    }

    auto* const result = reinterpret_cast<std::byte*>(aligned);
    auto* const next_cursor = result + bytes;

    commit_until(next_cursor);
    cursor_ = next_cursor;

    ++stats_.allocation_count;
    stats_.bytes_requested += bytes;
    stats_.peak_used_bytes = std::max(stats_.peak_used_bytes, static_cast<std::uint64_t>(used()));

    return result;
}

void HybridArena::do_deallocate(void*, std::size_t, std::size_t) {
    // A monotonic arena releases memory by reset() or destruction, not by individual deallocation.
}

bool HybridArena::do_is_equal(const std::pmr::memory_resource& other) const noexcept {
    return this == &other;
}

void HybridArena::commit_until(std::byte* const cursor_end) {
    if (cursor_end <= committed_end_) {
        return;
    }

    const std::size_t required = static_cast<std::size_t>(cursor_end - base_);
    const std::size_t commit_size = round_up(required, page_size_);
    auto* const new_committed_end = base_ + commit_size;

    commit_virtual_memory(committed_end_, static_cast<std::size_t>(new_committed_end - committed_end_));
    committed_end_ = new_committed_end;
    ++stats_.commit_count;
}

std::size_t HybridArena::system_page_size() {
#if defined(_WIN32)
    SYSTEM_INFO info{};
    ::GetSystemInfo(&info);
    return static_cast<std::size_t>(info.dwPageSize);
#else
    const long size = ::sysconf(_SC_PAGESIZE);
    if (size <= 0) {
        throw std::runtime_error("Unable to query system page size");
    }
    return static_cast<std::size_t>(size);
#endif
}

bool HybridArena::is_power_of_two(const std::size_t value) noexcept {
    return value != 0 && (value & (value - 1U)) == 0;
}

std::size_t HybridArena::round_up(const std::size_t value, const std::size_t alignment) noexcept {
    const std::size_t mask = alignment - 1U;
    return (value + mask) & ~mask;
}

std::uintptr_t HybridArena::align_forward(const std::uintptr_t address, const std::size_t alignment) noexcept {
    const auto mask = static_cast<std::uintptr_t>(alignment - 1U);
    return (address + mask) & ~mask;
}

} // namespace memory_manager

#pragma once

#include "memory_manager/debug_config.hpp"

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <string>
#include <string_view>

namespace memory_manager {

struct DebugHeapStats {
    std::uint64_t allocation_count{};
    std::uint64_t deallocation_count{};
    std::uint64_t current_bytes{};
    std::uint64_t peak_bytes{};
    std::uint64_t live_allocations{};
};

class DebugHeap {
public:
    static constexpr int k_signature = 0x4D454D48; // 'MEMH'
    static constexpr int k_end_marker = 0xDEADBEEF;
    static constexpr std::size_t k_header_size = 40;
    static constexpr std::size_t k_guard_size = sizeof(int);

    explicit DebugHeap(std::string name = "DebugHeap");
    ~DebugHeap();

    void* allocate(std::size_t bytes, std::size_t alignment = alignof(std::max_align_t));
    void deallocate(void* pointer) noexcept;

    [[nodiscard]] int bookmark() const noexcept;
    void report_leaks(int bookmark_start, int bookmark_end) const;

    [[nodiscard]] std::string_view name() const noexcept;
    [[nodiscard]] const DebugHeapStats& stats() const noexcept;

private:
    void link_allocation(void* header) noexcept;
    void unlink_allocation(void* header) noexcept;
    [[nodiscard]] void* header_from_pointer(void* pointer) const noexcept;
    [[nodiscard]] int* guard_from_user_memory(void* user_memory, int size) const noexcept;

    std::string name_;
    DebugHeapStats stats_{};
    void* head_{nullptr};
    void* tail_{nullptr};
};

class DebugMemoryResource final : public std::pmr::memory_resource {
public:
    explicit DebugMemoryResource(DebugHeap& heap) noexcept;

    [[nodiscard]] DebugHeap& heap() const noexcept;

private:
    void* do_allocate(std::size_t bytes, std::size_t alignment) override;
    void do_deallocate(void* pointer, std::size_t bytes, std::size_t alignment) override;
    [[nodiscard]] bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override;

    DebugHeap* heap_{};
};

[[nodiscard]] int get_memory_bookmark() noexcept;
void report_memory_leaks(int bookmark_start, int bookmark_end);

void register_debug_heap(DebugHeap& heap);
void unregister_debug_heap(const DebugHeap& heap);

} // namespace memory_manager

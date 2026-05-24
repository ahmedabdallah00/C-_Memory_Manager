#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <memory_resource>
#include <new>
#include <type_traits>
#include <utility>
#include <vector>

namespace memory_manager {

struct MemoryPoolStats {
    std::uint64_t allocation_count{};
    std::uint64_t deallocation_count{};
    std::uint64_t block_count{};
    std::uint64_t internal_waste_bytes{};
};

class MemoryPool final : public std::pmr::memory_resource {
public:
    static constexpr std::size_t slice_alignment = 32;
    static constexpr std::size_t default_slices_per_block = 512;

    explicit MemoryPool(std::size_t object_size, std::size_t slices_per_block = default_slices_per_block);
    ~MemoryPool() override = default;

    MemoryPool(const MemoryPool&) = delete;
    MemoryPool& operator=(const MemoryPool&) = delete;
    MemoryPool(MemoryPool&&) = delete;
    MemoryPool& operator=(MemoryPool&&) = delete;

    template <typename T, typename... Args>
    T* create(Args&&... args) {
        static_assert(alignof(T) <= slice_alignment, "Type alignment exceeds pool slice alignment");
        void* storage = allocate(sizeof(T), alignof(T));
        return ::new (storage) T(std::forward<Args>(args)...);
    }

    template <typename T>
    void destroy(T* object) noexcept {
        static_assert(!std::is_array_v<T>, "MemoryPool::destroy does not support arrays");
        if (object != nullptr) {
            object->~T();
            deallocate(object, sizeof(T), alignof(T));
        }
    }

    [[nodiscard]] std::size_t object_size() const noexcept;
    [[nodiscard]] std::size_t slice_size() const noexcept;
    [[nodiscard]] std::size_t live_count() const noexcept;
    [[nodiscard]] std::size_t free_count() const noexcept;
    [[nodiscard]] std::size_t capacity() const noexcept;
    [[nodiscard]] std::size_t internal_waste_per_slice() const noexcept;
    [[nodiscard]] const MemoryPoolStats& stats() const noexcept;

private:
    struct FreeNode {
        FreeNode* next;
    };

    struct BlockStorage {
        std::unique_ptr<std::byte[]> allocation;
        std::byte* base{};
    };

    void* do_allocate(std::size_t bytes, std::size_t alignment) override;
    void do_deallocate(void* pointer, std::size_t bytes, std::size_t alignment) override;
    [[nodiscard]] bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override;

    void grow_block();

    std::size_t object_size_{};
    std::size_t slice_size_{};
    std::size_t slices_per_block_{};
    std::size_t page_size_{};
    FreeNode* free_list_{};
    std::size_t live_count_{};
    std::size_t total_slots_{};
    MemoryPoolStats stats_{};
    std::vector<BlockStorage> blocks_;
};

} // namespace memory_manager

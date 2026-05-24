#pragma once

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <new>
#include <type_traits>
#include <utility>

namespace memory_manager {

struct HybridArenaStats {
    std::uint64_t allocation_count{};
    std::uint64_t bytes_requested{};
    std::uint64_t peak_used_bytes{};
    std::uint64_t commit_count{};
};

class HybridArena final : public std::pmr::memory_resource {
public:
    static constexpr std::size_t default_reserve_size = 1024ULL * 1024ULL * 1024ULL;
    static constexpr std::size_t minimum_alignment = 16;

    explicit HybridArena(std::size_t reserve_bytes = default_reserve_size);
    ~HybridArena() override;

    HybridArena(const HybridArena&) = delete;
    HybridArena& operator=(const HybridArena&) = delete;
    HybridArena(HybridArena&&) = delete;
    HybridArena& operator=(HybridArena&&) = delete;

    template <typename T, typename... Args>
    T* create(Args&&... args) {
        void* storage = allocate(sizeof(T), alignof(T));
        return ::new (storage) T(std::forward<Args>(args)...);
    }

    template <typename T>
    void destroy(T* object) noexcept {
        static_assert(!std::is_array_v<T>, "HybridArena::destroy does not support arrays");
        if (object != nullptr) {
            object->~T();
        }
    }

    void reset() noexcept;

    [[nodiscard]] std::size_t capacity() const noexcept;
    [[nodiscard]] std::size_t used() const noexcept;
    [[nodiscard]] std::size_t remaining() const noexcept;
    [[nodiscard]] std::size_t committed() const noexcept;
    [[nodiscard]] std::size_t page_size() const noexcept;
    [[nodiscard]] const HybridArenaStats& stats() const noexcept;

private:
    void* do_allocate(std::size_t bytes, std::size_t alignment) override;
    void do_deallocate(void* pointer, std::size_t bytes, std::size_t alignment) override;
    [[nodiscard]] bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override;

    void commit_until(std::byte* cursor_end);

    [[nodiscard]] static std::size_t system_page_size();
    [[nodiscard]] static bool is_power_of_two(std::size_t value) noexcept;
    [[nodiscard]] static std::size_t round_up(std::size_t value, std::size_t alignment) noexcept;
    [[nodiscard]] static std::uintptr_t align_forward(std::uintptr_t address, std::size_t alignment) noexcept;

    std::byte* base_{};
    std::byte* cursor_{};
    std::byte* committed_end_{};
    std::byte* end_{};
    std::size_t reserve_bytes_{};
    std::size_t page_size_{};
    HybridArenaStats stats_{};
};

} // namespace memory_manager

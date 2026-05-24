#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <memory_resource>

namespace memory_manager {

struct ArenaStats {
    std::uint64_t allocation_count{};
    std::uint64_t bytes_requested{};
    std::uint64_t peak_used_bytes{};
};

class ArenaResource final : public std::pmr::memory_resource {
public:
    explicit ArenaResource(std::size_t capacity_bytes);
    ~ArenaResource() override = default;

    ArenaResource(const ArenaResource&) = delete;
    ArenaResource& operator=(const ArenaResource&) = delete;
    ArenaResource(ArenaResource&&) = delete;
    ArenaResource& operator=(ArenaResource&&) = delete;

    void reset() noexcept;

    [[nodiscard]] std::size_t capacity() const noexcept;
    [[nodiscard]] std::size_t used() const noexcept;
    [[nodiscard]] std::size_t remaining() const noexcept;
    [[nodiscard]] const ArenaStats& stats() const noexcept;

private:
    void* do_allocate(std::size_t bytes, std::size_t alignment) override;
    void do_deallocate(void* pointer, std::size_t bytes, std::size_t alignment) override;
    [[nodiscard]] bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override;

    [[nodiscard]] static bool is_power_of_two(std::size_t value) noexcept;
    [[nodiscard]] static std::uintptr_t align_forward(std::uintptr_t address, std::size_t alignment) noexcept;

    std::unique_ptr<std::byte[]> storage_;
    std::byte* base_{};
    std::byte* cursor_{};
    std::byte* end_{};
    ArenaStats stats_{};
};

} // namespace memory_manager

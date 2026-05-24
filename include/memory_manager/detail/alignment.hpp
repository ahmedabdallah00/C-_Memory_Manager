#pragma once

#include <cstddef>
#include <cstdint>

namespace memory_manager::detail {

[[nodiscard]] inline bool is_power_of_two(const std::size_t value) noexcept {
    return value != 0 && (value & (value - 1U)) == 0;
}

[[nodiscard]] inline std::size_t round_up(const std::size_t value, const std::size_t alignment) noexcept {
    const std::size_t mask = alignment - 1U;
    return (value + mask) & ~mask;
}

[[nodiscard]] inline std::uintptr_t align_forward(const std::uintptr_t address, const std::size_t alignment) noexcept {
    const auto mask = static_cast<std::uintptr_t>(alignment - 1U);
    return (address + mask) & ~mask;
}

[[nodiscard]] std::size_t system_page_size();

} // namespace memory_manager::detail

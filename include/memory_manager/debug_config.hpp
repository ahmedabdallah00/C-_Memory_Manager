#pragma once

// Chapter 7 pattern: full header/guard tracking in development builds only.
// MSVC defines _DEBUG in Debug configurations.
// GCC/Clang define NDEBUG in Release configurations.
#if (defined(_DEBUG) || !defined(NDEBUG)) && !defined(MEMORY_MANAGER_DISABLE_DEBUG)
#define MEMORY_MANAGER_DEBUG 1
#else
#define MEMORY_MANAGER_DEBUG 0
#endif

namespace memory_manager {

[[nodiscard]] constexpr bool debug_heap_tracking_enabled() noexcept {
    return MEMORY_MANAGER_DEBUG != 0;
}

} // namespace memory_manager

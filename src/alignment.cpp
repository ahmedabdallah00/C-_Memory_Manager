#include "memory_manager/detail/alignment.hpp"

#include <stdexcept>

#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace memory_manager::detail {

std::size_t system_page_size() {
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

} // namespace memory_manager::detail

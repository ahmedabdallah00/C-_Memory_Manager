#include "memory_manager/debug_heap.hpp"

#include "memory_manager/debug_config.hpp"
#include "memory_manager/detail/alignment.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <new>
#include <vector>

namespace memory_manager {
namespace {

#if MEMORY_MANAGER_DEBUG

struct AllocHeader {
    int n_signature{};
    int n_alloc_num{};
    int n_size{};
    int reserved{};
    DebugHeap* p_heap{};
    AllocHeader* p_next{};
    AllocHeader* p_prev{};
};

static_assert(sizeof(AllocHeader) == DebugHeap::k_header_size, "AllocHeader must match k_header_size");

int g_next_alloc_num = 1;
std::vector<DebugHeap*> g_registered_heaps;

[[nodiscard]] std::size_t total_allocation_size(const std::size_t bytes) {
    return DebugHeap::k_header_size + bytes + DebugHeap::k_guard_size;
}

#endif

} // namespace

DebugHeap::DebugHeap(std::string name)
    : name_(std::move(name)) {
#if MEMORY_MANAGER_DEBUG
    register_debug_heap(*this);
#endif
}

DebugHeap::~DebugHeap() {
#if MEMORY_MANAGER_DEBUG
    unregister_debug_heap(*this);
#endif
}

void* DebugHeap::allocate(const std::size_t bytes, const std::size_t alignment) {
    if (bytes == 0) {
        return nullptr;
    }

#if MEMORY_MANAGER_DEBUG
    if (!detail::is_power_of_two(alignment) || alignment > 32) {
        throw std::bad_alloc{};
    }

    const std::size_t block_bytes = total_allocation_size(bytes);
    auto* const block = static_cast<std::byte*>(std::malloc(block_bytes));
    if (block == nullptr) {
        throw std::bad_alloc{};
    }

    auto* const header = reinterpret_cast<AllocHeader*>(block);
    header->n_signature = k_signature;
    header->n_alloc_num = g_next_alloc_num++;
    header->n_size = static_cast<int>(bytes);
    header->p_heap = this;
    header->p_next = nullptr;
    header->p_prev = nullptr;

    auto* const user_memory = block + k_header_size;
    *guard_from_user_memory(user_memory, header->n_size) = k_end_marker;

    link_allocation(header);

    stats_.allocation_count++;
    stats_.live_allocations++;
    stats_.current_bytes += bytes;
    stats_.peak_bytes = std::max(stats_.peak_bytes, stats_.current_bytes);

    return user_memory;
#else
    (void)alignment;
    void* const block = std::malloc(bytes);
    if (block == nullptr) {
        throw std::bad_alloc{};
    }

    stats_.allocation_count++;
    stats_.live_allocations++;
    stats_.current_bytes += bytes;
    stats_.peak_bytes = std::max(stats_.peak_bytes, stats_.current_bytes);

    return block;
#endif
}

void DebugHeap::deallocate(void* const pointer) noexcept {
    if (pointer == nullptr) {
        return;
    }

#if MEMORY_MANAGER_DEBUG
    auto* const header = static_cast<AllocHeader*>(header_from_pointer(pointer));

    if (header->n_signature != k_signature) {
        std::cerr << "[DebugHeap] Invalid delete: bad signature on heap '" << name_ << "'\n";
        std::abort();
    }

    if (*guard_from_user_memory(pointer, header->n_size) != k_end_marker) {
        std::cerr << "[DebugHeap] Buffer overrun detected on heap '" << name_
                  << "' (alloc #" << header->n_alloc_num << ", size " << header->n_size << ")\n";
        std::abort();
    }

    unlink_allocation(header);

    stats_.deallocation_count++;
    stats_.live_allocations--;
    stats_.current_bytes -= static_cast<std::uint64_t>(header->n_size);

    std::free(header);
#else
    std::free(pointer);

    stats_.deallocation_count++;
    if (stats_.live_allocations > 0) {
        stats_.live_allocations--;
    }
#endif
}

int DebugHeap::bookmark() const noexcept {
#if MEMORY_MANAGER_DEBUG
    return g_next_alloc_num;
#else
    return 0;
#endif
}

void DebugHeap::report_leaks(const int bookmark_start, const int bookmark_end) const {
#if MEMORY_MANAGER_DEBUG
    std::size_t leak_count = 0;

    for (const AllocHeader* header = static_cast<AllocHeader*>(head_); header != nullptr;
         header = header->p_next) {
        if (header->n_alloc_num >= bookmark_start && header->n_alloc_num < bookmark_end) {
            if (leak_count == 0) {
                std::cout << "[DebugHeap] Leak report for '" << name_ << "'\n";
            }

            std::cout << "  alloc #" << header->n_alloc_num << ", size " << header->n_size << " bytes\n";
            ++leak_count;
        }
    }

    if (leak_count == 0) {
        std::cout << "[DebugHeap] No leaks in '" << name_ << "' between bookmarks "
                  << bookmark_start << " and " << bookmark_end << '\n';
    }
#else
    (void)bookmark_start;
    (void)bookmark_end;
    std::cout << "[DebugHeap] Leak reporting disabled in Release build for '" << name_ << "'\n";
#endif
}

std::string_view DebugHeap::name() const noexcept {
    return name_;
}

const DebugHeapStats& DebugHeap::stats() const noexcept {
    return stats_;
}

#if MEMORY_MANAGER_DEBUG

void DebugHeap::link_allocation(void* const header_memory) noexcept {
    auto* const header = static_cast<AllocHeader*>(header_memory);

    if (head_ == nullptr) {
        head_ = header;
        tail_ = header;
        return;
    }

    auto* const tail = static_cast<AllocHeader*>(tail_);
    tail->p_next = header;
    header->p_prev = tail;
    tail_ = header;
}

void DebugHeap::unlink_allocation(void* const header_memory) noexcept {
    auto* const header = static_cast<AllocHeader*>(header_memory);

    if (header->p_prev != nullptr) {
        header->p_prev->p_next = header->p_next;
    } else {
        head_ = header->p_next;
    }

    if (header->p_next != nullptr) {
        header->p_next->p_prev = header->p_prev;
    } else {
        tail_ = header->p_prev;
    }

    header->p_next = nullptr;
    header->p_prev = nullptr;
}

void* DebugHeap::header_from_pointer(void* const pointer) const noexcept {
    return static_cast<std::byte*>(pointer) - k_header_size;
}

int* DebugHeap::guard_from_user_memory(void* const user_memory, const int size) const noexcept {
    return reinterpret_cast<int*>(static_cast<std::byte*>(user_memory) + static_cast<std::size_t>(size));
}

#endif

DebugMemoryResource::DebugMemoryResource(DebugHeap& heap) noexcept
    : heap_(&heap) {}

DebugHeap& DebugMemoryResource::heap() const noexcept {
    return *heap_;
}

void* DebugMemoryResource::do_allocate(const std::size_t bytes, const std::size_t alignment) {
    return heap_->allocate(bytes, alignment);
}

void DebugMemoryResource::do_deallocate(void* const pointer, std::size_t, std::size_t) {
    heap_->deallocate(pointer);
}

bool DebugMemoryResource::do_is_equal(const std::pmr::memory_resource& other) const noexcept {
    return this == &other;
}

int get_memory_bookmark() noexcept {
#if MEMORY_MANAGER_DEBUG
    return g_next_alloc_num;
#else
    return 0;
#endif
}

void report_memory_leaks(const int bookmark_start, const int bookmark_end) {
#if MEMORY_MANAGER_DEBUG
    for (const DebugHeap* const heap : g_registered_heaps) {
        heap->report_leaks(bookmark_start, bookmark_end);
    }
#else
    (void)bookmark_start;
    (void)bookmark_end;
    std::cout << "[DebugHeap] Leak reporting disabled in Release build\n";
#endif
}

#if MEMORY_MANAGER_DEBUG

void register_debug_heap(DebugHeap& heap) {
    g_registered_heaps.push_back(&heap);
}

void unregister_debug_heap(const DebugHeap& heap) {
    g_registered_heaps.erase(
        std::remove(g_registered_heaps.begin(), g_registered_heaps.end(), &heap),
        g_registered_heaps.end());
}

#else

void register_debug_heap(DebugHeap&) {}

void unregister_debug_heap(const DebugHeap&) {}

#endif

} // namespace memory_manager
